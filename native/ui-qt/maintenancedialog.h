#pragma once
#include "maintenance.h"
#include <QTimeEdit>

namespace maintenance {
inline void configure(QWidget *parent,Job seed,const std::function<bool()> &current) {
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Server maintenance"));
  QVBoxLayout layout(&dlg);
  QTreeWidget table;
  table.setHeaderLabels({FscText::tr("Connection"),FscText::tr("Action"),FscText::tr("Path"),
    FscText::tr("Daily"),FscText::tr("Next run"),FscText::tr("Status"),FscText::tr("Details")});
  layout.addWidget(&table);
  auto refresh=[&] {
    table.clear();
    for (auto j:list()) {
      auto p=scheduled::Plan::load(j.id);
      bool active=p.enabled && scheduleAgent::installed() && scheduleAgent::allowed(j.id,p.binding);
      auto *row=new QTreeWidgetItem(&table,{j.profile,title(j.action),j.path,p.time.toString("HH:mm")+" "+QString::fromUtf8(p.zone),
        active?QDateTime::fromSecsSinceEpoch(p.due,QTimeZone(p.zone)).toString(Qt::ISODate):QString(),
        active?FscText::tr("Enabled"):FscText::tr("Paused"),p.status});
      row->setData(0,Qt::UserRole,j.id);
    }
    for (int i=0;i<table.columnCount();++i) table.resizeColumnToContents(i);
  };
  refresh();
  QPushButton remove(FscText::tr("Remove schedule"));
  layout.addWidget(&remove);
  QObject::connect(&remove,&QPushButton::clicked,[&]{
    if (!table.currentItem()) return;
    auto id=table.currentItem()->data(0,Qt::UserRole).toString();
    if (QMessageBox::question(&dlg,dlg.windowTitle(),
        FscText::tr("Remove this schedule? Existing trash retention rules will apply independently again."),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QLockFile lock(scheduled::lockName());
    lock.setStaleLockTime(0);
    if (!lock.tryLock()) { QMessageBox::warning(&dlg,dlg.windowTitle(),FscText::tr("Busy")); return; }
    QSettings db;
    db.remove(scheduleAgent::key(id));
    db.remove(scheduled::Plan::key(id));
    db.remove("maintenance/"+id);
    db.sync();
    refresh();
  });
  QLabel info;
  info.setWordWrap(true);
  info.setTextFormat(Qt::PlainText);
  info.setText(FscText::tr("Use task management to pause, resume or cancel. New schedules require a saved SFTP connection and unattended access. Missed runs are skipped.")+"\n"+seed.profile+" · "+seed.path);
  layout.addWidget(&info);
  QHBoxLayout form;
  layout.addLayout(&form);
  QComboBox action,zone;
  for (auto a:{Space,Archive,Trash}) action.addItem(title(a));
  QTimeEdit time(QTime(9,0));
  time.setDisplayFormat("HH:mm");
  for (auto z:QTimeZone::availableTimeZoneIds()) zone.addItem(QString::fromUtf8(z));
  zone.setCurrentText(QString::fromUtf8(QTimeZone::systemTimeZoneId()));
  form.addWidget(&action);
  form.addWidget(&time);
  form.addWidget(&zone);
  QPushButton preview(FscText::tr("Dry run")),enable(FscText::tr("Enable daily schedule…"));
  form.addWidget(&preview);
  form.addWidget(&enable);
  auto prepare=[&](bool save){
    auto warn=[&](const QString &text){QMessageBox::warning(&dlg,dlg.windowTitle(),text);};
    auto j=seed;
    j.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    j.action=action.currentIndex();
    if (!current()) return warn(info.text());
    if (j.action==Trash) {
      ServerTrash trash(j.site,j.endpoint);
      j.days=trash.retentionDays();
      j.path=trash.path();
      if (!j.days || ownsTrash(j.site,j.endpoint)) return warn(FscText::tr("Enable retention first. Only one trash schedule per connection is allowed."));
    }
    scheduled::Plan p;
    p.mode=1;
    p.enabled=true;
    p.zone=zone.currentText().toUtf8();
    p.time=time.time();
    p.due=p.next(QDateTime::currentSecsSinceEpoch());
    p.binding=j.binding(p);
    if (p.binding.isEmpty() || !p.due) return warn(FscText::tr("Check the saved SFTP profile, host key, path and production lock."));
    QString detail;
    auto error=execute(j,p.due,true,detail,[&]{return !current();});
    if (!error.isEmpty()) return warn(error);
    QMessageBox box(QMessageBox::Information,dlg.windowTitle(),j.description()+"\n"+detail+"\n"+
        FscText::tr("Daily")+" · "+zone.currentText()+" · "+QDateTime::fromSecsSinceEpoch(p.due,QTimeZone(p.zone)).toString(Qt::ISODate)+
        (save?"\n"+FscText::tr("Enable the local background service and run this task daily, even when FreeSCP is closed?"):QString()),
        save?QMessageBox::Yes|QMessageBox::Cancel:QMessageBox::Ok,&dlg);
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(save?QMessageBox::Cancel:QMessageBox::Ok);
    if (box.exec()!=QMessageBox::Yes || !save) return;
    if (!current() || !arm(j,p)) warn(FscText::tr("Could not enable the schedule."));
    refresh();
  };
  QObject::connect(&preview,&QPushButton::clicked,[&]{prepare(false);});
  QObject::connect(&enable,&QPushButton::clicked,[&]{prepare(true);});
  dlg.resize(960,420);
  dlg.exec();
}
}
