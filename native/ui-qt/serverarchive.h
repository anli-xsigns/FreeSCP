#pragma once
#include "writeguard.h"
#include "enginebridge.h"
#include "translations.h"
#include <QInputDialog>
#include <QMessageBox>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProgressDialog>
#include <QTimer>
#include <future>
#include <atomic>
#include <QTreeWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QLineEdit>

#include <QDialogButtonBox>
#include <QPlainTextEdit>
#include <QLabel>
#include <QVBoxLayout>
namespace serverArchive {
// Only the fixed helper is executable. Names arrive separately as JSON.
inline constexpr char helper[]=R"PY(
import base64,json,os,stat,sys,tarfile,tempfile
def valid(n):
 return n and n not in ('.','..') and '/' not in n and '\0' not in n
def append(t,fd,n,path):
 s=os.stat(n,dir_fd=fd,follow_symlinks=False)
 h=tarfile.TarInfo(path)
 h.mode=s.st_mode & 0o777
 h.mtime=int(s.st_mtime)
 if stat.S_ISLNK(s.st_mode):
  h.type=tarfile.SYMTYPE
  h.linkname=os.readlink(n,dir_fd=fd)
  t.addfile(h)
  return
 if not (stat.S_ISREG(s.st_mode) or stat.S_ISDIR(s.st_mode)): raise ValueError()
 f=os.open(n,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK,dir_fd=fd)
 try:
  if not os.path.samestat(s,os.fstat(f)): raise ValueError()
  if stat.S_ISDIR(s.st_mode):
   h.type=tarfile.DIRTYPE
   t.addfile(h)
   for child in sorted(os.listdir(f)): append(t,f,child,path+'/'+child)
  else:
   h.size=s.st_size
   with os.fdopen(f,'rb',closefd=False) as src: t.addfile(h,src)
 finally: os.close(f)
import gzip,io,hashlib
LIMIT=64*1024*1024
DIR=os.O_RDONLY|os.O_NOFOLLOW|os.O_DIRECTORY
def catalog(n,browse=False):
 if not valid(n): raise ValueError()
 with os.fdopen(os.open(n,os.O_RDONLY|os.O_NOFOLLOW|os.O_NONBLOCK),'rb') as f:
  st=os.fstat(f.fileno())
  if browse: print('reading',flush=True)
  if not stat.S_ISREG(st.st_mode) or st.st_size>LIMIT+2097152: raise ValueError()
  with gzip.GzipFile(fileobj=f) as gz: data=gz.read(LIMIT+1048577)
 if len(data)>LIMIT+1048576 or len(data)%512: raise ValueError()
 t=tarfile.open(fileobj=io.BytesIO(data),mode='r:')
 items=[]
 kinds={}
 total=0
 for h in t:
  if browse and len(items)%128==0: print("reading",flush=True)
  parts=h.name.split('/')
  if (len(items)>=4096 or len(parts)>64 or len(h.name)>1024 or
      any(not valid(p) or '\\' in p or ':' in p or not p.isprintable() for p in parts)
      or h.name in kinds or h.sparse is not None or h.size<0 or
      (h.type not in (tarfile.DIRTYPE,tarfile.REGTYPE,tarfile.AREGTYPE) and not (browse and h.issym())) or
      (h.isdir() and h.size)): raise ValueError()
  total+=h.size
  if total>LIMIT: raise ValueError()
  kinds[h.name]=h.isdir()
  items.append([h.name,h.isdir(),h.size,h.issym()])
 if len(data)<t.offset+1024 or any(data[t.offset:]): raise ValueError()
 for name in kinds:
  while '/' in name:
   name=name.rsplit('/',1)[0]
   if kinds.get(name,True)==False: raise ValueError()
 return t,items,hashlib.sha256(data).hexdigest()
def descend(parts,write):
 fd=os.open('.',DIR)
 try:
  for p in parts:
   if write:
    try: os.mkdir(p,0o700,dir_fd=fd)
    except FileExistsError: pass
   child=os.open(p,DIR,dir_fd=fd)
   os.close(fd)
   fd=child
  return fd
 except:
  os.close(fd)
  raise
def conflict(parts,directory):
 try:
  fd=descend(parts[:-1],False)
  try:
   s=os.stat(parts[-1],dir_fd=fd,follow_symlinks=False)
   if stat.S_ISLNK(s.st_mode) or (directory and not stat.S_ISDIR(s.st_mode)): raise ValueError()
   return not directory
  finally: os.close(fd)
 except FileNotFoundError: return False
def unpack(q):
 n=q['target']
 t,items,key=catalog(q['archive'])
 skips=[]
 for name,directory,size,link in items:
  if conflict([n]+name.split('/'),directory): skips.append(name)
 key=hashlib.sha256((key+json.dumps(skips)).encode()).hexdigest()
 if q['op']=='preview':
  out=dict(state='ready',items=items,key=key,skips=skips)
  if len(json.dumps(out))>1200000: raise ValueError()
  return out
 if key!=q['key']: raise ValueError()
 count=0
 try:
  for h in t.getmembers():
   if h.name in skips: continue
   parts=[n]+h.name.split('/')
   fd=descend(parts if h.isdir() else parts[:-1],True)
   try:
    if not h.isdir():
     dest=parts[-1]
     tmp='.freescp-'+os.urandom(16).hex()
     stream=os.open(tmp,os.O_CREAT|os.O_EXCL|os.O_WRONLY,0o600,dir_fd=fd)
     try:
      with os.fdopen(stream,'wb') as out:
       payload=t.extractfile(h).read(h.size+1)
       if len(payload)!=h.size: raise ValueError()
       out.write(payload)
       out.flush()
       os.fsync(out.fileno())
      os.link(tmp,dest,src_dir_fd=fd,dst_dir_fd=fd,follow_symlinks=False)
     finally: os.unlink(tmp,dir_fd=fd)
    count+=1
   finally: os.close(fd)
 except Exception: return dict(state='partial',count=count,skipped=len(skips))
 return dict(state='ok',count=count,skipped=len(skips))
def run(q):
 os.chdir(q['root'])
 if q['op'] in ('browse','check'):
  t,items,key=catalog(q['archive'],True)
  if q['op']=='check': return dict(state='ok',key=key)
  out=dict(state='ok',key=key,items=items)
  if len(json.dumps(out))>1200000: raise ValueError()
  return out
 n=q['target']
 if not valid(n): return {'state':'invalid'}
 if q['op'] in ('preview','extract'): return unpack(q)
 if os.path.lexists(n): return {'state':'exists'}
 names=q['files']
 if not names or not all(valid(x) and os.path.lexists(x) for x in names): raise ValueError()
 if q['op']=='probe': return {'state':'ready'}
 if q['op']!='create': raise ValueError()
 fd,tmp=tempfile.mkstemp(dir='.',prefix='.freescp-')
 try:
  with os.fdopen(fd,'wb') as dst:
   with tarfile.open(mode='w:gz',fileobj=dst) as t:
    for x in names: append(t,None,x,x)
   dst.flush()
   os.fsync(dst.fileno())
  os.link(tmp,n)
 finally: os.unlink(tmp)
 return {'state':'ok'}
try: result=run(json.loads(base64.b64decode(sys.argv[1]).decode()))
except Exception: result={'state':'failed'}
data=base64.b64encode(json.dumps(result).encode()).decode()
for i in range(0,len(data),1024): print('FSC:'+data[i:i+1024])
)PY";

inline QJsonObject call(QWidget *parent,int id,QJsonObject input,bool writable=false) {
#ifdef FREESCP_SYNC_TEST
  qInfo()<<"archive request"<<input["op"].toString();
#endif
  auto run=engine::archiveCommand(id);
  if (!run) return {};
  const auto args=QJsonDocument(input).toJson(QJsonDocument::Compact).toBase64();
  const bool browsing=input["op"]=="browse" || input["op"]=="check";
  std::atomic_bool cancel=false;
  auto task=std::async(std::launch::async,[run,args,&cancel] {
    return run(qCompress(QByteArray(helper),9).mid(4).toBase64().toStdString(),args.toStdString(),[&]{return cancel.load();});
  });
  QProgressDialog progress(FscText::tr("Checking server archive…"),QString(),0,0,parent);
  if (browsing) {
    progress.setCancelButtonText(FscText::tr("Cancel"));
    QObject::connect(&progress,&QProgressDialog::canceled,[&]{cancel=true;});
    progress.setWindowModality(Qt::ApplicationModal);
  } else progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(0);
  if (writable) progress.setLabelText(FscText::tr("Writing server archive data…"));
  if (browsing) progress.show();
  while (task.wait_for(std::chrono::milliseconds(15))!=std::future_status::ready)
    QCoreApplication::processEvents(browsing?QEventLoop::AllEvents:QEventLoop::ExcludeUserInputEvents,10);
  if (cancel) return {{"state","cancelled"}};
  return QJsonDocument::fromJson(QByteArray::fromBase64(QByteArray::fromStdString(task.get()))).object();
}

inline bool confirm(QWidget *parent,const QString &text) {
  QMessageBox box(QMessageBox::Question,FscText::tr("Server archive"),QString(),
                  QMessageBox::Ok|QMessageBox::Cancel,parent);
  box.setTextFormat(Qt::PlainText);
  box.setText(text);
  box.setDefaultButton(QMessageBox::Cancel);
  return box.exec()==QMessageBox::Ok;
}

inline bool create(QWidget *parent,int id,QString root,QStringList files) {
  const auto title=FscText::tr("Create server archive…");
  if (files.isEmpty()) {QMessageBox::information(parent,title,FscText::tr("Select files or folders first."));return false;}
  QString name="archive.tar.gz";
  for (;;) {
    bool ok=false;
    name=QInputDialog::getText(parent,title,FscText::tr("New archive name (.tar.gz)"),QLineEdit::Normal,name,&ok);
    if (!ok) return false;
    if (!name.endsWith(".tar.gz") || name.contains('/')) continue;
    QJsonObject q{{"root",root},{"files",QJsonArray::fromStringList(files)},{"target",name},{"op","probe"}};
    auto state=call(parent,id,q)["state"].toString();
    if (state=="exists") {
      if (!confirm(parent,FscText::tr("Target exists. Choose another name?"))) return false;
      continue;
    }
    if (state!="ready") {
      QMessageBox::warning(parent,title,FscText::tr("Server archive unavailable. Check SSH, Python 3 and read permissions."));
      return false;
    }
    if (!confirm(parent,FscText::tr("Server supports tar.gz via Python 3.\nTarget: %1\nSelection:\n%2")
                 .arg(QDir(root).filePath(name),files.join('\n')))) return false;
    if (!writeGuard::allow(true,QDir(root).filePath(name).toStdString())) return false;
    q["op"]="create";
    if (call(parent,id,q,true)["state"]=="ok") return true;
    QMessageBox::warning(parent,title,FscText::tr("Archive creation failed. Check free space, permissions and target name."));
    return false;
  }
}
inline bool extract(QWidget *parent,int id,QString root,QStringList files) {
  const auto title=FscText::tr("Extract server archive…");
  if (files.size()!=1) {QMessageBox::information(parent,title,FscText::tr("Select one tar.gz archive."));return false;}
  bool ok=false;
  auto name=QInputDialog::getText(parent,title,FscText::tr("Destination folder name"),
                                  QLineEdit::Normal,"extracted",&ok);
  if (!ok) return false;
  QJsonObject q{{"root",root},{"archive",files.front()},{"target",name},{"op","preview"}};
  auto result=call(parent,id,q);
  if (result["state"]!="ready") {
    QMessageBox::warning(parent,title,FscText::tr("Cannot safely read archive or destination. Requires SSH and Python 3. No links, up to 4096 entries and 64 MiB of file data."));
    return false;
  }
  auto items=result["items"].toArray(), skips=result["skips"].toArray();
  QStringList lines;
  qint64 total=0;
  for (auto row:items) {
    auto item=row.toArray();
    total+=item.at(2).toInteger();
    lines<<((skips.contains(item.first())?FscText::tr("Skip existing: "):QString())+
            item.first().toString()+(item.at(1).toBool()?"/":""));
  }
  QDialog dlg(parent);
  dlg.setWindowTitle(title);
  auto *layout=new QVBoxLayout(&dlg);
  auto *summary=new QLabel(&dlg);
  summary->setTextFormat(Qt::PlainText);
  summary->setText(FscText::tr("%1 → %2\n%3 entries, %4 bytes. Skip %5 existing files.")
                   .arg(files.front(),QDir(root).filePath(name)).arg(items.size()).arg(total).arg(skips.size()));
  layout->addWidget(summary);
  auto *list=new QPlainTextEdit(&dlg);
  list->setReadOnly(true);
  list->setPlainText(lines.join('\n'));
  layout->addWidget(list);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel,&dlg);
  layout->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  dlg.resize(580,400);
  if (!dlg.exec()) return false;
  if (!writeGuard::allow(true,QDir(root).filePath(name).toStdString())) return false;
  q["op"]="extract";
  q["key"]=result["key"];
  auto out=call(parent,id,q,true);
  if (out["state"]=="ok") return true;
  QMessageBox::warning(parent,title,out["state"]=="partial"?
      FscText::tr("Extraction stopped after %1 entries. Created folders may remain.").arg(out["count"].toInt()):
      FscText::tr("Extraction failed or the archive changed. Refresh to check for partial results."));
  return true;
}
inline void browse(QWidget *parent,int id,QString root,QStringList files) {
  const auto title=FscText::tr("Browse server archive…");
  if (files.size()!=1) {QMessageBox::information(parent,title,FscText::tr("Select one tar.gz archive."));return;}
  QJsonObject q{{"root",root},{"archive",files.front()},{"op","browse"}};
  auto result=call(parent,id,q);
  if (result["state"]=="cancelled") return;
  if (result["state"]!="ok" || !result["items"].isArray()) {
    QMessageBox::warning(parent,title,FscText::tr("Cannot read archive. Check format, permissions and archive limits."));
    return;
  }
  struct Entry {bool dir,link; qint64 size;};
  QMap<QString,Entry> entries;
  for (auto row:result["items"].toArray()) {
    auto item=row.toArray();
    auto name=item.at(0).toString();
    entries.insert(name,{item.at(1).toBool(),item.at(3).toBool(),item.at(2).toInteger()});
    while (name.contains('/')) {
      name.truncate(name.lastIndexOf('/'));
      if (entries.contains(name)) break;
      entries.insert(name,{true,false,0});
    }
  }
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Archive (read-only) — %1").arg(files.front()));
  auto *box=new QVBoxLayout(&dlg);
  auto *bar=new QHBoxLayout;
  auto *back=new QPushButton(FscText::tr("Back"),&dlg);
  auto *path=new QLineEdit(&dlg);
  auto *verify=new QPushButton(FscText::tr("Check for changes"),&dlg);
  back->setAutoDefault(false);
  verify->setAutoDefault(false);
  bar->addWidget(back);
  bar->addWidget(path);
  bar->addWidget(verify);
  box->addLayout(bar);
  auto *search=new QLineEdit(&dlg);
  search->setPlaceholderText(FscText::tr("Search all archive paths"));
  box->addWidget(search);
  auto *tree=new QTreeWidget(&dlg);
  tree->setRootIsDecorated(false);
  tree->setHeaderLabels({FscText::tr("Archive path"),FscText::tr("Type"),FscText::tr("Bytes")});
  tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
  box->addWidget(tree);
  auto *close=new QDialogButtonBox(QDialogButtonBox::Close,&dlg);
  close->button(QDialogButtonBox::Close)->setAutoDefault(false);
  box->addWidget(close);
  QObject::connect(close,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  QString here;
  QStringList history;
  auto show=[&]{
    path->setText("/"+here);
    back->setEnabled(!history.isEmpty());
    tree->clear();
    for (auto it=entries.cbegin();it!=entries.cend();++it) {
      auto name=it.key();
      if (!search->text().isEmpty()) {
        if (!name.contains(search->text(),Qt::CaseInsensitive)) continue;
      } else if ((name.contains('/')?name.left(name.lastIndexOf('/')):QString())!=here) continue;
      auto type=it->dir?FscText::tr("Folder"):it->link?FscText::tr("Link"):FscText::tr("File");
      new QTreeWidgetItem(tree,{name,type,it->dir?QString():QString::number(it->size)});
    }
  };
  auto enter=[&](QString next){
    if (!next.isEmpty() && (!entries.contains(next) || !entries.value(next).dir)) {
      path->setText("/"+here);
      return;
    }
    if (next!=here) history.append(here);
    here=next;
    search->clear();
    show();
  };
  QObject::connect(search,&QLineEdit::textChanged,&dlg,show);
  QObject::connect(tree,&QTreeWidget::itemActivated,&dlg,[&](QTreeWidgetItem *item){
    QString name=item->text(0);
    if (entries.value(name).dir) enter(name);
  });
  QObject::connect(back,&QPushButton::clicked,&dlg,[&]{
    if (history.isEmpty()) return;
    here=history.takeLast();
    search->clear();
    show();
  });
  QObject::connect(path,&QLineEdit::returnPressed,&dlg,[&]{
    auto name=path->text();
    if (name.startsWith('/')) name.remove(0,1);
    if (name.endsWith('/')) name.chop(1);
    enter(name);
  });
  QObject::connect(verify,&QPushButton::clicked,&dlg,[&]{
    q["op"]="check";
    auto checked=call(&dlg,id,q);
    if (checked["state"]=="cancelled") return;
    if (checked["state"]!="ok" || checked["key"]!=result["key"]) {
      tree->clear();
      QMessageBox::warning(&dlg,title,FscText::tr("Archive changed or unavailable. Reopen to reload."));
      dlg.reject();
    }
  });
  show();
  dlg.resize(700,480);
  dlg.exec();
}
}
