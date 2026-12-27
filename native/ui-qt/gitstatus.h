#pragma once
#include "translations.h"
#include <QProcess>
#include <QFileInfo>
#include <QDir>
#include <QElapsedTimer>
#include <QTimer>
#include <QThreadPool>
#include <atomic>
#include <future>

namespace localGit {
struct State {
  QByteArray xy;
  QString text() const {
    if (xy.isEmpty()) return "—";
    if (xy=="  ") return FscText::tr("Unchanged");
    if (xy=="??") return FscText::tr("Untracked");
    if (xy.contains('U') || xy=="AA" || xy=="DD") return FscText::tr("Conflict");
    auto label=[](char c) {
      switch (c) {
        case 'A': return FscText::tr("New");
        case 'M': return FscText::tr("Modified");
        case 'T': return FscText::tr("Type changed");
        case 'C': return FscText::tr("Copied");
        case 'R': return FscText::tr("Renamed");
        case 'D': return FscText::tr("Deleted");
        default: return FscText::tr("Unknown");
      }
    };
    QStringList parts;
    if (xy.at(0)!=' ') parts<<FscText::tr("Staged: %1").arg(label(xy.at(0)));
    if (xy.at(1)!=' ') parts<<FscText::tr("Local: %1").arg(label(xy.at(1)));
    return parts.join(" · ");
  }
};
using States=QHash<QString,State>;
using Stop=std::shared_ptr<std::atomic_bool>;
inline QProcessEnvironment environment() {
  QProcessEnvironment env;
  env.insert("PATH","/usr/bin:/bin:/usr/local/bin:/opt/homebrew/bin");
  env.insert("GIT_CONFIG_NOSYSTEM","1");
  env.insert("GIT_CONFIG_GLOBAL","/dev/null");
  env.insert("GIT_OPTIONAL_LOCKS","0");
  env.insert("GIT_NO_LAZY_FETCH","1");
  env.insert("GIT_NO_REPLACE_OBJECTS","1");
  env.insert("GIT_ALLOW_PROTOCOL","");
  env.insert("GIT_TERMINAL_PROMPT","0");
  env.insert("LC_ALL","C");
  return env;
}
inline bool run(QString dir,QStringList args,QByteArray &out,Stop stop,int emptyCode=-1) {
  if (*stop || !QFileInfo("/usr/bin/git").isExecutable()) return false;
  QProcess proc;
  proc.setWorkingDirectory(dir);
  proc.setProcessEnvironment(environment());
  proc.setStandardErrorFile(QProcess::nullDevice());
  proc.setStandardInputFile(QProcess::nullDevice());
  QStringList fixed={"-c","core.fsmonitor=false","-c","core.hooksPath=/dev/null",
    "-c","core.untrackedCache=false","-c","submodule.recurse=false","-c","core.quotePath=false"};
  proc.start("/usr/bin/git",fixed+args,QIODevice::ReadOnly);
  QElapsedTimer deadline;
  deadline.start();
  out.clear();
  while (proc.state()!=QProcess::NotRunning) {
    proc.waitForFinished(80);
    out+=proc.readAllStandardOutput();
    if (*stop || deadline.elapsed()>20000 || out.size()>64*1024*1024) {
      proc.kill();
      proc.waitForFinished(1000);
      return false;
    }
  }
  return proc.error()!=QProcess::FailedToStart && proc.exitStatus()==QProcess::NormalExit &&
         (proc.exitCode()==0 || (proc.exitCode()==emptyCode && out.isEmpty()));
}
inline bool safeConfig(QString dir,Stop stop) {
  QByteArray raw;
  // External content filters may execute arbitrary programs and touch the
  // network. Do not collect status for repositories that require them.
  if (!run(dir,{"config","--name-only","--get-regexp",R"(^(filter\..*\.(clean|process)|extensions\.partialclone|remote\..*\.promisor)$)"},raw,stop,1) ||
      !raw.isEmpty()) return false;
  return true;
}
inline States inspect(QString dir,Stop stop) {
  QByteArray raw;
  if (!run(dir,{"rev-parse","--show-toplevel"},raw,stop) || !raw.endsWith('\n')) return {};
  raw.chop(1);
  auto root=QFile::decodeName(raw);
  auto rel=QDir(root).relativeFilePath(QFileInfo(dir).canonicalFilePath());
  if (rel.startsWith("../") || rel==".." || QDir::isAbsolutePath(rel)) return {};
  auto prefix=rel=="."?QByteArray():QFile::encodeName(rel+"/");
  if (!safeConfig(dir,stop)) return {};
  if (!run(dir,{"ls-files","--stage","-z","--","."},raw,stop)) return {};
  States result;
  for (const auto &entry:raw.split('\0')) {
    auto tab=entry.indexOf('\t');
    if (tab<0 || entry.startsWith("160000 ")) continue;
    auto path=entry.mid(tab+1);
    if (!path.contains('/')) result[QFile::decodeName(path)]={"  "};
  }
  if (!run(dir,{"status","--porcelain=v1","-z","--untracked-files=all","--ignore-submodules=all","--renames"},raw,stop)) return {};
  const auto records=raw.split('\0');
  for (int i=0;i<records.size();++i) {
    const auto &record=records[i];
    if (record.isEmpty()) continue;
    if (record.size()<4 || record[2]!=' ') return {};
    auto xy=record.left(2),path=record.mid(3);
    if (xy.contains('R') || xy.contains('C')) ++i;
    if (!path.startsWith(prefix)) continue;
    path.remove(0,prefix.size());
    if (!path.contains('/')) result[QFile::decodeName(path)]={xy};
  }
  return result;
}
class Reader {
  QTimer timer;
  Stop stop;
  std::future<States> result;
public:
  States states;
  bool pending() const {return timer.isActive();}
  void clear() {
    if (stop) *stop=true;
    timer.stop();
    states.clear();
  }
  ~Reader() {clear();}
  explicit Reader(std::function<void()> changed) {
    QObject::connect(&timer,&QTimer::timeout,&timer,[this,changed] {
      if (result.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) return;
      timer.stop();
      try {states=result.get();} catch (...) {states.clear();}
      changed();
    });
  }
  void read(QString path) {
    clear();
    stop=std::make_shared<std::atomic_bool>(false);
    auto task=std::make_shared<std::packaged_task<States()>>([path,flag=stop]{return inspect(path,flag);});
    result=task->get_future();
    QThreadPool::globalInstance()->start([task]{(*task)();});
    timer.start(90);
  }
};
}
