#pragma once
#include "portable.h"
#include "serversync.h"
#include "scheduleagent.h"
#include <QProgressDialog>
#include <QTimeEdit>
#include <QSpinBox>
#include <QLockFile>
#include <QStandardPaths>
#include <sys/stat.h>

namespace scheduled {
using directorySync::NamedPair;
using serverSync::Remote;
using Resolve=std::function<bool(const NamedPair &,int,Remote &)>;
struct Plan {
  int mode=0, minutes=60, days=127;
  QTime time{9,0};
  QByteArray zone=QTimeZone::systemTimeZoneId(), binding;
  qint64 due=0;
  bool enabled=false;
  QString status;
  qint64 next(qint64 now) const {
    if (!mode) return now+60LL*minutes;
    const QTimeZone tz(zone);
    if (!tz.isValid()) return 0;
    const auto here=QDateTime::fromSecsSinceEpoch(now,tz);
    for (int i=0;i<=14;++i) {
      const auto day=here.date().addDays(i);
      if (mode==2 && !(days & (1<<(day.dayOfWeek()-1)))) continue;
      const QDateTime slot(day,time,tz);
      if (slot.isValid() && slot.time()==time) {
        if (slot>here) return slot.toSecsSinceEpoch();
      } else {
        // Record a missing wall-clock slot at the first valid instant after the gap.
        const auto transition=tz.nextTransition(QDateTime(day.addDays(-1),QTime(23,59),tz));
        const auto after=transition.atUtc.toTimeZone(tz);
        if (after.isValid() && after.date()==day && after>here) return after.toSecsSinceEpoch();
      }
    }
    return 0;
  }
  static QString key(const QString &id) { return "syncSchedule/"+id+"/"; }
  static Plan load(const QString &id) {
    QSettings s;
    s.beginGroup(key(id));
    Plan p;
    p.mode=s.value("mode",0).toInt();
    p.minutes=s.value("minutes",60).toInt();
    p.days=s.value("days",127).toInt();
    p.time=s.value("time",p.time).toTime();
    p.zone=s.value("zone",p.zone).toByteArray();
    p.binding=s.value("binding").toByteArray();
    p.due=s.value("due").toLongLong();
    p.status=s.value("status").toString();
    p.enabled=s.value("enabled",false).toBool() && p.due>0 && p.minutes>0 &&
      p.mode>=0 && p.mode<=2 && QTimeZone(p.zone).isValid() && p.binding.size()==64;
    return p;
  }
  bool save(const QString &id) const {
    QSettings s;
    s.beginGroup(key(id));
    s.setValue("mode",mode);
    s.setValue("minutes",minutes);
    s.setValue("days",days);
    s.setValue("time",time);
    s.setValue("zone",zone);
    s.setValue("binding",binding);
    s.setValue("due",due);
    s.setValue("enabled",enabled);
    s.setValue("status",status);
    s.sync();
    return s.status()==QSettings::NoError;
  }
};

inline QByteArray bindPair(const NamedPair &p,const Resolve &resolve,Remote (&sides)[2]) {
  if (!p.valid()) return {};
  const int previous=engine::activeSession();
  const auto restore=qScopeGuard([&]{ if (previous>=0) engine::switchSession(previous); });
  QJsonArray fields{p.scope(),p.left,p.right};
  for (int i:{0,1}) {
    auto &r=sides[i];
    r.root=i?p.right:p.left;
    if (QDir::cleanPath(r.root)!=r.root) return {};
    r.local=p.refs[i]=="local";
    if (r.local) {
      r.identity="local";
      struct stat st{};
      if (::stat(QFile::encodeName(r.root).constData(),&st)!=0 || !S_ISDIR(st.st_mode) ||
          QFileInfo(r.root).canonicalFilePath()!=r.root) return {};
      fields.append(QString::number(qulonglong(st.st_dev))+"/"+QString::number(qulonglong(st.st_ino)));
    } else {
      if (!resolve(p,i,r)) return {};
      const auto slot=engine::sessionIndex(r.session);
      if (slot<0 || !engine::connectedSession(slot)) return {};
      engine::switchSession(slot);
      if (engine::activeSessionId()!=r.session || !engine::editorSftp()) return {};
      QString pin;
      for (const auto &row:engine::sessionInformation().session)
        if (row.label=="Server host key fingerprint (SHA-256)") pin=QString::fromStdString(row.value);
      if (pin.isEmpty()) return {};
      fields.append(pin);
      fields.append(r.siteId);
      fields.append(r.identity);
    }
  }
  return serverSync::hash(QJsonDocument(fields).toJson(QJsonDocument::Compact));
}

inline QString execute(const NamedPair &p,Remote (&sides)[2],const std::function<bool()> &cancelled) {
  const auto previous=engine::activeSession();
  engine::setScheduledSync(true);
  engine::setProgressSink([&](const auto &){ return cancelled() || automation::cancelled(); });
  const auto restore=qScopeGuard([&] {
    engine::setProgressSink(nullptr);
    engine::setScheduledSync(false);
    if (previous>=0) engine::switchSession(previous);
  });
  serverSync::Comparison plan(sides[0],sides[1]);
  syncLog::Run record(syncLog::Schedule,p.left,p.right,int(p.options.direction),p.name);
  int completed=0;
  bool compared=false;
  const auto finish=qScopeGuard([&] {
    if (!compared) record.add(".",0,cancelled()?syncLog::Cancelled:syncLog::Listing);
    else for (int i=completed;i<plan.changes.size();++i) {
      const auto &c=plan.changes[i];
      record.add(c.path,serverSync::loggedAction(c.action),cancelled()?syncLog::Cancelled:
        (c.conflict || c.action==serverSync::DeleteLeft || c.action==serverSync::DeleteRight)?
         syncLog::Conflict:syncLog::Skipped);
    }
    record.save();
  });
  plan.scheduled=true;
  plan.cancelled=[&]{return cancelled() || automation::cancelled();};
  const auto review=FscText::tr("Paused. Review the folders and connection before enabling again.");
  try {
    for (const auto &side:sides) {
      if (side.local) continue;
      engine::switchSession(engine::sessionIndex(side.session));
      if (engine::activeSessionId()!=side.session) return review;
      QString path;
      for (const auto &part:side.root.split('/',Qt::SkipEmptyParts)) {
        path+="/"+part;
        std::string error;
        const auto info=transfer::inspectPath(path,true,error);
        if (!error.empty() || !info.folder || info.link || cancelled()) return review;
      }
    }
    if (!plan.compare(int(p.options.direction),p.options.mirrorDeletes() || p.options.useHistory(),p)) return review;
    compared=true;
    for (const auto &c:plan.changes)
      if (c.conflict || c.action==serverSync::DeleteLeft || c.action==serverSync::DeleteRight) {
        if (automation::active) automation::active->data["event"]="conflict";
        return FscText::tr("Paused. Resolve conflicts or deletions in Synchronize.");
      }
    for (const auto &c:plan.changes) {
      const bool skip=c.action==serverSync::Ignore;
      const bool ok=skip || (!cancelled() && plan.apply(c));
      record.add(c.path,serverSync::loggedAction(c.action),skip?syncLog::Skipped:ok?syncLog::Done:
                 cancelled()?syncLog::Cancelled:syncLog::Failed);
      ++completed;
      if (!ok) return review;
    }
  } catch (...) { return review; }
  return {};
}

inline QString lockName() {
  const auto dir=portable::state(QStandardPaths::AppConfigLocation);
  QDir().mkpath(dir);
  return dir+"/schedule.lock";
}

class Scheduler {
  bool running=false;
public:
  bool background=false;
  Resolve resolve;
  std::function<qint64()> clock=[] {return QDateTime::currentSecsSinceEpoch();};
  std::function<QString(const NamedPair &,Remote (&)[2])> run;
  std::function<void(QString)> report;
  void tick() {
    if (engine::credentialsLocked || running) return;
    running=true;
    const auto reset=qScopeGuard([&]{ running=false; });
    const auto now=clock();
    for (const auto &p:directorySync::namedPairs()) {
      auto plan=Plan::load(p.id);
      if (!plan.enabled || now<plan.due) continue;
      QLockFile lock(lockName());
      lock.setStaleLockTime(0);
      if (!lock.tryLock()) return;
      QSettings settings;
      settings.sync();
      plan=Plan::load(p.id);
      if (!plan.enabled || now<plan.due || settings.status()!=QSettings::NoError) continue;
      if (background && !scheduleAgent::allowed(p.id,plan.binding)) continue;
      const auto slot=plan.due;
      const auto upcoming=plan.mode ? plan.next(now) :
        slot+((now-slot)/(60LL*plan.minutes)+1)*60LL*plan.minutes;
      const bool gap=plan.mode && QDateTime::fromSecsSinceEpoch(slot,QTimeZone(plan.zone)).time()!=plan.time;
      const auto stamp=QDateTime::fromSecsSinceEpoch(slot,QTimeZone(plan.zone)).toString(Qt::ISODate)+"  ";
      automation::Run activity(background?"service":"app","schedule",p.name,p.id);
      plan.due=upcoming;
      if (gap || now-slot>=60 || !upcoming) {
        plan.status=stamp+FscText::tr("Missed. No automatic catch-up.");
        plan.enabled=upcoming!=0;
        activity.finish("missed");
      } else {
        // Persist the claim before touching either tree. Interrupted runs stay paused.
        plan.enabled=false;
        plan.status=stamp+FscText::tr("Running or interrupted. Check before resuming.");
        if (!plan.save(p.id)) return;
        Remote sides[2]{};
        if (background && settings.value("security/locked").toBool())
          plan.status=stamp+FscText::tr("Locked. Unlock FreeSCP and resume the schedule.");
        else if (bindPair(p,resolve,sides)!=plan.binding)
          plan.status=stamp+FscText::tr("Paused. Check the connection, identity, paths and rules.");
        else {
          const auto error=run(p,sides);
          plan.enabled=error.isEmpty();
          plan.status=stamp+(plan.enabled?FscText::tr("Completed"):error);
          if (plan.enabled && clock()>=plan.due) {
            plan.due=plan.next(clock());
            plan.status+="  "+FscText::tr("Missed. No automatic catch-up.");
          }
        }
      }
      activity.finish(plan.enabled?"completed":activity.cancelled()?"cancelled":
                      settings.value("security/locked").toBool()?"locked":"paused");
      if (plan.save(p.id) && report) report(p.name+"  "+plan.status);
    }
  }
};

inline void configure(QWidget *parent,Scheduler &scheduler) {
  const auto profiles=directorySync::namedPairs();
  if (profiles.isEmpty()) {
    QMessageBox::information(parent,FscText::tr("Schedule"),FscText::tr("Save a synchronization profile first."));
    return;
  }
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Synchronization schedules"));
  QVBoxLayout layout(&dialog);
  QComboBox profile,mode;
  for (const auto &p:profiles) profile.addItem(p.name);
  layout.addWidget(&profile);
  QLabel details,last,next;
  for (auto *label:{&details,&last,&next}) {
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setMinimumWidth(420);
  }
  layout.addWidget(&details);
  mode.addItems({FscText::tr("Interval in minutes"),FscText::tr("Daily"),FscText::tr("Selected weekdays")});
  layout.addWidget(&mode);
  QSpinBox minutes;
  minutes.setRange(1,10080);
  QTimeEdit time;
  time.setDisplayFormat("HH:mm");
  layout.addWidget(&minutes);
  layout.addWidget(&time);
  auto *week=new QHBoxLayout;
  layout.addLayout(week);
  QList<QCheckBox*> boxes;
  for (int i=1;i<=7;++i) {
    auto *box=new QCheckBox(QLocale().dayName(i,QLocale::ShortFormat));
    boxes.append(box);
    week->addWidget(box);
  }
  layout.addWidget(&last);
  layout.addWidget(&next);
  QCheckBox background(FscText::tr("Also run when FreeSCP is closed"));
  background.setVisible(!portable::active());
  background.setObjectName("backgroundSchedule");
  QCheckBox enabled(FscText::tr("Enable while FreeSCP is open"));
  enabled.setObjectName("scheduleEnabled");
  layout.addWidget(&enabled);
  layout.addWidget(&background);
  QPushButton save(FscText::tr("Save"));
  layout.addWidget(&save);
  QPushButton removeAgent(FscText::tr("Remove background service"));
  layout.addWidget(&removeAgent);
  removeAgent.setVisible(scheduleAgent::installed());
  auto agentError=[&] { QMessageBox::warning(&dialog,dialog.windowTitle(),
    FscText::tr("Could not update the background service. Check your user session and service files.")); };
  QObject::connect(&removeAgent,&QPushButton::clicked,&dialog,[&] {
    if (QMessageBox::question(&dialog,dialog.windowTitle(),
        FscText::tr("Stop background schedules for all profiles? Schedules in the app are preserved."),
        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    QLockFile lock(lockName());
    if (!lock.tryLock() || !scheduleAgent::configure(false)) agentError();
    else dialog.accept();
  });
  Plan plan;
  bool loading=false;
  auto update=[&] {
    if (loading) return;
    plan.mode=mode.currentIndex();
    plan.minutes=minutes.value();
    plan.time=time.time();
    plan.days=0;
    for (int i=0;i<7;++i) {
      boxes[i]->setVisible(plan.mode==2);
      if (boxes[i]->isChecked()) plan.days|=1<<i;
    }
    minutes.setVisible(!plan.mode);
    time.setVisible(plan.mode);
    plan.due=plan.next(scheduler.clock());
    next.setText(FscText::tr("Next slot (%1)   %2").arg(QString::fromUtf8(plan.zone),
        plan.due?QDateTime::fromSecsSinceEpoch(plan.due,QTimeZone(plan.zone)).toString(Qt::ISODate):"-"));
    save.setEnabled(!enabled.isChecked() || plan.due>0);
  };
  auto load=[&] {
    loading=true;
    const auto &p=profiles[profile.currentIndex()];
    plan=Plan::load(p.id);
    const auto due=plan.due;
    mode.setCurrentIndex(plan.mode);
    minutes.setValue(plan.minutes);
    time.setTime(plan.time);
    for (int i=0;i<7;++i) boxes[i]->setChecked(plan.days&(1<<i));
    enabled.setChecked(plan.enabled);
    background.setChecked(plan.enabled && scheduleAgent::allowed(p.id,plan.binding));
    background.setEnabled(plan.enabled);
    const auto arrow=p.options.direction==directorySync::Direction::Upload?" → ":
        p.options.direction==directorySync::Direction::Download?" ← ":" ↔ ";
    details.setText(p.kind()+"\n"+p.left+arrow+p.right+"\n"+
      FscText::tr("Exclusions   %1").arg(p.options.exclusions.join("; "))+"\n"+
      (p.options.mirrorDeletes() || p.options.useHistory()?FscText::tr("Deletions require review."):
        FscText::tr("No deletions."))+"\n"+
      FscText::tr("Uses local folders or open SFTP sessions. Files may be staged locally."));
    last.setText(plan.status);
    loading=false;
    update();
    if (plan.enabled) {
      plan.due=due;
      next.setText(FscText::tr("Next slot (%1)   %2").arg(QString::fromUtf8(plan.zone),
        QDateTime::fromSecsSinceEpoch(due,QTimeZone(plan.zone)).toString(Qt::ISODate)));
    }
  };
  QObject::connect(&profile,&QComboBox::currentIndexChanged,&dialog,load);
  QObject::connect(&mode,&QComboBox::currentIndexChanged,&dialog,update);
  QObject::connect(&minutes,&QSpinBox::valueChanged,&dialog,update);
  QObject::connect(&time,&QTimeEdit::timeChanged,&dialog,update);
  QObject::connect(&enabled,&QCheckBox::toggled,&background,&QCheckBox::setEnabled);
  QObject::connect(&enabled,&QCheckBox::toggled,&dialog,update);
  for (auto *box:boxes) QObject::connect(box,&QCheckBox::toggled,&dialog,update);
  QObject::connect(&save,&QPushButton::clicked,&dialog,[&] {
    const auto &p=profiles[profile.currentIndex()];
    QLockFile lock(lockName());
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) {
      QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("A transfer is running."));
      return;
    }
    plan.enabled=enabled.isChecked();
    if (plan.enabled) {
      Remote sides[2]{};
      plan.binding=bindPair(p,scheduler.resolve,sides);
      if (plan.binding.isEmpty()) {
        QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Check both folders and open the original SFTP sessions."));
        return;
      }
      if (plan.due<=scheduler.clock()) update();
      QStringList approved;
      if (background.isChecked()) {
        for (const auto &entry:profiles) {
          const auto saved=Plan::load(entry.id);
          if (entry.id==p.id || (saved.enabled && scheduleAgent::allowed(entry.id,saved.binding)))
            approved<<entry.name;
        }
      }
      const auto notice=approved.isEmpty()?QString():"\n"+FscText::tr("Background service for this user: %1").arg(approved.join(", "));
      if (!plan.due || QMessageBox::question(&dialog,dialog.windowTitle(),
          FscText::tr("Allow automatic file transfers for this profile?")+"\n"+p.name+"\n"+
          details.text()+"\n"+next.text()+notice,QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    }
    const bool grant=plan.enabled && background.isChecked();
    if (grant && !scheduleAgent::configure(true)) {agentError(); return;}
    QSettings settings;
    if (grant) settings.setValue(scheduleAgent::key(p.id),plan.binding);
    else settings.remove(scheduleAgent::key(p.id));
    if (plan.save(p.id)) dialog.accept();
    else QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Could not save schedule."));
  });
  load();
  dialog.exec();
}
}
