#pragma once
#include "writeguard.h"
#include "servertrash.h"
#include "filemarks.h"
#include <QCryptographicHash>
#include <QTreeWidget>
#include <QDataStream>
#include <QScopedValueRollback>
#include <QAction>
#include <sys/stat.h>
#include <cerrno>
#ifdef __linux__
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

// One group in memory only. Never replace a target or compensate a failure by deleting.
class FileUndo {
  struct Step {
    QString original,current,receipt;
    QByteArray fingerprint;
    bool done=false;
    QString result;
  };
  QList<Step> steps;
  QAction *action;
  QString title,scope,connection;
  int session=0;
  QSet<int> verified;
  bool running=false;
  quint64 generation=0;

  static bool safe(const QString &p) {
    return p.startsWith('/') && p!="/" && p==QDir::cleanPath(p) &&
           !p.contains(QChar::Null) && !p.contains('\n') && !p.contains('\r');
  }
  bool parents(QString path,bool writing) const {
    std::string error;
    auto dir=QFileInfo(path).path();
    if (!session && writing && !QFileInfo(dir).isWritable()) return false;
    while (dir!="/") {
      if (!safe(dir)) return false;
      const auto info=transfer::inspectPath(dir,session!=0,error);
      if (!error.empty() || !info.folder || info.link) return false;
      dir=QFileInfo(dir).path();
    }
    return true;
  }
  QByteArray snapshot(const QString &path) const {
    if (!safe(path) || !parents(path,false)) return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    qint64 remaining=16*1024*1024;
    int count=0;
    std::function<bool(QString,int)> walk=[&](QString p,int depth) {
      if (++count>256 || depth>32 || !safe(p)) return false;
      std::string error;
      const auto meta=transfer::inspectPath(p,session!=0,error);
      if (!error.empty() || !meta.exists || meta.link || meta.partial) return false;
      QByteArray record;
      QDataStream stream(&record,QIODevice::WriteOnly);
      stream<<p<<meta.folder<<meta.wall<<meta.size<<meta.changed;
      if (!session) {
        struct stat item{};
        if (::lstat(QFile::encodeName(p).constData(),&item) ||
            !(S_ISDIR(item.st_mode) || S_ISREG(item.st_mode))) return false;
        stream<<quint64(item.st_dev)<<quint64(item.st_ino)<<quint64(item.st_mode);
#ifdef __APPLE__
        stream<<qint64(item.st_ctimespec.tv_nsec)<<qint64(item.st_mtimespec.tv_nsec);
#else
        stream<<qint64(item.st_ctim.tv_nsec)<<qint64(item.st_mtim.tv_nsec);
#endif
      }
      hash.addData(record);
      if (!meta.folder) {
        if (!session) return true;
        if (meta.size<0 || (remaining-=meta.size)<0) return false;
        if (meta.size && !engine::readSftpPrefix(p.toStdString(),meta.size,[&](const char *data,size_t size){
              hash.addData(QByteArray::fromRawData(data,qsizetype(size)));
            })) return false;
        return transfer::inspectPath(p,true,error).sameAs(meta) && error.empty();
      }
      QStringList children;
      if (session) {
        for (const auto &e:engine::listRemoteDir(p.toStdString(),&error,true)) {
          if (e.isParent) continue;
          const auto child=QString::fromStdString(e.name);
          if (child.isEmpty() || child.contains('/') || e.isLink) return false;
          children<<child;
        }
        if (!error.empty()) return false;
      } else {
        if (!QDir(p).isReadable()) return false;
        children=QDir(p).entryList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot);
      }
      children.sort();
      for (const auto &child:children) if (!walk(QDir(p).filePath(child),depth+1)) return false;
      return true;
    };
    return walk(path,0)?hash.result():QByteArray();
  }
  bool connected() const {
    return !session || (engine::activeSessionId()==session && engine::exclusiveRenameSupported() && verified.contains(session));
  }
  QString restore(Step &step,ServerTrash &trash) {
    if (!connected()) return FscText::tr("Reconnect to the original session or enable verification.");
    std::string error;
    if (!writeGuard::allow(session!=0,step.current.toStdString()) ||
        !writeGuard::allow(session!=0,step.original.toStdString())) return writeGuard::denied;
    if (!parents(step.current,true) || !parents(step.original,true) ||
        transfer::inspectPath(step.original,session!=0,error).exists || !error.empty())
      return FscText::tr("Destination occupied or inaccessible.");
    if (step.fingerprint.isEmpty() || snapshot(step.current)!=step.fingerprint || !connected())
      return FscText::tr("Changed or unverifiable item.");
    if (!step.receipt.isEmpty()) {
      if (!trash.matches(step.receipt,step.original,step.current)) return FscText::tr("Changed or unverifiable item.");
      return trash.restore(step.receipt,step.original);
    }
    if (session) {
      if (engine::moveWithoutReplacement(step.current.toStdString(),step.original.toStdString(),error)) return {};
    } else {
      auto a=QFile::encodeName(step.current),b=QFile::encodeName(step.original);
#ifdef __APPLE__
      if (renamex_np(a.constData(),b.constData(),RENAME_EXCL)==0) return {};
#elif defined(SYS_renameat2)
      if (::syscall(SYS_renameat2,AT_FDCWD,a.constData(),AT_FDCWD,b.constData(),1)==0) return {};
#endif
    }
    return FscText::tr("Cannot rename without replacement. Check permissions.");
  }
public:
  static bool sameDevice(QString from,QString to) {
    struct stat a{},b{};
    return ::lstat(QFile::encodeName(from).constData(),&a)==0 &&
           ::stat(QFile::encodeName(QFileInfo(to).path()).constData(),&b)==0 &&
           a.st_dev==b.st_dev && !S_ISLNK(a.st_mode) && !QFileInfo::exists(to) && !QFileInfo(to).isSymLink();
  }
  std::function<void(quint64,QString,QString,bool)> report;
  bool available(quint64 token) const {
    if (!token || token!=generation || running || !connected() || !action->isEnabled()) return false;
    for (const auto &step:steps) if (!step.done && !step.fingerprint.isEmpty()) return true;
    return false;
  }
  explicit FileUndo(QAction *a):action(a) { exclude(FscText::tr("No recorded file action.")); }
  bool enabled(int id) const {return verified.contains(id);}
  void enable(int id,bool on) {
    if (on) verified.insert(id);
    else verified.remove(id);
  }
  void exclude(QString reason) {
    if (running) return;
    ++generation;
    steps.clear();
    action->setEnabled(false);
    action->setText(FscText::tr("Undo unavailable: %1").arg(reason));
  }
  quint64 begin(QString operation,QString key,QString label,int id) {
    if (running) return 0;
    exclude(FscText::tr("No verified changes."));
    title=operation; scope=key; connection=label; session=id;
    if (key.isEmpty() || (key!="local" && !id) || !connected()) {
      exclude(FscText::tr("Requires verified SFTP or local files."));
      return 0;
    }
    return generation;
  }
  void add(quint64 group,QString from,QString to,QString receipt={}) {
    if (!group || group!=generation || running || !safe(from) || !safe(to) || from==to || !connected()) return;
    auto state=snapshot(to);
    if (group!=generation || !connected()) return;
    steps.append({from,to,receipt,state,false,state.isEmpty()?FscText::tr("Changed or unverifiable item."):QString()});
    action->setEnabled(true);
    action->setText(FscText::tr("Undo %1…").arg(title));
  }
  void preview(QWidget *parent,ServerTrash trash) {
    if (steps.isEmpty() || running) return;
    QScopedValueRollback<bool> guard(running,true);
    QDialog d(parent);
    d.setWindowTitle(action->text());
    d.resize(780,340);
    auto *layout=new QVBoxLayout(&d);
    auto *label=new QLabel(connection);
    label->setTextFormat(Qt::PlainText);
    layout->addWidget(label);
    auto *rows=new QTreeWidget;
    rows->setRootIsDecorated(false);
    rows->setHeaderLabels({FscText::tr("Current path"),FscText::tr("Original path"),FscText::tr("Result")});
    for (const auto &s:steps) new QTreeWidgetItem(rows,{s.current,s.original,s.result});
    for (int i:{0,1}) rows->resizeColumnToContents(i);
    layout->addWidget(rows);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    auto *apply=buttons->addButton(FscText::tr("Undo file action"),QDialogButtonBox::ActionRole);
    apply->setObjectName("undoFiles");
    apply->setAutoDefault(false);
    buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    QObject::connect(apply,&QPushButton::clicked,&d,[&] {
      buttons->setEnabled(false);
      bool pending=false;
      for (int i=int(steps.size())-1;i>=0;--i) {
        auto &step=steps[i];
        if (step.done) continue;
        step.result=restore(step,trash);
        step.done=step.result.isEmpty();
        if (step.done) {
          step.result=FscText::tr("Done");
          fileMarks::relocate(scope,step.current,step.original);
        } else pending=true;
        if (report) report(generation,step.current,step.original,step.done);
        rows->topLevelItem(i)->setText(2,step.result);
      }
      action->setEnabled(pending);
      buttons->setEnabled(true);
      apply->setEnabled(pending);
      buttons->button(QDialogButtonBox::Cancel)->setText(FscText::tr("Close"));
    });
    d.exec();
    if (!action->isEnabled()) steps.clear();
  }
};
