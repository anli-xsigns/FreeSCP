#pragma once
#include "enginebridge.h"
#include "writeguard.h"
#include "translations.h"
#include <QDir>
#include <QSettings>
#include <QMessageBox>
#include <QProgressDialog>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMap>
#include <functional>
#include <filesystem>
#include <limits>

namespace deletionReview {
inline int countLimit() { return qMax(1,QSettings().value("prefs/deleteCount",100).toInt()); }
inline int sizeLimit() { return qMax(1,QSettings().value("prefs/deleteMiB",1024).toInt()); }
struct Target {
  QString path;
  int session; // zero for local paths
};
using Targets=QList<Target>;
inline Targets changes(const std::vector<directorySync::SyncItem> &items,const QString &left,
                       const QString &right,bool remote) {
  Targets result;
  for (const auto &item:items) {
    using directorySync::Action;
    const bool second=item.action==Action::DeleteRight;
    if (!second && item.action!=Action::DeleteLeft) continue;
    result.append(Target{QDir(second?right:left).filePath(QString::fromStdString(item.name)),
                         second && remote ? engine::activeSessionId() : 0});
  }
  return result;
}
struct Scope {
  QMap<QString,QString> entries;
  qint64 bytes=0;
  bool incomplete=false,blocked=false,cancelled=false;
  bool needsReview() const {
    return incomplete || entries.size()>=countLimit() || bytes>=qint64(sizeLimit())*1048576;
  }
  bool same(const Scope &other) const {
    return entries==other.entries && bytes==other.bytes && incomplete==other.incomplete;
  }
};
inline Scope scan(const Targets &targets,std::function<bool()> stop={},bool recursive=true,bool inspectOnly=false) {
  namespace fs=std::filesystem;
  Scope result;
  const int previous=engine::activeSessionId();
  struct Restore {
    int id;
    ~Restore() {
      if (id>0 && engine::activeSessionId()!=id) {
        const int i=engine::sessionIndex(id);
        if (i>=0) engine::switchSession(i);
      }
    }
  } restore{previous};
  QMap<QString,QMap<QString,engine::DirEntry>> cache;
  for (const auto &target:targets) {
    const bool remote=target.session!=0;
    if (remote && target.session!=engine::activeSessionId()) {
      const int i=engine::sessionIndex(target.session);
      if (i<0 || !engine::connectedSession(i)) { result.blocked=true; break; }
      engine::switchSession(i);
    }
    if (!QDir::isAbsolutePath(target.path) || target.path=="/" ||
        QDir::cleanPath(target.path)!=target.path || (!inspectOnly && !writeGuard::allow(remote,target.path.toStdString()))) {
      result.blocked=true;
      break;
    }
    const auto prefix=QString::number(target.session)+" ";
    auto list=[&](const QString &dir) {
      const auto key=prefix+dir;
      if (!cache.contains(key)) {
        auto &entries=cache[key];
        std::string error;
        for (const auto &entry:engine::listRemoteDir(dir.toStdString(),&error,true)) {
          const auto name=QString::fromStdString(entry.name);
          if (entry.isParent || name=="." || name=="..") continue;
          if (name.isEmpty() || name.contains('/') || name.toStdString()!=entry.name || entries.contains(name)) {
            result.incomplete=true;
            continue;
          }
          entries.insert(name,entry);
        }
        if (!error.empty()) result.incomplete=true;
      }
      return cache.value(key);
    };
    QStringList pending{target.path};
    while (!pending.isEmpty()) {
      if (stop && stop()) { result.cancelled=true; return result; }
      if (remote && engine::activeSessionId()!=target.session) { result.blocked=true; return result; }
      const auto path=pending.takeLast(), key=prefix+path;
      if (result.entries.contains(key)) continue;
      bool folder=false,link=false;
      qint64 size=0;
      if (remote) {
        const QFileInfo info(path);
        const auto entries=list(info.path());
        const auto it=entries.constFind(info.fileName());
        if (it==entries.cend()) { result.incomplete=true; result.entries[key]="?"; continue; }
        folder=it->isDir;
        link=it->isLink;
        if (!folder && !link) size=it->size;
        if (recursive && folder && !link) {
          const auto children=list(path);
          for (auto child=children.cbegin();child!=children.cend();++child)
            pending.append(QDir(path).filePath(child.key()));
        }
      } else {
        std::error_code ec;
        const fs::path file(path.toStdString());
        const auto status=fs::symlink_status(file,ec);
        if (ec || !fs::exists(status)) { result.incomplete=true; result.entries[key]="?"; continue; }
        folder=fs::is_directory(status);
        link=fs::is_symlink(status);
        if (folder && recursive) {
          for (fs::directory_iterator i(file,ec),end; !ec && i!=end; i.increment(ec)) {
            const auto raw=i->path().string();
            const auto child=QString::fromStdString(raw);
            if (raw==child.toStdString()) pending.append(child);
            else result.incomplete=true;
            if (stop && stop()) { result.cancelled=true; return result; }
          }
        } else if (fs::is_regular_file(status)) size=fs::file_size(file,ec);
        else if (!link && !folder) result.incomplete=true;
        if (ec) result.incomplete=true;
      }
      result.entries[key]=link?"link":folder?"dir":QString::number(size);
      if (size<0 || size>std::numeric_limits<qint64>::max()-result.bytes) result.incomplete=true;
      else result.bytes+=size;
    }
  }
  return result;
}
inline QString reason() { return FscText::tr("Skipped: deletion requires additional confirmation."); }
inline bool unattended(const Targets &targets) {
  if (targets.isEmpty()) return true;
  auto scope=scan(targets);
  return !scope.blocked && !scope.cancelled && !scope.needsReview();
}
inline bool approve(QWidget *parent,const Targets &targets,const QString &operation,
                    std::function<bool()> valid=[] {return true;}) {
  if (targets.isEmpty()) return true;
  auto inspect=[&] {
    QProgressDialog progress(FscText::tr("Counting items…"),FscText::tr("Cancel"),0,0,parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    QElapsedTimer timer;
    timer.start();
    return scan(targets,[&] {
      if (timer.elapsed()>50) { timer.restart(); QCoreApplication::processEvents(); }
      return progress.wasCanceled();
    });
  };
  if (!valid()) return false;
  auto scope=inspect();
  while (valid() && !scope.cancelled) {
    if (scope.blocked) {
      QMessageBox::warning(parent,operation,FscText::tr("Write blocked by directory protection"));
      return false;
    }
    if (!scope.needsReview()) return true;
    QStringList paths;
    for (const auto &target:targets)
      paths << (target.session ? FscText::tr("Session %1").arg(target.session) : FscText::tr("Local"))+" · "+target.path;
    auto text=operation+"\n"+FscText::tr("Items including descendants: %1\nKnown size: %2 bytes")
        .arg(scope.entries.size()).arg(scope.bytes);
    if (scope.incomplete) text+="\n"+FscText::tr("Incomplete count. Some items could not be inspected.");
    text+="\n"+paths.mid(0,5).join("\n");
    QMessageBox ask(QMessageBox::Warning,FscText::tr("Confirm deletion"),text,
                    QMessageBox::Yes|QMessageBox::Cancel,parent);
    ask.setTextFormat(Qt::PlainText);
    ask.setDetailedText(paths.join("\n")+"\n\n"+scope.entries.keys().join("\n"));
    ask.setDefaultButton(QMessageBox::Cancel);
    ask.setEscapeButton(QMessageBox::Cancel);
    if (ask.exec()!=QMessageBox::Yes || !valid()) return false;
    auto current=inspect();
    if (!current.blocked && !current.cancelled && valid() && current.same(scope)) return true;
    scope=std::move(current);
  }
  return false;
}
}
