#pragma once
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
def run(q):
 os.chdir(q['root'])
 n=q['target']
 if not valid(n): return {'state':'invalid'}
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
  auto run=engine::archiveCommand(id);
  if (!run) return {};
  const auto args=QJsonDocument(input).toJson(QJsonDocument::Compact).toBase64();
  auto task=std::async(std::launch::async,[run,args] {
    return run(qCompress(QByteArray(helper),9).mid(4).toBase64().toStdString(),args.toStdString());
  });
  QProgressDialog progress(FscText::tr("Checking server archive…"),QString(),0,0,parent);
  progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(0);
  if (writable) progress.setLabelText(FscText::tr("Writing server archive data…"));
  while (task.wait_for(std::chrono::milliseconds(15))!=std::future_status::ready)
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents,10);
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
    q["op"]="create";
    if (call(parent,id,q,true)["state"]=="ok") return true;
    QMessageBox::warning(parent,title,FscText::tr("Archive creation failed. Check free space, permissions and target name."));
    return false;
  }
}
}
