#pragma once
#include "queuestore.h"
#include "scheduleagent.h"
#include <QCheckBox>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>

namespace transfer::timed {
inline qint64 instant(QDate date,QTime time,const QTimeZone &zone) {
  if (!date.isValid() || !time.isValid() || !zone.isValid()) return 0;
  QDateTime wall(date,time,QTimeZone::utc());
  QSet<qint64> matches;
  for (int i:{-1,0,1}) {
    const auto candidate=wall.addSecs(-zone.offsetFromUtc(wall.addDays(i))).toTimeZone(zone);
    if (date==candidate.date() && time==candidate.time()) matches.insert(candidate.toSecsSinceEpoch());
  }
  return matches.size()==1?*matches.begin():0;
}
inline QString label(const Job &job) {
  return FscText::tr("Start at or after %1").arg(QDateTime::fromSecsSinceEpoch(job.startAt).toString("yyyy-MM-dd HH:mm t"));
}
inline QByteArray binding(Job job) {
  job.priority=1;
  job.pause=std::make_shared<Pause>();
  job.scheduledHold=false;
  // The explicitly bound paths, profile, time, flags and snapshot cannot be
  // replaced by editing the queue. Pause and ordering remain user controls.
  return QCryptographicHash::hash(QJsonDocument(encode(job)).toJson(QJsonDocument::Compact),
                                  QCryptographicHash::Sha256).toHex();
}
inline QString key(const Job &job) {return "queueStarts/"+job.scheduleId;}
inline bool allowed(const Job &job) {
  return job.startAt>0 && !job.scheduleId.isEmpty() && !job.interrupted &&
         QSettings().value(key(job)).toByteArray()==binding(job);
}
inline bool forget(Job &job) {
  QSettings db;
  if (!job.scheduleId.isEmpty()) {
    db.remove(key(job));
    db.remove(scheduleAgent::key(job.scheduleId));
    db.sync();
    if (db.status()!=QSettings::NoError) return false;
  }
  job.startAt=0;
  job.scheduleId.clear();
  job.backgroundStart=job.scheduledHold=false;
  return true;
}
inline bool canRunClosed(const Job &job) {
  return !portable::active() && !job.move && !job.folder && !job.settings.verifyContent &&
    !job.settings.newerOnly && !job.settings.excludeHidden && job.settings.fileMask.empty() &&
    !job.settings.mode && !job.settings.fileNameCase && job.settings.targetName.empty() &&
    ((!job.upload && !job.download) || (!job.site.isEmpty() && job.sftp));
}
inline bool arm(Job &job,qint64 when,bool service) {
  if (when<=0 || (service && !canRunClosed(job)) || !forget(job)) return false;
  job.startAt=when;
  job.scheduleId=QUuid::createUuid().toString(QUuid::WithoutBraces);
  job.backgroundStart=service;
  job.confirm=true;
  QSettings db;
  const auto value=binding(job);
  db.setValue(key(job),value);
  if (service) db.setValue(scheduleAgent::key(job.scheduleId),value);
  db.sync();
  return db.status()==QSettings::NoError;
}
enum Choice { Cancel, Set, Clear, Now };
inline Choice edit(QWidget *parent,const Job &job,qint64 now,qint64 &when,bool &service) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Start at or after…"));
  QFormLayout form(&dialog);
  const auto zone=QTimeZone::systemTimeZone();
  const auto initial=QDateTime::fromSecsSinceEpoch(job.startAt>now?job.startAt:now+300,zone);
  QDateEdit date(initial.date());
  date.setCalendarPopup(true);
  date.setObjectName("startDate");
  QTimeEdit time(QTime(initial.time().hour(),initial.time().minute()));
  time.setDisplayFormat("HH:mm");
  time.setObjectName("startTime");
  form.addRow(FscText::tr("Date"),&date);
  form.addRow(FscText::tr("Time"),&time);
  form.addRow(FscText::tr("Time zone"),new QLabel(QString::fromUtf8(zone.id())));
  QCheckBox closed(FscText::tr("Enable the user service and run this copy when FreeSCP is closed"));
  closed.setChecked(job.backgroundStart);
  closed.setEnabled(canRunClosed(job));
  closed.setObjectName("closedStart");
  form.addRow(&closed);
  QLabel note(FscText::tr("Resume the queue to activate the start time. Conflicts require review. The service supports binary file copies locally and with saved SFTP profiles."));
  note.setWordWrap(true);
  form.addRow(&note);
  QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  form.addRow(&buttons);
  auto *remove=buttons.addButton(FscText::tr("Remove time"),QDialogButtonBox::ActionRole);
  auto *start=buttons.addButton(FscText::tr("Start now"),QDialogButtonBox::ActionRole);
  remove->setEnabled(job.startAt>0);
  remove->setObjectName("removeTime");
  start->setObjectName("startNow");
  Choice choice=Cancel;
  QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{choice=Clear; dialog.accept();});
  QObject::connect(start,&QPushButton::clicked,&dialog,[&]{choice=Now; dialog.accept();});
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,[&] {
    when=instant(date.date(),time.time(),zone);
    if (when<=now) {
      QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Choose an unambiguous future time that exists in this time zone."));
      return;
    }
    service=closed.isChecked() && closed.isEnabled();
    choice=Set;
    dialog.accept();
  });
  dialog.exec();
  return choice;
}
}
