#pragma once
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStorageInfo>
#include <QSaveFile>
#include <unistd.h>

// Included after Plan and File. One private, immutable file per run.
// Only the separate local registry can authorize rollback or expiry.
namespace deployment::backup {
inline QString root() {
  auto base=portable::state(QStandardPaths::AppLocalDataLocation);
  return base.isEmpty()?QString():QDir::cleanPath(base+"/deployment-backups");
}
inline QString key(QString id) {return "deploymentRuns/"+id+"/";}
inline QString path(QString id) {return root()+"/"+id+".json";}
inline bool validId(QString id) {
  return !QUuid(id).isNull() && QUuid(id).toString(QUuid::WithoutBraces)==id;
}
inline bool privateDirectory() {
  struct stat st{};
  return protectedPaths::unambiguous(false,root()) && !::lstat(QFile::encodeName(root()).constData(),&st)
      && S_ISDIR(st.st_mode) && st.st_uid==::geteuid() && !(st.st_mode&0077);
}
inline bool prepare(const Profile &profile) {
  auto dir=root();
  const auto home=protectedPaths::folded(dir)+"/";
  if (dir.isEmpty() || home.startsWith(protectedPaths::folded(profile.root=="/"?QString("/"):profile.root+"/")) ||
      !protectedPaths::unambiguous(false,dir) || !writeGuard::allow(false,dir.toStdString())) return false;
  if (!QFileInfo::exists(dir) && (!QDir().mkpath(QFileInfo(dir).path()) ||
      ::mkdir(QFile::encodeName(dir).constData(),0700)!=0)) return false;
  return privateDirectory();
}
inline QJsonObject load(const Profile &profile,QString id) {
  QSettings db;
  const auto file=path(id);
  if (!validId(id) || !privateDirectory() || !protectedPaths::unambiguous(false,file) ||
      db.value(key(id)+"profile").toString()!=profile.id) return {};
  QFile f(file);
  if (!QFileInfo(file).isFile() || !f.open(QIODevice::ReadOnly) || f.size()>220*1024*1024) return {};
  auto bytes=f.readAll();
  if (f.error()!=QFile::NoError || editguard::digest(bytes)!=db.value(key(id)+"digest").toByteArray()) return {};
  auto obj=QJsonDocument::fromJson(bytes).object();
  if (obj["version"].toInt()!=1 || obj["id"]!=id || obj["profile"]!=profile.id ||
      obj["site"]!=profile.site || obj["endpoint"]!=profile.endpoint || obj["environment"].toInt(-1)!=profile.environment ||
      obj["target"]!=profile.path || obj["files"].toArray().empty()) return {};
  for (const auto entry:obj["files"].toArray()) {
    auto item=entry.toObject();
    if (!localGit::safePath(item["path"].toString()) || !item["exists"].isBool()) return {};
    if (item["exists"].toBool()) {
      auto data=QByteArray::fromBase64(item["data"].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
      if (item["sha256"].toString().toLatin1()!=editguard::digest(data)) return {};
    }
  }
  return obj;
}
inline void expire(const Profile &profile) {
  QSettings db;
  db.beginGroup("deploymentRuns");
  auto runs=db.childGroups();
  db.endGroup();
  for (const auto &id:runs) {
    if (!validId(id)) continue;
    auto prefix=key(id);
    auto finished=db.value(prefix+"completed").toLongLong();
    if (finished<=0 || finished>QDateTime::currentSecsSinceEpoch()-30*86400 ||
        db.value(prefix+"restoring").toBool() || load(profile,id).isEmpty()) continue;
    auto file=path(id);
    if (writeGuard::allow(false,file.toStdString()) && QFile::remove(file)) db.remove("deploymentRuns/"+id);
  }
}
inline qint64 estimate(int count,qint64 bytes) {
  return (bytes+2)/3*4+count*1024LL+8192;
}
inline QString stamp(QString target) {
  engine::DirEntry e;
  std::string error;
  auto meta=transfer::inspectPath(target,true,error,nullptr,&e);
  if (!error.empty() || meta.link || meta.folder || meta.partial) return {};
  if (!meta.exists) return "missing";
  auto mode=engine::remoteFileOctal(target.toStdString());
  if (!e.mtimeSecs || mode.empty()) return {};
  return QString::number(e.mtimeSecs)+":"+QString::fromStdString(mode);
}
struct Run {
  QString id;
  bool save(const Plan &plan,const QList<File> &files,std::function<bool()> stop=[] {return false;},
            qint64 spaceLimit=std::numeric_limits<qint64>::max()) {
    const auto &p=plan.profile;
    if (!p.backupEnabled()) return true;
    if (!id.isEmpty() || !plan.allowed() || !prepare(p) || files.empty()) return false;
    id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    QJsonArray entries;
    for (const auto &item:files) {
      if (stop() || !sourceCurrent(plan,item)) return false;
      QJsonObject entry{{"path",item.path},{"exists",item.remote.exists},
        {"after",QString::fromLatin1(item.local.exists?editguard::digest(item.source):QByteArray("missing"))}};
      if (item.remote.exists) {
        if (!unchanged(plan,item)) return false;
        entry["sha256"]=QString::fromLatin1(editguard::digest(item.target));
        entry["data"]=QString::fromLatin1(item.target.toBase64());
        entry["mode"]=item.mode;
        entry["mtime"]=QString::number(item.mtime);
        if (item.mode.isEmpty() || !item.mtime) return false;
      }
      entries.append(entry);
    }
    auto bytes=QJsonDocument(QJsonObject{{"version",1},{"id",id},{"created",QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
      {"profile",p.id},{"site",p.site},{"environment",p.environment},{"endpoint",p.endpoint},
      {"target",p.path},{"files",entries}}).toJson(QJsonDocument::Compact);
    if (stop() || bytes.isEmpty() || bytes.size()+8192>qMin(spaceLimit,QStorageInfo(root()).bytesAvailable()) ||
        !writeGuard::allow(false,path(id).toStdString()) || QFileInfo::exists(path(id))) return false;
    QSaveFile output(path(id));
    if (!output.open(QIODevice::WriteOnly) || !output.setPermissions(QFile::ReadOwner|QFile::WriteOwner) ||
        output.write(bytes)!=bytes.size() || stop() || !output.commit()) return false;
    QSettings db;
    db.setValue(key(id)+"profile",p.id);
    db.setValue(key(id)+"digest",editguard::digest(bytes));
    db.sync();
    return db.status()==QSettings::NoError && !load(p,id).isEmpty();
  }
  bool record(int count,bool complete,QString target,bool removed) const {
    if (id.isEmpty()) return true;
    QSettings db;
    auto meta=stamp(target);
    if (meta.isEmpty() || (meta=="missing")!=removed) return false;
    db.setValue(key(id)+"after/"+QString::number(count-1),meta);
    db.setValue(key(id)+"verified",count);
    if (complete) db.setValue(key(id)+"completed",QDateTime::currentSecsSinceEpoch());
    db.sync();
    return db.status()==QSettings::NoError;
  }
};
}
