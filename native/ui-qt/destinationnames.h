#pragma once
#include "transferjob.h"
#include "transferspace.h"
#include "fileversions.h"
#include "overwrite.h"
#include <QComboBox>
#include <QLineEdit>
#include "transfermetadata.h"
#include "translations.h"
#include <QApplication>
#include <QScopeGuard>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QHeaderView>
#include <QMessageBox>
#include <QRegularExpression>
#include <QVBoxLayout>
#include <QLabel>
#include <QProgressDialog>
#include <functional>
#include <sys/stat.h>
#include <set>

namespace destinationNames {
using Settings=engine::TransferSettings;
inline QString key(QString path) {return path.normalized(QString::NormalizationForm_C).toCaseFolded();}
// A star in the stem retains the original stem. A star after the last
// dot retains the extension. Expansion happens once, before creating jobs.
inline QString expand(const QString &pattern,const QString &original) {
  if (pattern.isEmpty() || pattern=="*" || pattern=="*.*") return original;
  const auto dot=original.lastIndexOf('.');
  const auto split=pattern.lastIndexOf('.');
  const auto stem=dot>0?original.left(dot):original;
  const auto extension=dot>0?original.mid(dot+1):QString();
  auto name=split>0?pattern.left(split):pattern;
  name.replace('*',stem);
  if (split>0) {
    auto suffix=pattern.mid(split+1);
    if (suffix.isEmpty()) return {};
    suffix.replace('*',extension);
    if (!suffix.isEmpty()) name+='.'+suffix;
  }
  return name;
}

inline bool resolve(const QStringList &paths,const QString &dir,const QString &pattern,
                    bool local,QMap<QString,QString> &names) {
  QSet<QString> used,sources;
  std::set<std::pair<dev_t,ino_t>> identities;
  if (local) for (const auto &src:paths) {
    sources.insert(key(QDir::cleanPath(src)));
    struct stat info;
    if (!::stat(QFile::encodeName(src).constData(),&info)) identities.emplace(info.st_dev,info.st_ino);
  }
  for (const auto &path:paths) {
    const auto leaf=expand(pattern,QFileInfo(path).fileName());
    if (!transfer::validTargetName(leaf) || leaf.toUtf8().size()>255) return false;
    const auto target=QDir::cleanPath(QDir(dir).filePath(leaf));
    const auto id=key(target);
    if (used.contains(id) || sources.contains(id)) return false;
    if (local) {
      struct stat info;
      if (!::stat(QFile::encodeName(target).constData(),&info) && identities.count({info.st_dev,info.st_ino}))
        return false;
      for (auto parent=QFileInfo(id).path();parent!="/" && parent!=".";parent=QFileInfo(parent).path())
        if (sources.contains(parent)) return false;
    }
    used.insert(id);
    names.insert(path,leaf);
  }
  return true;
}
inline bool safeLeaf(const QString &name) {
  return !name.isEmpty() && name!="." && name!=".." && !name.contains('/') && !name.contains('\\') &&
    !name.contains('\0') && !name.contains('\r') && !name.contains('\n') && name.toUtf8().size()<=255;
}
inline QString percentName(const QString &name,bool windows,const QString &invalid,bool decode) {
  QString out;
  if (decode) {
    // Decode once. A literal percent sign is encoded as %25, even before hex digits.
    static const QRegularExpression hex("^[0-9A-Fa-f]{2}$");
    for (int i=0;i<name.size();++i) {
      if (name[i]!='%' || i+2>=name.size()) {out+=name[i];continue;}
      const auto pair=name.mid(i+1,2);
      if (!pair.contains(hex)) {out+=name[i];continue;}
      const QChar c(pair.toUShort(nullptr,16));
      if (c=='/' || c=='\\' || c.unicode()<32) return {};
      if (c=='%' || invalid.contains(c) || (windows && (c=='.' || c==' ' || i==0))) {
        out+=c; i+=2;
      } else out+=name[i];
    }
    if (!safeLeaf(out)) return {};
    // Accept only escapes that this policy would generate.
    const auto encoded=percentName(out,windows,invalid,false);
    return encoded.compare(name,Qt::CaseInsensitive)==0 ? out : name;
  }
  static const QRegularExpression device("^(CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³]|CONIN\\$|CONOUT\\$)$",
    QRegularExpression::CaseInsensitiveOption);
  const bool reserved=windows && device.match(name.section('.',0,0).trimmed()).hasMatch();
  int end=name.size();
  while (windows && end && (name[end-1]=='.' || name[end-1]==' ')) --end;
  for (int i=0;i<name.size();++i) {
    const auto c=name.at(i);
    if (c=='/' || c=='\\' || c.unicode()<32) return {};
    if (invalid.contains(c) || c=='%' || i>=end || (i==0 && reserved))
      out+='%'+QString::number(c.unicode(),16).toUpper().rightJustified(2,'0');
    else out+=c;
  }
  return out;
}
inline QString convert(QString name,const Settings &settings,QStringList &reasons) {
  const bool windows=settings.namePolicy==1;
  const auto replacement=settings.nameReplacement?'-':'_';
  if (settings.fileNameCase==1) name=name.toUpper();
  if (settings.fileNameCase==2) name=name.toLower();
  if (!settings.namePolicy) return name;
  const QString invalid=windows?"<>:\"/\\|?*":":/";
  if (settings.nameReplacement>=2) {
    const auto mapped=percentName(name,windows,invalid,settings.nameReplacement==3);
    if (mapped!=name) reasons<<FscText::tr("Percent encoding");
    return mapped;
  }
  const auto before=name;
  for (int i=0;i<name.size();++i)
    if (invalid.contains(name[i]) || (windows && name[i].unicode()<32)) name[i]=replacement;
  if (name!=before) reasons<<FscText::tr("Unsupported character");
  if (windows) {
    if (name.endsWith('.') || name.endsWith(' ')) {
      reasons<<FscText::tr("Trailing space or dot");
      for (int i=name.size()-1;i>=0 && (name[i]=='.' || name[i]==' ');--i) name[i]=replacement;
    }
    static const QRegularExpression device("^(CON|PRN|AUX|NUL|COM[1-9¹²³]|LPT[1-9¹²³]|CONIN\\$|CONOUT\\$)$",
      QRegularExpression::CaseInsensitiveOption);
    if (device.match(name.section('.',0,0).trimmed()).hasMatch()) {
      reasons<<FscText::tr("Reserved device name");
      name.prepend(replacement);
    }
  }
  return name;
}
struct Item {
  QString source,target,reason;
  bool folder=false,exists=false;
  int parent=-1;
  qint64 size=0,modified=0;
  bool skipped=false;
  transfer::Metadata from,to,shown;
  transfer::Decision action=transfer::Decision::Ask;
};
struct Plan {
  Settings settings;
  bool download,upload;
  QList<Item> rows;
  QSet<QString> assigned,reserved;
  std::function<bool()> cancelled;
  QString failedPath;
  void reserve(const QStringList &paths,const QString &directory) {
    for (const auto &path:paths) {
      const auto name=QFileInfo(path).fileName();
      QStringList reasons;
      if (name==convert(name,settings,reasons)) reserved.insert(key(QDir(directory).filePath(name)));
    }
  }
  bool scan(const QString &path,QString directory,int parent=-1,int depth=0) {
    if (cancelled && cancelled()) return false;
    failedPath=path;
    if (depth>128 || rows.size()>=50000) return false;
    const QFileInfo info(path);
    auto original=info.fileName();
    if (original.isEmpty() || original=="." || original==".." || original.contains('/') ||
        original.contains('\0') || original.contains('\r') || original.contains('\n')) return false;
    std::string error;
    const auto source=transfer::inspectPath(path,download,error);
    if (!error.empty() || !source.exists || source.link || (!download && !info.isFile() && !info.isDir())) return false;
    const auto stamp=download?source.wall:info.lastModified().toMSecsSinceEpoch();
    transfer::Job filter;
    filter.settings=settings;
    filter.download=download;
    if (!filter.included(path,source.folder,source.size,download && stamp?stamp+25569LL*86400LL:stamp,error)) {
      if (!error.empty()) return false;
      if (cancelled) {
        const auto leaf=parent<0?expand(QString::fromStdString(settings.targetName),original):original;
        QStringList unused;
        rows.append(Item{path,QDir(directory).filePath(convert(leaf,settings,unused)),
                         FscText::tr("Excluded by filter"),source.folder,false,parent,source.size,stamp,true});
      }
      return true;
    }
    QStringList reasons;
    const auto proposed=convert(parent<0?expand(QString::fromStdString(settings.targetName),original):original,settings,reasons);
    if (settings.namePolicy && settings.nameReplacement>=2 && !safeLeaf(proposed)) return false;
    QString name=proposed;
    const auto taken=[&](const QString &candidate) {
      const auto pathKey=key(QDir(directory).filePath(candidate));
      return assigned.contains(pathKey) || (candidate!=original && reserved.contains(pathKey));
    };
    if (taken(name) && !settings.namePolicy) return false;
    if (taken(name)) {
      reasons<<FscText::tr("Name collision");
      int n=2;
      do { name=proposed+" ("+QString::number(n++)+")"; }
      while (taken(name));
    }
    if (name.isEmpty() || name=="." || name==".." || name.contains('/') || name.toUtf8().size()>255 ||
        ((download || upload) && name!=original && settings.nameReplacement!=3 && !transfer::validTargetName(name))) return false;
    const auto target=QDir(directory).filePath(name);
    if (download==upload && (key(target)==key(path) || key(target).startsWith(key(path)+"/"))) return false;
    assigned.insert(key(target));
    bool exists=false;
    transfer::Metadata dest;
    if (parent<0 || rows[parent].exists) {
      dest=transfer::inspectPath(target,upload,error);
      if (!error.empty()) return false;
      if ((dest.link || (dest.exists && dest.folder!=source.folder)) && !cancelled) return false;
      exists=dest.exists;
      if (exists) reasons<<FscText::tr("Destination exists");
    }
    const int index=rows.size();
    rows.append(Item{path,target,reasons.join(", "),source.folder,exists,parent,source.size,stamp,false,source,dest});
    if (!source.folder && settings.newerOnly && source.comparable() && dest.comparable() && source.wall<=dest.wall) {
      rows.last().skipped=true;
      rows.last().reason=FscText::tr("Destination is up to date");
    }
    if (source.folder && !dest.link && (!dest.exists || dest.folder)) {
      QStringList children;
      if (download) {
        const auto entries=engine::listRemoteDir(path.toStdString(),&error,true);
        if (!error.empty()) return false;
        for (const auto &e:entries) {
          if (cancelled && cancelled()) return false;
          if (e.isParent) continue;
          const auto child=QString::fromStdString(e.name);
          if (child.contains('/') || child=="." || child==".." || child.isEmpty()) return false;
          children<<QDir(path).filePath(child);
        }
      } else {
        namespace fs=std::filesystem;
        std::error_code ec;
        fs::directory_iterator it(path.toStdString(),ec);
        for (;!ec && it!=fs::directory_iterator();it.increment(ec)) {
          if (cancelled && cancelled()) return false;
          const auto raw=it->path().string();
          const auto child=QString::fromStdString(raw);
          if (child.toStdString()!=raw) return false;
          children<<child;
        }
        if (ec) return false;
      }
      if (settings.namePolicy) reserve(children,target);
      children.sort();
      for (const auto &child:children) if (!scan(child,target,index,depth+1)) return false;
    }
    return true;
  }
  static bool saves(const Item &item) {
    return item.exists && !item.skipped && !item.folder && !item.to.folder && !item.to.link;
  }
  transferSpace::Need versionSpace(const QList<Item> &items) const {
    transferSpace::Need result;
    for (const auto &item:items) if (saves(item)) result.add(item.to.size);
    return result;
  }
  transferSpace::Need required(const QList<Item> &items) const {
    transferSpace::Need need;
    for (const auto &item:items) {
      if (item.skipped || item.folder) continue;
      const auto resume=item.action==transfer::Decision::Resume?item.shown.size:0;
      const auto append=item.action==transfer::Decision::Append?item.shown.size:0;
      need.add(item.size,resume,append,upload,ftp);
    }
    if (settings.mode!=0 && (upload || download)) need.complete=false;
    return need;
  }
  bool approved=false,ftp=false,requiresDecision=false;
  QStringList roots;
  QString base;
  int session=0;
  bool decide(QWidget *parent,bool move) {
    using transfer::Decision;
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("Resolve conflicts"));
    dialog.resize(1100,540);
    QVBoxLayout layout(&dialog);
    auto *hint=new QLabel(FscText::tr("Select an action for each conflict. Skipped files stay at the source."));
    if (move && std::any_of(rows.cbegin(),rows.cend(),[](const Item &item){return item.folder;}))
      hint->setText(hint->text()+" "+FscText::tr("Files are moved individually. Source folders remain."));
    hint->setWordWrap(true);
    hint->setTextFormat(Qt::PlainText);
    layout.addWidget(hint);
    QTableWidget grid(0,6);
    grid.setObjectName("conflictGrid");
    grid.setHorizontalHeaderLabels({FscText::tr("Source"),FscText::tr("Destination"),FscText::tr("Source details"),
      FscText::tr("Destination details"),FscText::tr("Action"),FscText::tr("New name")});
    grid.setEditTriggers(QAbstractItemView::NoEditTriggers);
    layout.addWidget(&grid);
    struct Choice {int index;QComboBox *box;QLineEdit *name;};
    QList<Choice> choices;
    const auto details=[](const transfer::Metadata &m) {
      return (m.folder?FscText::tr("Folder"):QString::number(m.size)+" B")+" · "+
          (m.wall?QDateTime::fromSecsSinceEpoch(m.wall,QTimeZone::utc()).toString("yyyy-MM-dd HH:mm:ss"):FscText::tr("Unknown"));
    };
    for (int i=0;i<rows.size();++i) {
      auto &item=rows[i];
      if (item.skipped || (!item.exists && !((upload || download) && item.to.partial))) continue;
      const int r=grid.rowCount();
      grid.insertRow(r);
      item.shown=item.to;
      const bool part=!item.exists && item.to.partial && (download || upload);
      std::string error;
      if (part) {
        item.shown=transfer::inspectPath(item.target+".filepart",upload,error);
        if (!error.empty() || !item.shown.exists) return false;
      }
      const QStringList cells={item.source,item.target+(part?".filepart":""),details(item.from),details(item.shown)};
      for (int c=0;c<cells.size();++c) grid.setItem(r,c,new QTableWidgetItem(cells[c]));
      auto *box=new QComboBox;
      auto *name=new QLineEdit(QFileInfo(item.target).fileName());
      name->setEnabled(false);
      const auto option=[&](QString label,Decision action){box->addItem(label,int(action));};
      option(FscText::tr("Choose action"),Decision::Ask);
      option(FscText::tr("Skip"),Decision::Skip);
      if (!part && !item.to.link && (!item.exists || item.folder==item.to.folder))
        option(item.folder?FscText::tr("Merge folder"):FscText::tr("Overwrite"),Decision::Overwrite);
      if (!item.folder) {
        option(FscText::tr("Rename"),Decision::Rename);
        transfer::Job job;
        job.source=item.source;job.destination=item.target;job.upload=upload;job.download=download;
        job.move=move;job.settings=settings;job.sftp=(upload || download) && engine::editorSftp();
        job.pause->ftp=(upload || download) && ftp;
        if ((part && transfer::verifiedPrefix(job,item.from,item.shown)) ||
            (!part && !item.to.link && !item.to.folder && item.modified && job.ftpCandidate(item.to.size,item.size)))
          option(FscText::tr("Resume"),Decision::Resume);
        if (!part && item.exists && !item.to.folder && !item.to.link && !settings.verifyContent && !move &&
            settings.mode==0 && item.size>=0 && item.to.size>=0 &&
            item.to.size<=std::numeric_limits<qint64>::max()-item.size && (!upload || job.sftp))
          option(FscText::tr("Append"),Decision::Append);
      }
      QObject::connect(box,&QComboBox::currentIndexChanged,name,[=] {
        name->setEnabled(box->currentData().toInt()==int(Decision::Rename));
      });
      grid.setCellWidget(r,4,box);
      grid.setCellWidget(r,5,name);
      choices.append({i,box,name});
    }
    if (choices.isEmpty()) return false;
    grid.resizeColumnsToContents();
    for (int c=0;c<4;++c) grid.setColumnWidth(c,qMin(250,grid.columnWidth(c)));
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    auto *apply=buttons.addButton(FscText::tr("Apply selected action to matching conflicts"),QDialogButtonBox::ActionRole);
    apply->setObjectName("groupAction");
    QObject::connect(apply,&QPushButton::clicked,&dialog,[&]{
      if (grid.currentRow()<0) return;
      const auto picked=choices.at(grid.currentRow());
      const auto action=picked.box->currentData();
      for (const auto &c:choices) {
        const int at=c.box->findData(action);
        if (at>=0 && rows[c.index].folder==rows[picked.index].folder &&
            rows[c.index].exists==rows[picked.index].exists) c.box->setCurrentIndex(at);
      }
    });
    buttons.button(QDialogButtonBox::Ok)->setText(FscText::tr("Start transfer"));
    layout.addWidget(&buttons);
    QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,[&] {
      auto result=rows;
      QSet<QString> reservedNames;
      int next=0;
      for (int i=0;i<result.size();++i) {
        auto &item=result[i];
        const auto *c=next<choices.size() && choices[next].index==i?&choices[next++]:nullptr;
        if (item.parent>=0 && result[item.parent].skipped) item.skipped=true;
        if (item.skipped) continue;
        if (c) {
          item.action=Decision(c->box->currentData().toInt());
          if (item.action==Decision::Ask) {hint->setText(FscText::tr("Choose action"));c->box->setFocus();return;}
          if (item.action==Decision::Skip) {item.skipped=true;continue;}
          if (item.action==Decision::Rename) {
            const auto leaf=c->name->text();
            const auto dest=QFileInfo(item.target).dir().filePath(leaf);
            std::string error;
            if (!transfer::validTargetName(leaf) || leaf.toUtf8().size()>255) {
              hint->setText(FscText::tr("Enter a different file name without paths or wildcards."));return;
            }
            const auto other=transfer::inspectPath(dest,upload,error);
            if (!error.empty() || other.exists || other.partial || assigned.contains(key(dest))) {
              hint->setText(FscText::tr("Name collision"));return;
            }
            item.target=dest;
            item.action=Decision::Ask;
            item.shown=item.to=other;
            item.exists=false;
          }
        }
        if (reservedNames.contains(key(item.target))) {hint->setText(FscText::tr("Name collision"));return;}
        reservedNames.insert(key(item.target));
      }
      QStringList append;
      for (const auto &item:result) if (!item.skipped && item.action==Decision::Append)
        append<<FscText::tr("Append the entire source to %1?\nExpected final size: %2 bytes.").arg(item.target).arg(item.size+item.to.size);
      if (!append.isEmpty()) {
        QMessageBox confirm(QMessageBox::Question,FscText::tr("Append"),append.join("\n"),QMessageBox::Yes|QMessageBox::Cancel,&dialog);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::Cancel);
        if (confirm.exec()!=QMessageBox::Yes) return;
      }
      if (!transferSpace::fits(&dialog,required(result),base,upload?session:0)) return;
      versions::Backup backup(upload);
      if (backup.enabled() && !transferSpace::fits(&dialog,versionSpace(result),backup.directory(),upload?session:0)) return;
      rows=result;
      dialog.accept();
    });
    return dialog.exec()==QDialog::Accepted;
  }
  // Read-only snapshot. Decisions apply only to the reviewed metadata.
  void preview(QWidget *parent,const QStringList &paths,const QString &directory,bool move) {
    roots=paths;
    base=directory;
    session=(upload || download)?engine::activeSessionId():0;
    const auto title=FscText::tr("Transfer preview");
    QProgressDialog progress(title,FscText::tr("Cancel"),0,0,parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(200);
    progress.setAutoReset(false);
    cancelled=[&] { QCoreApplication::processEvents(); return progress.wasCanceled(); };
    auto cleanup=qScopeGuard([&] {cancelled={};});
    if (move) settings.namePolicy=0;
    if (!settings.namePolicy && (download==upload || !settings.targetName.empty())) settings.fileNameCase=0;
    QMap<QString,QString> resolved;
    if (!(settings.namePolicy && settings.nameReplacement>=2) && !settings.targetName.empty() &&
        !resolve(paths,directory,QString::fromStdString(settings.targetName),!download && !upload,resolved)) {
      progress.hide();
      QMessageBox::warning(parent,title,FscText::tr("Choose valid, distinct destination names that do not replace a source."));
      return;
    }
    if (settings.namePolicy) reserve(paths,directory);
    QString failure;
    for (const auto &path:paths) if (!scan(path,directory)) {
      if (progress.wasCanceled()) return;
      failure=FscText::tr("Incomplete preview. Cannot read or safely map this path: %1").arg(failedPath);
      break;
    }
    progress.hide();
    QDialog dialog(parent);
    dialog.setWindowTitle(title);
    dialog.resize(950,510);
    QVBoxLayout layout(&dialog);
    QLabel summary;
    summary.setTextFormat(Qt::PlainText);
    summary.setWordWrap(true);
    layout.addWidget(&summary);
    versions::Backup backup(upload);
    QTableWidget table(rows.size(),5);
    table.setObjectName("transferPreview");
    table.setHorizontalHeaderLabels({FscText::tr("Source"),FscText::tr("Destination"),FscText::tr("Action"),
                                     FscText::tr("Bytes"),FscText::tr("Reason")});
    table.setEditTriggers(QAbstractItemView::NoEditTriggers);
    table.horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    table.setColumnWidth(0,250);
    table.setColumnWidth(1,250);
    table.setColumnWidth(2,230);
    const bool grouped=!(upload && download) && std::any_of(rows.cbegin(),rows.cend(),[&](const Item &item){
      return !item.skipped && (item.exists || ((upload || download) && item.to.partial));
    });
    int files=0,conflicts=0;
    qint64 bytes=0;
    for (int i=0;i<rows.size();++i) {
      if (i%128==0 && cancelled()) return;
      const auto &item=rows[i];
      const bool conflict=item.exists || ((upload || download) && item.to.partial);
      QString action=item.skipped?FscText::tr("Skip"):
        conflict?(item.folder?FscText::tr("Merge folder"):FscText::tr("Review replacement")):
        item.folder?FscText::tr("Create folder"):FscText::tr("Create file");
      if (!item.skipped) {
        if (conflict) ++conflicts;
        if (!item.folder) {
          ++files;
          if (item.size>=0) bytes+=item.size;
        }
        if (move) {
          const bool retained=(item.folder && grouped) || ((download || upload || rows[item.parent<0?i:item.parent].folder) &&
              (settings.newerOnly || settings.excludeHidden || !settings.fileMask.empty()));
          action+=" · "+(retained?FscText::tr("Keep source"):FscText::tr("Remove source on success"));
        }
      }
      if (backup.enabled() && saves(item)) action+=" · "+FscText::tr("Back up current version");
      const QStringList cells={item.source,item.target,action,item.folder?QString():
        item.size<0?FscText::tr("Unknown"):QString::number(item.size),item.reason};
      for (int c=0;c<cells.size();++c) {
        auto *cell=new QTableWidgetItem(cells[c]);
        cell->setToolTip(cells[c].toHtmlEscaped());
        table.setItem(i,c,cell);
      }
    }
    summary.setText(FscText::tr("%1 files · %2 known bytes · %3 conflicts").arg(files).arg(bytes).arg(conflicts)+
      (failure.isEmpty()?QString():"\n"+failure));
    auto need=required(rows);
    if (!failure.isEmpty()) need.complete=false;
    auto capacity=transferSpace::check(need,directory,upload?session:0);
    summary.setText(summary.text()+"\n"+capacity.text());
    if (backup.enabled()) {
      const auto copies=transferSpace::check(versionSpace(rows),backup.directory(),upload?session:0);
      summary.setText(summary.text()+"\n"+FscText::tr("Version backups")+" · "+copies.text());
    }
    layout.addWidget(&table);
    QDialogButtonBox buttons(QDialogButtonBox::Close);
    requiresDecision=(conflicts || !failure.isEmpty()) && !(upload && download);
    if (requiresDecision && failure.isEmpty()) {
      auto *resolve=buttons.addButton(FscText::tr("Resolve conflicts"),QDialogButtonBox::ActionRole);
      resolve->setObjectName("resolveConflicts");
      QObject::connect(resolve,&QPushButton::clicked,&dialog,[&] {
        if (decide(&dialog,move)) {approved=true;dialog.accept();}
      });
    }
    layout.addWidget(&buttons);
    QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    dialog.exec();
  }
  bool review(QWidget *parent,QList<Item> &selected) const {
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("Review destination names"));
    dialog.resize(900,500);
    QVBoxLayout layout(&dialog);
    layout.addWidget(new QLabel(FscText::tr("Clear a checkmark to skip an entry and its children. Existing files require conflict review.")));
    QTableWidget table(rows.size(),3);
    table.setObjectName("destinationNames");
    table.setHorizontalHeaderLabels({FscText::tr("Source"),FscText::tr("Destination"),FscText::tr("Reason")});
    table.setEditTriggers(QAbstractItemView::NoEditTriggers);
    table.horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    for (int i=0;i<rows.size();++i) {
      const auto &item=rows[i];
      auto *from=new QTableWidgetItem(item.source);
      from->setCheckState(Qt::Checked);
      table.setItem(i,0,from);
      table.setItem(i,1,new QTableWidgetItem(item.target));
      table.setItem(i,2,new QTableWidgetItem(item.reason));
    }
    layout.addWidget(&table);
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout.addWidget(&buttons);
    QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    if (!dialog.exec()) return false;
    QSet<int> skip;
    for (int i=0;i<rows.size();++i) {
      if (skip.contains(rows[i].parent) || table.item(i,0)->checkState()!=Qt::Checked) skip.insert(i);
      else selected.append(rows[i]);
    }
    return true;
  }
  bool createFolders(const QList<Item> &items) const {
    const auto prior=upload?engine::remoteCurrentDir():std::string();
    const auto restore=qScopeGuard([&]{if (upload) engine::listRemoteDir(prior);});
    for (const auto &item:items) {
      if (!item.folder) continue;
      std::string error;
      const auto target=transfer::inspectPath(item.target,upload,error);
      if (!error.empty() || target.link || target.exists!=item.exists || (target.exists && !target.folder)) return false;
      if (target.exists) continue;
      const QFileInfo info(item.target);
      if (upload) {
        engine::listRemoteDir(info.path().toStdString(),&error);
        if (!error.empty() || !engine::remoteMakeDir(info.fileName().toStdString(),&error)) return false;
      } else if (!QDir().mkdir(item.target)) return false;
    }
    return true;
  }
};
}
