#pragma once
#include "portable.h"
#include "translations.h"
#include <QDateTime>
#include <QDialog>
#include <QFileInfo>
#include <QFile>
#include <QSettings>
#include <QDir>
#include <QComboBox>
#include <QSpinBox>
#include <QLineEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QMessageBox>
#include <QFileDialog>
#include <QScopeGuard>
#include <QStandardPaths>
#include <QPushButton>
#include <mutex>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/file.h>

namespace sessionLogs {
struct Options {
  int level=1, kib=1024, keep=3;
  QString directory;
  static Options load() {
    QSettings s;
    s.beginGroup("sessionLogs");
    auto dir=qEnvironmentVariable("FREESCP_LOG_DIR");
    if (dir.isEmpty()) {
#ifdef Q_OS_MACOS
      dir=QDir::homePath()+"/Library/Logs/FreeSCP";
#else
      dir=qEnvironmentVariable("XDG_STATE_HOME",QDir::homePath()+"/.local/state")+"/freescp";
#endif
    }
    return {qBound(0,s.value("level",1).toInt(),2),qBound(1,s.value("kib",1024).toInt(),102400),
      qBound(1,s.value("keep",3).toInt(),20),portable::active()?portable::root+"/state/logs":s.value("directory",dir).toString()};
  }
  void save() const {
    QSettings s;
    s.beginGroup("sessionLogs");
    s.setValue("level",level);
    s.setValue("kib",kib);
    s.setValue("keep",keep);
    s.setValue("directory",directory);
    s.sync();
  }
};
// No arbitrary command, path, server reply or authentication data enters a record.
inline QByteArray event(const std::string &s,int level) {
  if (!level) return {};
  auto starts=[&](const char *prefix){return s.rfind(prefix,0)==0;};
  if (starts("===")) return "application started";
  if (starts("shutdown:")) return "shutdown";
  if (starts("connect(")) return "connection started";
  if (starts("  connect: OK")) return "connected";
  if (starts("  connect:")) return "connection failed or cancelled";
  if (starts("reconnect:")) return "reconnect";
  if (starts("idle:")) return "connection lost";
  if (starts("  engine error")) return "engine error";
  for (const std::string op:{"upload","download","delete"}) {
    const auto prefix="  "+op+": ";
    if (!starts(prefix.c_str())) continue;
    if (s==prefix+"OK") return QByteArray::fromStdString(op)+" completed";
    if (s.find("failed")!=std::string::npos || s.find("EXCEPTION")!=std::string::npos ||
        s.find("not connected")!=std::string::npos) return QByteArray::fromStdString(op)+" failed";
    if (level==2) return QByteArray::fromStdString(op)+" progress";
  }
  if (level==1) return {};
  if (starts("  OnPromptUser")) return "authentication prompt";
  if (starts("  OnQueryUser")) return "server question";
  if (starts("  query")) return "question handled";
  if (starts("  info:")) return "connection progress";
  if (starts("uploadToRemote")) return "upload started";
  if (starts("downloadFromRemote")) return "download started";
  if (starts("remoteDelete")) return "delete started";
  if (starts("[ui]")) return "interface event";
  return "engine event";
}
inline QByteArray file(int n) {
  return n ? "session.log."+QByteArray::number(n) : QByteArray("session.log");
}
class Writer {
  std::mutex mutex;
  Options options;
  bool failed=false;
  bool append(const QByteArray &line,bool cleanup=false) {
    if (!options.directory.startsWith('/') || options.directory.contains(QChar(0))) return false;
    const auto base=QFile::encodeName(options.directory);
    if (!QDir().mkpath(options.directory)) return false;
    const int parent=::open(base.constData(),O_DIRECTORY|O_NOFOLLOW|O_RDONLY|O_CLOEXEC);
    if (parent<0) return false;
    const auto closeParent=qScopeGuard([&]{::close(parent);});
    constexpr auto folder="FreeSCP-Sessions";
    if (::mkdirat(parent,folder,0700)<0 && errno!=EEXIST) return false;
    const int dir=::openat(parent,folder,O_DIRECTORY|O_NOFOLLOW|O_RDONLY|O_CLOEXEC);
    if (dir<0) return false;
    const auto closeDir=qScopeGuard([&]{::close(dir);});
    struct stat st{};
    if (::fstat(dir,&st)!=0 || st.st_uid!=getuid() || (st.st_mode&077) || !(st.st_mode&0200) ||
        ::flock(dir,LOCK_EX|LOCK_NB)!=0) return false;
    const QByteArray signature="FreeSCP session log v1\n";
    auto safe=[&](int n) {
      if (::fstatat(dir,file(n).constData(),&st,AT_SYMLINK_NOFOLLOW)!=0) return errno==ENOENT;
      if (!S_ISREG(st.st_mode) || st.st_nlink!=1 || st.st_uid!=getuid() || (st.st_mode&077)) return false;
      const int in=::openat(dir,file(n).constData(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
      if (in<0) return false;
      QByteArray header(signature.size(),char(0));
      const auto count=::read(in,header.data(),header.size());
      ::close(in);
      return count==header.size() && header==signature;
    };
    auto drop=[&](int n) {
      return safe(n) && (!::unlinkat(dir,file(n).constData(),0) || errno==ENOENT);
    };
    const auto limit=options.kib*1024LL;
    if (cleanup) for (int i=1;i<20;++i) {
      if (!safe(i)) return false;
      if (!::fstatat(dir,file(i).constData(),&st,AT_SYMLINK_NOFOLLOW) &&
          (i>=options.keep || st.st_size>limit) && !drop(i)) return false;
    }
    if (!safe(0)) return false;
    if (::fstatat(dir,file(0).constData(),&st,AT_SYMLINK_NOFOLLOW)==0 && st.st_size+line.size()>limit) {
      if (!drop(options.keep-1)) return false;
      for (int i=options.keep-2;i>=0;--i) {
        if (!safe(i)) return false;
        if (::renameat(dir,file(i).constData(),dir,file(i+1).constData()) && errno!=ENOENT) return false;
      }
#ifdef FREESCP_SYNC_TEST
      if (failReopen) ::mkdirat(dir,file(0).constData(),0700);
#endif
    }
    const int fd=::openat(dir,file(0).constData(),O_WRONLY|O_CREAT|O_APPEND|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK,0600);
    if (fd<0) return false;
    const auto closeFile=qScopeGuard([&]{::close(fd);});
    if (::fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_uid!=getuid() || st.st_nlink!=1 || (st.st_mode&077)) return false;
    const auto payload=st.st_size ? line : signature+line;
    return ::write(fd,payload.constData(),payload.size())==payload.size();
  }
public:
#ifdef FREESCP_SYNC_TEST
  bool failReopen=false;
#endif
  QString path() {
    std::lock_guard<std::mutex> guard(mutex);
    return options.directory+"/FreeSCP-Sessions/session.log";
  }
  bool configure(const Options &o) {
    std::lock_guard<std::mutex> guard(mutex);
    options=o;
    failed=false;
    if (!options.level) return true;
    failed=!append(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs).toUtf8()+" logging enabled\n",true);
    if (failed) return false;
    return true;
  }
  int level() {
    std::lock_guard<std::mutex> guard(mutex);
    return options.level;
  }
  bool error() {
    std::lock_guard<std::mutex> guard(mutex);
    return failed;
  }
  void write(const std::string &msg) {
    std::lock_guard<std::mutex> guard(mutex);
    if (failed) return;
    const auto entry=event(msg,options.level);
    if (!entry.isEmpty()) failed=!append(QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs).toUtf8()+" "+entry+"\n");
  }
};
inline Writer &writer() { static auto *instance=new Writer; return *instance; }
inline QString warning() {return FscText::tr("Cannot write private session logs. Logging stopped. Choose a writable folder.");}
inline void configure(QWidget *parent) {
  auto o=Options::load();
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Session logging"));
  QFormLayout form(&dialog);
  QComboBox level;
  level.addItems({FscText::tr("Off"),FscText::tr("Standard"),FscText::tr("Diagnostic")});
  level.setCurrentIndex(o.level);
  form.addRow(FscText::tr("Detail"),&level);
  QLineEdit dir(o.directory);
  QPushButton browse(FscText::tr("Browse…"));
  form.addRow(&browse,&dir);
  QObject::connect(&browse,&QPushButton::clicked,&dialog,[&] {
    const auto path=QFileDialog::getExistingDirectory(&dialog,dialog.windowTitle(),dir.text());
    if (!path.isEmpty()) dir.setText(path);
  });
  QSpinBox size,keep;
  size.setRange(1,102400);
  size.setValue(o.kib);
  keep.setRange(1,20);
  keep.setValue(o.keep);
  form.addRow(FscText::tr("Maximum KiB per file"),&size);
  form.addRow(FscText::tr("Files including current"),&keep);
  QDialogButtonBox actions(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  form.addRow(&actions);
  QObject::connect(&actions,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(&actions,&QDialogButtonBox::accepted,&dialog,[&] {
    o={level.currentIndex(),size.value(),keep.value(),dir.text()};
    o.save();
    if (!writer().configure(o)) QMessageBox::warning(&dialog,dialog.windowTitle(),warning());
    else dialog.accept();
  });
  dialog.exec();
}
}
