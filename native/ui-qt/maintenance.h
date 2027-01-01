#pragma once
#include "syncschedule.h"
#include "servertrash.h"
#include "serverarchive.h"
#include "production.h"

namespace maintenance {
enum Action {Space,Archive,Trash};
inline QString title(int action) {
  if (action==Archive) return FscText::tr("Archive folder");
  if (action==Trash) return FscText::tr("Server trash cleanup");
  return FscText::tr("Check free space");
}
struct Job {
  QString id,site,endpoint,path,profile;
  int action=Space,days=0;
  QString key() const {return "maintenance/"+id;}
  bool valid() const {
    return !QUuid(id).isNull() && !site.isEmpty() && !site.contains('/') && !site.contains('@') &&
      endpoint.size()==64 && path.startsWith('/') && QDir::cleanPath(path)==path &&
      !path.contains(QChar::Null) && automation::safe(path)==path && action>=Space && action<=Trash &&
      (action==Space || path!="/") && (action!=Trash || (days>=1 && days<=3650));
  }
  QString description() const {return profile+" · "+title(action)+" · "+path;}
  QString archive(qint64 slot) const {
    return QDir(QFileInfo(path).path()).filePath("freescp-"+id.left(8)+"-"+
        QDateTime::fromSecsSinceEpoch(slot,Qt::UTC).toString("yyyyMMdd-HHmmss")+".tar.gz");
  }
  QVariantMap fields() const {
    return {{"site",site},{"endpoint",endpoint},{"path",path},{"profile",profile},{"action",action},{"days",days}};
  }
  QByteArray binding(const scheduled::Plan &plan) const {
    if (!valid() || !engine::editorSftp() || plan.mode!=1 || !plan.time.isValid() ||
        !QTimeZone(plan.zone).isValid() || production::marked(site)) return {};
    QString pin;
    for (const auto &row:engine::sessionInformation().session)
      if (row.label=="Server host key fingerprint (SHA-256)") pin=QString::fromStdString(row.value);
    if (pin.isEmpty()) return {};
    QJsonArray definition{id,QJsonObject::fromVariantMap(fields()),pin,plan.time.toString(Qt::ISODate),
                          QString::fromUtf8(plan.zone)};
    return serverSync::hash(QJsonDocument(definition).toJson(QJsonDocument::Compact));
  }
};
inline QList<Job> list() {
  QSettings db;
  db.beginGroup("maintenance");
  QList<Job> jobs;
  for (const auto &id:db.childKeys()) {
    auto v=db.value(id).toMap();
    Job j{id,v["site"].toString(),v["endpoint"].toString(),v["path"].toString(),
          v["profile"].toString(),v["action"].toInt(),v["days"].toInt()};
    if (j.valid()) jobs.append(j);
  }
  return jobs;
}
inline bool ownsTrash(QString site,QString endpoint) {
  for (auto j:list()) if (j.site==site && j.endpoint==endpoint && j.action==Trash) return true;
  return false;
}
inline bool arm(const Job &job,scheduled::Plan plan) {
  QLockFile lock(scheduled::lockName());
  lock.setStaleLockTime(0);
  if (!lock.tryLock() || (job.action==Trash && ownsTrash(job.site,job.endpoint)) || !job.valid() || plan.due<=0 || !plan.enabled ||
      plan.binding.size()!=64 || plan.binding!=job.binding(plan) || !scheduleAgent::configure(true)) return false;
  QSettings db;
  db.setValue(job.key(),job.fields());
  db.setValue(scheduleAgent::key(job.id),plan.binding);
  db.sync();
  return db.status()==QSettings::NoError && plan.save(job.id);
}
inline QString execute(const Job &job,qint64 slot,bool preview,QString &detail,const std::function<bool()> &stop) {
  const auto failed=FscText::tr("Check the path, access rights and server capabilities.");
  if (stop() || !job.valid() || !engine::editorSftp() || production::marked(job.site)) return failed;
  QString path;
  for (auto part:job.path.split('/',Qt::SkipEmptyParts)) {
    path+="/"+part;
    std::string error;
    auto entry=transfer::inspectPath(path,true,error);
    if (stop() || !error.empty() || entry.link || !entry.folder || !entry.exists) return failed;
  }
  if (job.action==Space) {
    engine::SpaceInfo info;
    if (!engine::remoteSpaceAvailable(job.path.toStdString(),info) || info.unusedForUser<0) return failed;
    detail=FscText::tr("Free bytes")+" "+QString::number(info.unusedForUser);
    return {};
  }
  if (!engine::sessionWriteAllowed()) return FscText::tr("Production: write access locked");
  if (job.action==Trash) {
    ServerTrash trash(job.site,job.endpoint);
    if (trash.path()!=job.path || trash.retentionDays()!=job.days) return FscText::tr("Retention policy changed.");
    auto now=QDateTime::fromSecsSinceEpoch(slot,Qt::UTC);
    auto due=trash.due(job.days,now);
    detail=FscText::tr("Candidates after %1 days: %2").arg(job.days).arg(due.size());
    if (preview) {
      for (auto &item:due) detail+="\n"+item.path;
      return {};
    }
    if (stop()) return failed;
    auto removed=trash.cleanDue(now,nullptr,stop);
    detail+=" · "+FscText::tr("Removed: %1").arg(removed);
    return removed==due.size()?QString():FscText::tr("Cleanup incomplete. Review permissions and retained entries.");
  }
  const auto target=job.archive(slot);
  if (!writeGuard::allow(true,target.toStdString())) return failed;
  auto run=engine::archiveCommand(engine::activeSessionId());
  if (!run) return failed;
  QJsonObject input{{"op",preview?"probe":"create"},{"root",QFileInfo(job.path).path()},
                    {"files",QJsonArray{QFileInfo(job.path).fileName()}},{"target",QFileInfo(target).fileName()}};
  detail=target;
  if (stop()) return failed;
  const auto reply=run(qCompress(QByteArray(serverArchive::helper),9).mid(4).toBase64().toStdString(),
      QJsonDocument(input).toJson(QJsonDocument::Compact).toBase64().toStdString(),stop);
  auto state=QJsonDocument::fromJson(QByteArray::fromBase64(QByteArray::fromStdString(reply))).object()["state"].toString();
  if (state==(preview?"ready":"ok")) return {};
  return state=="exists"?FscText::tr("Target already exists."):failed;
}

inline int tick(qint64 now,const scheduled::Resolve &resolve,const std::function<bool()> &cancel,
                const std::function<qint64()> &clock={}) {
  if (!scheduleAgent::installed()) return 0;
  int count=0;
  for (auto job:list()) {
    QLockFile lock(scheduled::lockName());
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) continue;
    QSettings db;
    db.sync();
    auto plan=scheduled::Plan::load(job.id);
    if (clock) now=clock();
    if (!plan.enabled || now<plan.due || !scheduleAgent::allowed(job.id,plan.binding) ||
        db.value(job.key()).toMap()!=job.fields()) continue;
    ++count;
    automation::Run activity("service","maintenance",job.description(),job.id);
    if (automation::active!=&activity) continue;
    activity.data["site"]=job.site;
    auto slot=plan.due;
    plan.due=plan.next(now);
    const auto stamp=QDateTime::fromSecsSinceEpoch(slot,QTimeZone(plan.zone));
    if (now-slot>=60 || !plan.due || stamp.time()!=plan.time) {
      plan.status=FscText::tr("Missed. No automatic catch-up.");
      plan.enabled=plan.due>0;
      plan.save(job.id);
      activity.finish("missed");
      continue;
    }
    plan.enabled=false;
    plan.status=FscText::tr("Running or interrupted. Check before resuming.");
    if (!plan.save(job.id)) continue;
    auto stop=[&]{return cancel() || activity.cancelled() || engine::credentialsLocked ||
        QSettings().value("security/locked").toBool() || production::marked(job.site);};
    directorySync::NamedPair pair;
    pair.refs={job.site+"@"+job.endpoint};
    serverSync::Remote remote;
    remote.root=job.path;
    QString detail;
    QString error=FscText::tr("Paused. Check the connection, identity, paths and rules.");
    if (stop()) error=FscText::tr("Locked or cancelled. Check the connection and resume manually.");
    else if (resolve(pair,0,remote) && remote.siteId==job.site && remote.identity==job.endpoint &&
             remote.session==engine::activeSessionId() && job.binding(plan)==plan.binding && !stop())
      error=execute(job,slot,false,detail,stop);
    const bool cancelled=activity.cancelled() || cancel();
    if (cancelled) error=FscText::tr("Cancelled. Check the last operation before resuming.");
    plan.enabled=error.isEmpty() && !stop();
    plan.status=stamp.toString(Qt::ISODate)+" · "+(plan.enabled?FscText::tr("Completed"):error)+" · "+automation::safe(detail);
    activity.data["detail"]=plan.status;
    plan.save(job.id);
    activity.finish(plan.enabled?"completed":cancelled?"cancelled":"paused");
  }
  return count;
}
}
