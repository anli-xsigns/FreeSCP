#pragma once
#include "enginebridge.h"
#include "transfermetadata.h"
#include "translations.h"
#include <QDateTime>
#include <QDir>
#include <QMap>
#include <QSet>
#include <QStyledItemDelegate>
#include <QPainter>
#include <atomic>
#include <sys/stat.h>

namespace storage {
struct Node {
  qint64 size=0, own=0, total=0;
  bool folder=false, complete=true, stale=false, changed=false;
  bool file=false, partialValue=false, historical=false;
  QDateTime modified;
  QString inode,identity;
  QDateTime measured;
};
inline QString child(const QString & root, const QString & name) { return QDir(root).filePath(name); }
inline QString parent(const QString & path) { return QFileInfo(path).path(); }
inline bool under(const QString & root,const QString & path) {
  return !root.isEmpty() && (path==root || path.startsWith(root=="/" ? "/" : root+"/"));
}
struct Scan {
  QString origin;
  // A selection covers only the requested subtrees, never the parent itself.
  bool selection=false;
  bool reusable(const QString &path,bool disk) const {
    auto it=entries.constFind(path);
    return !running && !cancelled && disk==blocks && it!=entries.cend() && it->folder &&
           it->complete && !it->stale && !it->historical && !it->partialValue && it->measured.isValid();
  }
  void retainPrevious(const QMap<QString,Node> &previous) {
    for (auto it=previous.cbegin();it!=previous.cend();++it) {
      if (!it->historical || !under(root,it.key())) continue;
      auto here=entries.constFind(it.key());
      if (here==entries.cend() || !here->complete) entries.insert(it.key(),it.value());
    }
  }
  QString root;
  bool blocks=false, cancelled=false, summaries=false, running=false;
  quint64 revision=0;
  qint64 peak=0;
  QDateTime measured;
  QMap<QString,Node> entries;
  int listings=0;
  QSet<QString> pending;
  // Coalesce repeated completion events by absolute path. Only confirmed
  // removals erase the source. Uncertain values remain visibly stale.
  void change(const QString &path,bool removed,bool certain,qint64 bytes=-1) {
    if (!under(root,path)) return;
    if (summaries) { invalidate(path); return; }
    ++revision;
    if (removed && certain) {
      pending.remove(path);
      erase(path);
      aggregate();
      return;
    }
    if (path==root) {invalidate(root);return;}
    if (!entries.contains(parent(path))) {
      auto up=parent(path);
      while (up!=root && !entries.contains(parent(up))) up=parent(up);
      if (up!=root) {
        entries[up].complete=false;
        pending.insert(up);
      }
      invalidate(up);
      return;
    }
    const auto prior=entries.value(path);
    if (!blocks && certain && bytes>=0 && !prior.folder && prior.identity.isEmpty()) {
      Node n;
      n.file=true;
      n.own=n.size=bytes;
      n.measured=QDateTime::currentDateTime();
      n.total=bytes;
      entries[path]=n;
      const auto delta=bytes-prior.total;
      for (auto up=parent(path);under(root,up);up=parent(up)) {
        auto node=entries.find(up);
        if (node==entries.end() || (delta>0 && node->total>std::numeric_limits<qint64>::max()-delta)) {
          invalidate(path);
          break;
        }
        node->total+=delta;
        if (up==root) break;
      }
    } else {
      if (!entries.contains(path)) entries[path].complete=false;
      invalidate(path);
    }
    pending.insert(path);
  }
  void invalidate(QString path) {
    ++revision;
    if (entries.contains(path)) entries[path].changed=true;
    else if (entries.contains(parent(path))) entries[parent(path)].changed=true;
    while (under(root,path)) {
      if (entries.contains(path)) entries[path].stale=true;
      if (path==root) break;
      path=parent(path);
    }
  }
  void erase(const QString & path) {
    ++revision;
    if (summaries) invalidate(path);
    if (path==root) { entries.clear(); root.clear(); return; }
    entries.remove(path);
    auto it=entries.lowerBound(path+"/");
    while (it!=entries.end() && it.key().startsWith(path+"/")) it=entries.erase(it);
  }
  void aggregate() {
    if (summaries) return;
    QSet<QString> counted;
    for (auto it=entries.begin();it!=entries.end();++it) {
      it->stale=it->changed;
      it->total=it->own;
      if (!it->inode.isEmpty()) {
        if (counted.contains(it->inode)) it->total=0;
        counted.insert(it->inode);
      }
    }
    for (auto it=entries.end();it!=entries.begin();) {
      --it;
      if (it.key()==root) continue;
      auto up=entries.find(parent(it.key()));
      if (up==entries.end()) { entries[root].complete=false; break; }
      if (it->total>std::numeric_limits<qint64>::max()-up->total) up->complete=false;
      else up->total+=it->total;
      if (!it->complete || it->stale) up->stale=true;
    }
  }
  void merge(const Scan & part) {
    if (summaries || part.summaries || !under(root,part.root) || part.root==root || part.blocks!=blocks) { *this=part; return; }
    erase(part.root);
    entries.insert(part.entries);
    listings+=part.listings;
    cancelled=part.cancelled;
    aggregate();
  }
  void verify(const QString & path,const std::vector<engine::DirEntry> & listing) {
    if (running || !entries.contains(path)) return;
    QSet<QString> seen;
    for (const auto & e : listing) {
      if (e.isParent || (summaries && (!e.isDir || e.isLink))) continue;
      const auto key=child(path,QString::fromStdString(e.name));
      if (selection && path==root && !entries.contains(key)) continue;
      seen.insert(key);
      const auto it=entries.constFind(key);
      if (it==entries.cend() || (!e.isLink && (it->folder!=e.isDir || (!e.isDir && it->size!=e.size)))) invalidate(key);
    }
    for (auto it=entries.cbegin();it!=entries.cend();++it)
      if (it.key()!=root && parent(it.key())==path && !seen.contains(it.key())) invalidate(it.key());
  }
};

struct Progress {
  std::atomic<bool> stop{false};
  std::atomic<int> count{0};
  std::mutex mutex;
  QMap<QString,Node> ready;
  qint64 wire=0;
  std::atomic<qint64> files{0},bytes{0};
  QString current;
  void visiting(const QString &path) {
    std::lock_guard<std::mutex> lock(mutex);
    current=path;
  }
  QString path() {
    std::lock_guard<std::mutex> lock(mutex);
    return current;
  }
  void addBytes(qint64 value) {
    if (value>=0 && bytes>=0 && value<=std::numeric_limits<qint64>::max()-bytes) bytes+=value;
    else bytes=-1;
  }
  void cancel() { engine::interruptStorage(stop); }
  void publish(const QString &path,const Node &node) {
    std::lock_guard<std::mutex> lock(mutex);
    ready.insert(path,node);
    ++count;
  }
  QMap<QString,Node> take() {
    std::lock_guard<std::mutex> lock(mutex);
    QMap<QString,Node> batch;
    batch.swap(ready);
    return batch;
  }
};
inline Scan measure(QString root,bool remote,bool blocks,Progress & progress,const engine::StorageList &reader={},
                    const Scan *cache=nullptr) {
  Scan scan;
  scan.root=root;
  scan.blocks=blocks;
  scan.measured=QDateTime::currentDateTime();
  auto & nodes=scan.entries;
  if (blocks) {
    QByteArray buffer;
    bool done=false,invalid=false;
    ++scan.listings;
    const bool ok=engine::storageBlocks(root.toStdString(),[&](const std::string & line) {
      progress.wire+=line.size()+1;
      if (progress.stop || invalid) return;
      QByteArray raw=QByteArray::fromStdString(line).simplified().replace(" ","");
      if (raw.isEmpty()) return;
      if (QByteArray::fromHex(raw).toHex()!=raw) { invalid=true; return; }
      buffer+=QByteArray::fromHex(raw);
      if (buffer.size()>1024*1024) { invalid=true; return; }
      while (buffer.contains('\0')) {
        int end=buffer.indexOf('\0');
        auto record=buffer.left(end);
        buffer.remove(0,end+1);
        if (record=="DONE") { done=true; continue; }
        auto fields=record.split(' ');
        if (fields.size()<7) { invalid=true; return; }
        bool a,b,c,d;
        const auto used=fields[0].toLongLong(&a), bytes=fields[1].toLongLong(&b);
        const auto links=fields[2].toLongLong(&c);
        const auto mode=fields[3].toUInt(&d,16);
        const auto name=fields.mid(6).join(' ');
        const auto path=QString::fromUtf8(name);
        if (!a || !b || !c || !d || used<0 || used>std::numeric_limits<qint64>::max()/512 ||
            name!=path.toUtf8() || !under(root,path) || QDir::cleanPath(path)!=path || nodes.contains(path)) {
          invalid=true;
          return;
        }
        Node n;
        n.folder=S_ISDIR(mode);
        n.file=S_ISREG(mode);
        bool validTime=false;
        const auto seconds=fields[5].toLongLong(&validTime);
        if (validTime) n.modified=QDateTime::fromSecsSinceEpoch(seconds);
        n.own=used*512;
        n.size=bytes;
        if (!n.folder && links>1) n.identity=n.inode=QString::fromLatin1(fields[4]);
        nodes.insert(path,n);
        ++progress.count;
      }
    });
    if (!ok || invalid || !done || !buffer.isEmpty() || !nodes.contains(root)) {
      for (auto & item : nodes) if (item.folder) item.complete=false;
      nodes[root].complete=false;
    }
  } else {
    QStringList todo{root};
    QSet<QString> finishing;
    nodes[root].folder=true;
    while (!todo.isEmpty() && !progress.stop) {
      const auto path=todo.takeLast();
      progress.visiting(path);
      if (!finishing.contains(path) && cache && cache->reusable(path,false)) {
        nodes[path]=cache->entries.value(path);
        const auto prefix=path+"/";
        for (auto it=cache->entries.lowerBound(prefix);it!=cache->entries.end() && it.key().startsWith(prefix);++it) {
          if (progress.stop) break;
          nodes.insert(it.key(),it.value());
          if (it->folder) ++progress.count;
          else ++progress.files;
        }
        progress.addBytes(nodes.value(path).total);
        finishing.insert(path);
      }
      if (finishing.remove(path)) {
        auto &n=nodes[path];
        if (!n.measured.isValid()) n.measured=scan.measured;
        progress.publish(path,n);
        if (path!=root) {
          auto &up=nodes[parent(path)];
          if (!n.complete || n.total>std::numeric_limits<qint64>::max()-up.total) up.complete=false;
          else up.total+=n.total;
        }
        continue;
      }
      finishing.insert(path);
      todo.append(path);
      if (path.count('/')-root.count('/')>256) { nodes[path].complete=false; continue; }
      ++scan.listings;
      std::string error;
      if (!remote) {
        QFileInfo directory(path);
        if (directory.isSymLink() || !directory.isDir() || !directory.isReadable() || !directory.isExecutable()) {
          nodes[path].complete=false;
          continue;
        }
      }
      const auto list=reader ? reader(path.toStdString(),&error) : remote ? engine::listRemoteDir(path.toStdString(),&error,true) : engine::listLocalDir(path.toStdString());
      if (!error.empty()) { nodes[path].complete=false; continue; }
      for (const auto & e : list) {
        if (e.isParent || progress.stop) continue;
        auto name=QString::fromStdString(e.name);
        if (name.contains(QChar::Null) || name.contains('\r') || name.contains('\n') || name.isEmpty() || name=="." || name==".." || name.contains('/') || name.toStdString()!=e.name) {
          nodes[path].complete=false;
          continue;
        }
        const auto key=child(path,name);
        auto & n=nodes[key];
        n.folder=e.isDir && !e.isLink;
        n.file=!e.isDir && !e.isLink;
        if (!remote && n.file) {
          const QFileInfo info(key);
          n.file=info.isFile();
          n.modified=info.lastModified();
          struct stat attr;
          if (::lstat(QFile::encodeName(key).constData(),&attr)==0 && attr.st_nlink>1)
            n.identity=QString::number(attr.st_dev)+":"+QString::number(attr.st_ino);
        } else if (n.file && e.mtimeHasSeconds && e.mtimeSecs) {
          transfer::Metadata stamp;
          stamp.exists=stamp.precise=true;
          stamp.wall=panellogic::wallSecondsSince1970(e.mtimeSecs);
          if (stamp.comparable()) {
            const auto parts=QDateTime::fromSecsSinceEpoch(stamp.wall,QTimeZone::utc());
            n.modified=QDateTime(parts.date(),parts.time());
          }
        }
        if (n.folder) todo << key;
        else {
          n.own=n.size=e.size;
          if (!remote && e.isLink) {
            struct stat st;
            if (::lstat(QFile::encodeName(key).constData(),&st)==0) n.own=n.size=st.st_size;
            else n.complete=false;
          }
          if (n.own<0) { n.own=0; n.complete=false; }
        }
        if (!n.folder) {
          ++progress.files;
          progress.addBytes(n.own);
          auto &dir=nodes[path];
          if (n.own<0 || n.own>std::numeric_limits<qint64>::max()-dir.total) dir.complete=false;
          else dir.total+=n.own;
        }
      }
    }
  }
  scan.cancelled=progress.stop;
  if (scan.cancelled) for (auto & n : nodes) if (n.folder) { n.partialValue=n.complete && n.measured.isValid(); n.complete=false; }
  for (auto & node : nodes) if (!node.measured.isValid()) node.measured=scan.measured;
  scan.aggregate();
  return scan;
}

// Records arrive in postorder. No filenames are sent by du, only directory totals.
inline Scan directoryTotals(const QString &root,const engine::StorageProbe &probe,Progress &state) {
  Scan result;
  result.root=root;
  result.measured=QDateTime::currentDateTime();
  result.blocks=result.summaries=true;
  result.listings=1;
  QByteArray bytes;
  bool done=false,bad=false;
  // du emits overlapping totals in postorder. Track the largest confirmed
  // lower bound rather than adding a child and its parent twice.
  state.visiting(root);
  const bool ok=probe(root.toStdString(),true,state.stop,[&](const std::string &line) {
    if (state.stop || bad) return;
    state.wire+=line.size()+1;
    const auto hex=QByteArray::fromStdString(line).simplified().replace(" ","");
    const auto chunk=QByteArray::fromHex(hex);
    if (chunk.toHex()!=hex || bytes.size()>65536) { bad=true; return; }
    bytes+=chunk;
    int end;
    while ((end=bytes.indexOf('\0'))>=0) {
      const auto record=bytes.left(end);
      bytes.remove(0,end+1);
      if (done) { bad=true; return; }
      if (record=="DONE") { done=true; continue; }
      const auto tab=record.indexOf('\t');
      bool valid=false;
      const auto total=record.left(tab).toLongLong(&valid);
      const auto raw=record.mid(tab+1);
      const auto path=QString::fromUtf8(raw);
      if (tab<1 || !valid || total<0 || path.toUtf8()!=raw || !under(root,path) ||
          QDir::cleanPath(path)!=path || result.entries.contains(path)) { bad=true; return; }
      Node n;
      n.folder=true;
      n.total=total;
      n.measured=QDateTime::currentDateTime();
      result.entries.insert(path,n);
      state.visiting(path);
      state.bytes=qMax(state.bytes.load(),total);
      state.publish(path,n);
    }
  },{});
  result.cancelled=state.stop;
  bool complete=ok && !bad && done && bytes.isEmpty() && result.entries.contains(root);
  if (complete) for (auto i=result.entries.cbegin();i!=result.entries.cend();++i)
    if (i.key()!=root && !result.entries.contains(parent(i.key()))) { complete=false; break; }
  if (!complete) {
    for (auto &node:result.entries) { node.partialValue=true; node.complete=false; }
    result.entries[root].complete=false;
  }
  return result;
}

inline Scan backgroundMeasure(QString root,bool remote,bool blocks,const engine::StorageProbe &probe,Progress &state,
                              const QStringList &folders={},const Scan *cache=nullptr) {
  if (blocks) return directoryTotals(root,probe,state);
  auto collect=[&](const engine::StorageList &reader) {
    if (folders.isEmpty()) return measure(root,remote,false,state,reader,cache);
    Scan combined;
    combined.root=root;
    combined.selection=true;
    combined.measured=QDateTime::currentDateTime();
    combined.entries[root].folder=true;
    combined.entries[root].complete=false;
    for (const auto &path:folders) {
      if (state.stop) break;
      auto part=measure(path,remote,false,state,reader,cache);
      combined.entries.insert(part.entries);
      combined.listings+=part.listings;
    }
    combined.cancelled=state.stop;
    return combined;
  };
  if (!remote) return collect({});
  Scan result;
  result.root=root;
  result.measured=QDateTime::currentDateTime();
  if (!probe(root.toStdString(),false,state.stop,{},[&](const engine::StorageList &list) {
    result=collect(list);
  })) {
    result.cancelled=state.stop;
    result.entries[root].complete=false;
  }
  return result;
}

// Reuse the directory metadata lookup across siblings; never walk the entire root.
inline void reconcile(Scan &scan,bool remote) {
  if (scan.root.isEmpty() || scan.pending.isEmpty()) return;
  const auto paths=scan.pending;
  scan.pending.clear();
  QMap<QString,QMap<QString,engine::DirEntry>> listings;
  QSet<QString> failed;
  for (const auto &path:paths) {
    if (!under(scan.root,path) || path==scan.root) continue;
    const auto dir=parent(path);
    if (!listings.contains(dir)) {
      std::string error;
      const auto rows=remote?engine::listRemoteDir(dir.toStdString(),&error,true):engine::listLocalDir(dir.toStdString());
      auto &byName=listings[dir];
      if (!error.empty() || (!remote && !QFileInfo(dir).isReadable())) failed.insert(dir);
      for (const auto &row:rows) byName.insert(QString::fromStdString(row.name),row);
      ++scan.listings;
    }
    const auto name=QFileInfo(path).fileName();
    if (failed.contains(dir) || !listings[dir].contains(name)) {scan.invalidate(path);continue;}
    const auto e=listings[dir].value(name);
    if (e.isLink) {scan.invalidate(path);continue;}
    if (scan.blocks || e.isDir) {
      Progress progress;
      const auto result=measure(path,remote,scan.blocks,progress);
      if (result.entries.value(path).complete) scan.merge(result);
      else scan.invalidate(path);
    } else if (e.size>=0) {
      Node n;
      n.file=true;
      n.size=n.own=e.size;
      n.measured=QDateTime::currentDateTime();
      if (!remote) {
        struct stat attr;
        if (::lstat(QFile::encodeName(path).constData(),&attr)!=0 || !S_ISREG(attr.st_mode)) {scan.invalidate(path);continue;}
        n.modified=QFileInfo(path).lastModified();
        if (attr.st_nlink>1) n.identity=QString::number(attr.st_dev)+":"+QString::number(attr.st_ino);
      } else if (e.mtimeHasSeconds && e.mtimeSecs) {
        transfer::Metadata stamp;
        stamp.exists=stamp.precise=true;
        stamp.wall=panellogic::wallSecondsSince1970(e.mtimeSecs);
        if (stamp.comparable()) {
          const auto parts=QDateTime::fromSecsSinceEpoch(stamp.wall,QTimeZone::utc());
          n.modified=QDateTime(parts.date(),parts.time());
        }
      }
      scan.erase(path);
      scan.entries[path]=n;
    } else scan.invalidate(path);
  }
  scan.aggregate();
}

class Bar final : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;
  static constexpr int Ratio=Qt::UserRole+82, Tint=Ratio+1, WarningShare=Ratio+2;
  void paint(QPainter * painter,const QStyleOptionViewItem & opt,const QModelIndex & index) const override {
    QStyledItemDelegate::paint(painter,opt,index);
    auto share=index.data(Ratio);
    if (!share.isValid()) share=index.data(WarningShare);
    if (!share.isValid()) return;
    const auto rect=opt.rect.adjusted(3,0,-3,-1);
    painter->fillRect(rect.left(),rect.bottom()-2,qRound(rect.width()*share.toDouble()),3,index.data(Tint).value<QColor>());
  }
};
}
