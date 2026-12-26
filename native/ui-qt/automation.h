#pragma once
#include "portable.h"
#include <algorithm>
#include <functional>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QLockFile>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>

namespace automation {
inline std::function<void(QJsonObject)> completed;
inline QString safe(QString value) {
  static const QRegularExpression secret(R"((://|[?&](sig|key|auth)=|(?:password|passwd|passphrase|token|secret|signature|authorization|api[_-]?key)\s*[:=]|[^\s/]+:[^/\s]+@|[\r\n]))",
    QRegularExpression::CaseInsensitiveOption);
  return value.contains(secret)?QStringLiteral("[…]"):value;
}
inline QString lockPath(const QString &id) {
  const auto dir=portable::state(QStandardPaths::AppConfigLocation)+"/automation";
  QDir().mkpath(dir);
  return dir+"/"+id+".lock";
}
inline QString key(QString id) { return "automation/runs/"+id; }
inline QString cancelKey(QString id) { return "automation/cancel/"+id; }
inline QJsonObject read(QString id) {
  if (QUuid(id).isNull()) return {};
  auto data=QJsonDocument::fromJson(QSettings().value(key(id)).toByteArray()).object();
  if (data["status"]=="running") {
    QLockFile lock(lockPath(id));
    lock.setStaleLockTime(0);
    if (lock.tryLock()) {
      QSettings fresh;
      fresh.sync();
      data=QJsonDocument::fromJson(fresh.value(key(id)).toByteArray()).object();
      if (data["status"]=="running") data["status"]="interrupted";
    }
  }
  return data;
}
inline QList<QJsonObject> runs() {
  QSettings settings;
  settings.sync();
  settings.beginGroup("automation/runs");
  QList<QJsonObject> list;
  for (const auto &id:settings.childKeys()) {
    const auto row=read(id);
    if (row["id"].toString()==id) list.append(row);
  }
  std::sort(list.begin(),list.end(),[](const auto &a,const auto &b){
    return a["start"].toInteger()>b["start"].toInteger();
  });
  return list;
}
inline bool requestStop(QString id) {
  if (read(id)["status"]!="running") return false;
  QSettings db;
  db.setValue(cancelKey(id),true);
  db.sync();
  return db.status()==QSettings::NoError;
}
class Run;
inline thread_local Run *active=nullptr;
class Run {
  const QString id=QUuid::createUuid().toString(QUuid::WithoutBraces);
  QLockFile lock{lockPath(id)};
  Run *previous=active;
  bool finished=false;
  qint64 poll=0;
  bool stopped=false;
  void save() {
    QSettings db;
    db.setValue(key(id),QJsonDocument(data).toJson(QJsonDocument::Compact));
    db.sync();
  }
public:
  QJsonObject data;
  Run(QString source,QString kind,QString profile,QString ref)
    :data{{"id",id},{"source",source},{"kind",kind},{"profile",safe(profile)},{"ref",safe(ref)},
          {"start",QDateTime::currentMSecsSinceEpoch()},{"status","running"}} {
    if (!lock.tryLock()) return;
    active=this;
    save();
  }
  bool cancelled() {
    const auto now=QDateTime::currentMSecsSinceEpoch();
    if (!stopped && (now>=poll || now<poll-200)) {
      QSettings db;
      db.sync();
      stopped=db.value(cancelKey(id)).toBool();
      poll=now+200;
    }
    return stopped;
  }
  void finish(QString status) {
    if (!lock.isLocked() || finished) return;
    finished=true;
    data["status"]=status;
    data["end"]=QDateTime::currentMSecsSinceEpoch();
    save();
    active=previous;
    if (completed) completed(data);
    QSettings db;
    db.remove(cancelKey(id));
    db.beginGroup("automation/runs");
    if (db.childKeys().size()>500) {
      const auto all=runs();
      for (int i=500;i<all.size();++i) if (all[i]["status"]!="running") {
        const auto old=all[i]["id"].toString();
        db.remove(old);
        QSettings().remove("webhook/results/"+old);
      }
    }
  }
  ~Run(){ if (!finished) finish("failed"); }
};
inline bool cancelled() { return active && active->cancelled(); }
inline void link(QString id) {
  if (!active) return;
  auto logs=active->data["logs"].toArray();
  if (!logs.contains(id)) logs.append(id);
  active->data["logs"]=logs;
}
}
