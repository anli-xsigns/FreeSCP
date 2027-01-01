#include "deletionreview.h"
#include <QApplication>
#include "commandline.h"
#include "logindialog.h"
#include "syncschedule.h"
#include "syncsession.h"
#include "syncsettings.h"
#include "syncadapters.h"
#include "syncbackend.h"
#include <csignal>
#include "scheduledjob.h"
#include "bandwidth.h"
#include "production.h"
#include "maintenance.h"
#include <QTemporaryDir>
#include <QScopeGuard>
#include <unistd.h>
namespace commandLine {
namespace {
using namespace directorySync;
volatile std::sig_atomic_t stop=0;
void cancel(int) { stop=1; }

bool resolveSide(const NamedPair &pair,int side,serverSync::Remote &remote)
{
  const auto ref=pair.refs.at(side);
  const auto id=ref.section('@',0,0).section('/',-1);
  const auto site=lookup("id:"+id);
  engine::ConnectOptions o;
  if (site.code==Locked && automation::active) automation::active->data["event"]="locked";
  if (site.code!=Ok || !loadUnattendedSite(site.name,o) || o.protocol!=engine::Protocol::Sftp ||
      (o.proxyMethod==5 && !o.proxyProgramApproved)) return false;
  const auto profile=directorySync::Profile::remote(o,protocolName(o.protocol));
  remote.siteId=QString::fromStdString(o.siteId);
  remote.identity=QString::fromLatin1(serverSync::hash(QJsonDocument(QJsonArray{
    QString::fromStdString(o.host),QString::fromStdString(o.user),o.port,int(o.protocol),o.tls,o.ftpExplicitTls
  }).toJson(QJsonDocument::Compact)));
  const auto expected=pair.refs.first()=="local" ? profile.key+"@"+profile.endpoint
                                                 : remote.siteId+"@"+remote.identity;
  if (ref!=expected) return false;
  o.remoteDir.clear();
  o.localDir.clear();
  o.forwardAgent=false;
  if (!engine::connect(o).ok) return false;
  remote.session=engine::activeSessionId();
  QString path;
  for (auto part:remote.root.split('/',Qt::SkipEmptyParts)) {
    path+="/"+part;
    std::string error;
    auto meta=transfer::inspectPath(path,true,error);
    if (!error.empty() || !meta.exists || meta.link || !meta.folder) return false;
  }
  return true;
}

Result comparePair(const NamedPair &p,QString approval,bool allowDelete)
{
  const bool execute=!approval.isEmpty();
  const auto &options=p.options;
  const int direction=int(options.direction);
  QJsonObject info{{"profile",p.name},{"id",p.id},{"left",p.left},{"right",p.right},
                   {"direction",QStringList{"upload","download","both"}.at(direction)},
                   {"exclusions",QJsonArray::fromStringList(options.exclusions)}};
  std::unique_ptr<automation::Run> activity;
  if (execute) activity=std::make_unique<automation::Run>("cli","sync",p.name,p.id);
  syncLog::Run log(syncLog::Manual,p.left,p.right,direction,p.name);
  auto finish=[&](Exit code,QString state) {
    if (execute) {
      if (code!=Ok) log.add(".",0,code==Cancelled?syncLog::Cancelled:
        (code==Conflict || code==Stale)?syncLog::Conflict:syncLog::Failed);
      log.data.insert("cli",state);
      info["run"]=log.save();
      activity->finish(state);
    }
    return Result{code,state,info};
  };
  serverSync::Remote sides[2]{};
  bool applying=false;
  QByteArray before;
  try {
    const auto binding=scheduled::bindPair(p,resolveSide,sides);
    if (binding.isEmpty()) return finish(Invalid,"unavailable");
    const bool mirror=options.mirrorDeletes() || options.useHistory();
    serverSync::Comparison audit(sides[0],sides[1]);
    audit.readOnly=true;
    audit.cancelled=[] {return stop!=0 || automation::cancelled();};
    if (!audit.compare(direction,mirror,p))
      return (stop || automation::cancelled())?finish(Cancelled,"cancelled"):finish(Failed,"unreadable");
    before=audit.snapshot();
    QJsonArray changes;
    bool conflict=false,deleting=false;
    auto append=[&](QString path,int action,bool blocked) {
      conflict|=blocked;
      deleting|=action==3 || action==4;
      changes.append(QJsonObject{{"path",path},{"action",QStringList{"ignore","copy-right","copy-left",
        "delete-right","delete-left"}.value(action)},{"conflict",blocked}});
    };
    std::unique_ptr<RemoteBackend> backend;
    std::unique_ptr<BaselineStore> store;
    std::unique_ptr<Session> session;
    PreviewSnapshot preview;
    if (sides[0].local) {
      auto profile=sides[1].local?directorySync::Profile::local(p.left,p.right):
        directorySync::Profile{p.refs[1].section('@',0,0),p.refs[1].section('@',1)};
      profile.endpoint+="/"+p.scope();
      const auto key=profile.historyKey(p.left,p.right);
      if (!sides[1].local) backend=engineBackend(key);
      store=settingsStore(key);
      session=std::make_unique<Session>(p.left,p.right,backend.get(),store.get(),
        [](const QString &,Session::Task task){if (stop || automation::cancelled()) throw std::runtime_error("cancelled"); task();});
      session->cancelled=[] {return stop!=0 || automation::cancelled();};
      try { preview=session->compare(options); }
      catch (const std::exception &e) {
        const auto msg=QString::fromUtf8(e.what());
        if (msg.contains("conflict",Qt::CaseInsensitive) || msg.contains("Same timestamp"))
          return finish(Conflict,"conflict");
        throw;
      }
      for (const auto &item:preview->items)
        append(QString::fromStdString(item.name),int(item.action),item.action==Action::Unknown);
      deleting|=preview->historyDeletions>0;
      info["historyDeletes"]=int(preview->historyDeletions);
    } else {
      for (const auto &c:audit.changes) append(c.path,serverSync::loggedAction(c.action),c.conflict);
    }
    info["changes"]=changes;
    info["deletes"]=deleting;
    const auto seal=serverSync::hash(binding+before+QJsonDocument(info).toJson(QJsonDocument::Compact));
    info["plan"]=QString::fromLatin1(seal);
    if (stop || automation::cancelled()) return finish(Cancelled,"cancelled");
    if (conflict) return finish(Conflict,"conflict");
    if (!execute) return finish(Ok,"preview");
    if (approval.toLatin1()!=seal) return finish(Stale,"stale");
    if (deleting && (!allowDelete || !mirror)) return finish(Conflict,"deletion-blocked");
    QList<int> all;
    for (int i=0;i<audit.changes.size();++i) all.append(i);
    const auto targets=session ? deletionReview::changes(preview->items,p.left,p.right,!sides[1].local)
                               : audit.deletions(all);
    if (!targets.isEmpty()) {
      const auto scope=deletionReview::scan(targets);
      if (scope.blocked) return finish(Failed,"write-blocked");
      if (scope.needsReview()) return finish(Conflict,"deletion-review-required");
    }
    applying=true;
    bool changed=false;
    if (session) {
      if (preview->canApply()) session->apply(preview);
      changed=!preview->items.empty() || deleting;
      log.batch(preview->items,true);
    } else {
      audit.readOnly=false;
      audit.saveUnchanged();
      for (const auto &c:audit.changes) {
        if (c.action==serverSync::Ignore) continue;
        if (stop || !audit.apply(c)) throw std::runtime_error("interrupted");
        log.add(c.path,serverSync::loggedAction(c.action),syncLog::Done);
        changed=true;
      }
    }
    if (stop || automation::cancelled()) return finish(Cancelled,"cancelled");
    return finish(Ok,changed?"changed":"unchanged");
  } catch (...) {
    if (stop || automation::cancelled()) return finish(Cancelled,"cancelled");
    if (applying) {
      serverSync::Comparison after(sides[0],sides[1]);
      after.readOnly=true;
      if (!after.compare(direction,false,p) || after.snapshot()!=before)
        return finish(Partial,"partial");
    }
    return finish(Failed,"failed");
  }
}
}

namespace {
bool copyDue(transfer::Job job)
{
  auto cancelled=[] {return stop || QSettings().value("security/locked").toBool();};
  engine::setScheduledSync(true);
  auto reset=qScopeGuard([]{engine::setScheduledSync(false);engine::setQueueWorker(true);});
  if (job.upload || job.download) {
    if (job.site.isEmpty() || production::marked(job.site)) return false;
    const auto site=lookup("id:"+job.site);
    engine::ConnectOptions o;
    if (site.code!=Ok || !loadUnattendedSite(site.name,o) || o.protocol!=engine::Protocol::Sftp ||
        QString::fromStdString(o.siteId)!=job.site || (o.proxyMethod==5 && !o.proxyProgramApproved)) return false;
    const auto identity=serverSync::hash(QJsonDocument(QJsonArray{
      QString::fromStdString(o.host),QString::fromStdString(o.user),o.port,int(o.protocol),o.tls,o.ftpExplicitTls
    }).toJson(QJsonDocument::Compact));
    if (QString::fromLatin1(identity)!=job.endpoint) return false;
    o.remoteDir.clear();
    o.localDir.clear();
    o.forwardAgent=false;
    if (cancelled() || !engine::connect(o).ok) return false;
    job.session=engine::activeSessionId();
    job.sftp=true;
  }
  if (!transfer::timed::canRunClosed(job) || cancelled() ||
      !protectedPaths::unambiguous(job.download,job.source) ||
      !protectedPaths::unambiguous(job.upload,job.destination)) return false;
  std::string error;
  const auto target=job.destination;
  const auto to=target.toStdString();
  auto ready=[&] {
    if (cancelled() || !writeGuard::allow(job.upload,to)) return false;
    engine::DirEntry info;
    const auto src=transfer::inspectPath(job.source,job.download,error,nullptr,&info);
    if (!error.empty() || !src.exists || src.folder || src.link || src.size!=job.size || !job.modified ||
        job.modified!=(job.download?info.mtimeSecs:QFileInfo(job.source).lastModified().toMSecsSinceEpoch())) return false;
    const auto dest=transfer::inspectPath(target,job.upload,error);
    return error.empty() && !dest.exists && !dest.partial && !dest.link;
  };
  if (!ready()) return false;
  transfer::Bandwidth caps;
  QSettings db;
  caps.load(db);
  caps.distribute({{1,job}},{1},{});
  engine::setQueueWorker(true,job.rate.get());
  job.settings.resume=2;
  const auto parent=QFileInfo(target).path();
  const auto name="fsc-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (!job.upload) {
    QTemporaryDir temp(parent+"/.freescp-XXXXXX");
    if (!temp.isValid()) return false;
    job.destination=temp.filePath(name);
    if (job.download) job.settings.targetName=name.toStdString();
    if (job.execute(0,cancelled)!="done" || !ready()) return false;
    const QFileInfo file(job.destination);
    return file.isFile() && !file.isSymLink() && file.size()==job.size &&
           ::link(job.destination.toStdString().c_str(),to.c_str())==0;
  }
  job.destination=QDir(parent).filePath(name);
  job.settings.targetName=name.toStdString();
  if (transfer::inspectPath(job.destination,true,error).exists || !error.empty()) return false;
  if (job.execute(0,cancelled)!="done") return false;
  const auto file=transfer::inspectPath(job.destination,true,error);
  const auto staged=job.destination.toStdString();
  if (error.empty() && file.exists && !file.folder && !file.link && file.size==job.size &&
      ready() && engine::moveWithoutReplacement(staged,to,error)) return true;
  engine::remoteDelete(staged,&error,true);
  return false;
}

void runScheduledCopy(qint64 now)
{
  if (stop || !scheduleAgent::installed() || QSettings().value("security/locked").toBool()) return;
  QString dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
#ifdef FREESCP_SYNC_TEST
  dir=qEnvironmentVariable("SYNC_ROOT")+"/state";
#endif
  transfer::QueueStore store;
  QList<transfer::Job> jobs;
  if (!store.load(dir,jobs).isEmpty()) return;
  auto save=[&] {
    QJsonArray rows;
    for (const auto &job:jobs) rows.append(transfer::encode(job));
    return store.save(rows,true);
  };
  for (int i=0;i<jobs.size();++i) {
    auto &job=jobs[i];
    if (!job.backgroundStart || job.scheduledHold || job.pause->individual || job.startAt>now ||
        !transfer::timed::allowed(job) || !scheduleAgent::allowed(job.scheduleId,transfer::timed::binding(job))) continue;
    // Claim once under the GUI queue lock. Any interruption now requires human review.
    if (!transfer::timed::forget(job)) return;
    job.interrupted=true;
    job.pause->individual=true;
    if (!save()) return;
    if (copyDue(job)) {
      jobs.removeAt(i);
      save();
    }
    return;
  }
}
}

Result tickSchedules()
{
  scheduled::Scheduler scheduler;
  scheduler.background=true;
#ifdef FREESCP_SYNC_TEST
  const auto now=qEnvironmentVariable("TEST_SLOT").toLongLong();
  scheduler.clock=[now]{return now;};
  const auto fixture=qEnvironmentVariable("TEST_AGENT");
  if (!fixture.isEmpty()) {
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    if (root!=QDir::homePath()) return {Failed,"fixture",{}};
    if (fixture=="protect" || fixture=="unlock")
      return protectedPaths::save(false,root+"/right",true,fixture=="unlock") ?
        Result{Ok,"rule",{}}:Result{Failed,"rule",{}};
    if (fixture=="runs") {
      QJsonArray events;
      for (const auto &event:automation::runs()) events.append(event);
      return {Ok,"runs",{{"events",events}}};
    }
    if (fixture=="remove")
      return scheduleAgent::configure(false)?Result{Ok,"removed",{}}:Result{Failed,"failed",{}};
    if (fixture=="app") scheduler.background=false;
    else {
      directorySync::NamedPair pair{root+"/left",root+"/right",{"local","local"}};
      pair.id="532db558-7bb1-4a1e-91d8-ccb6acdf2d93";
      if (!directorySync::savePair(pair,"Fixture")) return {Failed,"fixture",{}};
      scheduled::Plan plan;
      plan.minutes=1;
      plan.enabled=fixture!="pause";
      plan.due=now+1;
      serverSync::Remote sides[2]{};
      plan.binding=scheduled::bindPair(pair,{},sides);
      if (plan.binding.isEmpty() || !plan.save(pair.id)) return {Failed,"fixture",{}};
      if (fixture=="enable") {
        if (!scheduleAgent::configure(true)) return {Failed,"install",{}};
        QSettings().setValue(scheduleAgent::key(pair.id),plan.binding);
      }
      QSettings().setValue("security/locked",fixture=="locked");
      return {Ok,"configured",{}};
    }
  }
#endif
  scheduler.resolve=resolveSide;
  scheduler.run=[](const auto &pair,auto &sides) {
    return scheduled::execute(pair,sides,[]{return stop!=0 || QSettings().value("security/locked").toBool();});
  };
  int count=0;
  scheduler.report=[&](const QString &){++count;};
  std::signal(SIGTERM,cancel);
  engine::setQueueWorker(true);
  engine::setEndurance({0,0,1000});
  engine::setQueryCallback([](const engine::ServerQuery &q){return q.cancelIndex;});
  engine::setPromptCallback([](const auto &,auto &){return false;});
  scheduler.tick();
  runScheduledCopy(scheduler.clock());
  count+=maintenance::tick(scheduler.clock(),resolveSide,[]{return stop!=0;},scheduler.clock);
  if (!engine::shutdown(3000)) return {Failed,"failed",{}};
  return {Ok,"checked",{{"slots",count}}};
}

Result syncProfile(const QStringList &args)
{
  if (args.size()!=2 && args.size()!=4 && args.size()!=5) return {Usage,"usage",{}};
  if (args[1].isEmpty() || args[1].startsWith('-') ||
      (args.size()>2 && (args[2]!="--execute" || args[3].size()!=64)) ||
      (args.size()==5 && args[4]!="--allow-delete")) return {Usage,"usage",{}};
  QList<directorySync::NamedPair> found;
  for (const auto &p:directorySync::namedPairs())
    if (args[1].startsWith("id:") ? QUuid(args[1].mid(3))==QUuid(p.id)
                                 : p.name.compare(args[1],Qt::CaseInsensitive)==0) found.append(p);
  if (found.isEmpty()) return {Missing,"missing",{}};
  if (found.size()!=1) return {Ambiguous,"ambiguous",{}};
  const auto &p=found.first();
  bool valid=false;
  const int direction=QSettings().value("syncProfiles/"+p.id+"/direction",0).toInt(&valid);
  if (!valid || direction<0 || direction>2 || !p.valid() || (p.refs[0]!="local" && p.refs[1]=="local")) return {Invalid,"invalid",{}};
  std::signal(SIGINT,cancel);
  std::signal(SIGTERM,cancel);
  engine::setQueueWorker(true);
  engine::setEndurance({0,0,1000});
  engine::setPromptCallback([](const auto &,auto &){return false;});
  engine::setQueryCallback([](const engine::ServerQuery &q){return q.cancelIndex;});
  engine::setProgressSink([](const auto &){return stop!=0 || automation::cancelled();});
  Result result{Failed,"failed",{}};
  try { result=comparePair(p,args.value(3),args.size()==5); }
  catch (...) { result={Failed,"failed",{}}; }
  if (!engine::shutdown(3000)) return {Failed,"failed",result.info};
  return result;
}
}
