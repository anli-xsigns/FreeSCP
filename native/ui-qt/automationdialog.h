#pragma once
#include "handbook.h"
#include "syncschedule.h"
#include "maintenance.h"
#include <QTimer>
#include <QProcess>
#include <QPlainTextEdit>

namespace automation {
inline QString label(const QString &s) {
  static const QMap<QString,QString> names{
    {"app",FscText::tr("Application")},{"cli",FscText::tr("Command line")},
    {"service",FscText::tr("Background service")},{"schedule",FscText::tr("Schedule")},{"maintenance",FscText::tr("Server maintenance")},
    {"sync",FscText::tr("Synchronize")},{"upload",FscText::tr("Upload")},
    {"download",FscText::tr("Download")},{"workflow",FscText::tr("Project workflows")},
    {"completed",FscText::tr("Completed")},{"changed",FscText::tr("Changed")},
    {"unchanged",FscText::tr("Unchanged")},{"cancelled",FscText::tr("Cancelled")},
    {"running",FscText::tr("Running")},{"paused",FscText::tr("Paused")},
    {"failed",FscText::tr("Failed")},{"conflict",FscText::tr("Conflict")},
    {"partial",FscText::tr("Partial")},{"interrupted",FscText::tr("Interrupted")},
    {"locked",FscText::tr("Locked")},{"missed",FscText::tr("Missed")},{"enabled",FscText::tr("Enabled")},
    {"stale",FscText::tr("Compare again")},{"deletion-blocked",FscText::tr("Deletions require review.")}};
  return names.value(s,FscText::tr("Failed"));
}

inline bool toggle(const QString &id,bool enable) {
  QLockFile lock(scheduled::lockName());
  lock.setStaleLockTime(0);
  if (!lock.tryLock()) return false;
  QSettings settings;
  settings.sync();
  auto plan=scheduled::Plan::load(id);
  if (plan.binding.size()!=64 || plan.enabled==enable) return false;
  plan.enabled=enable;
  if (enable) {
    plan.due=plan.next(QDateTime::currentSecsSinceEpoch());
    if (!plan.due) return false;
  }
  plan.status=label(enable?"enabled":"paused");
  return plan.save(id);
}

inline void restart(QWidget *parent,QJsonObject row) {
  const auto kind=row["kind"].toString();
  const auto ref=row["ref"].toString();
  const bool sync=kind=="schedule" || kind=="sync";
  QStringList args;
  if (sync && !QUuid(ref).isNull()) args={"--sync","id:"+ref};
  else if ((kind=="upload" || kind=="download") && ref!="[…]" &&
           QDir::isAbsolutePath(row["from"].toString()) && QDir::isAbsolutePath(row["to"].toString())) {
    args={"--"+kind,"name:"+ref,row["from"].toString(),row["to"].toString()};
    if (row["overwrite"].toBool()) args.append("--overwrite");
  } else return;
  // Never reuse a previous comparison. The child validates the saved reference again.
  auto *check=new QProcess(parent);
  QObject::connect(check,&QProcess::finished,parent,[=](int code,QProcess::ExitStatus state) mutable {
    const auto result=QJsonDocument::fromJson(check->readAllStandardOutput()).object();
    check->deleteLater();
    const auto title=FscText::tr("Run again");
    if (state!=QProcess::NormalExit || code || result["status"]!="preview" || result["deletes"].toBool()) {
      QMessageBox::warning(parent,title,FscText::tr("Review the profile, conflicts and deletions before retrying."));
      return;
    }
    QMessageBox box(QMessageBox::Question,title,FscText::tr("Start this reviewed job?"),
                    QMessageBox::Yes|QMessageBox::No,parent);
    box.setDefaultButton(QMessageBox::No);
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(safe(result["profile"].toString())+"\n"+
      safe(result[sync?"left":"source"].toString())+"\n"+safe(result[sync?"right":"target"].toString())+
      "\n"+(sync?result["direction"].toString():result["conflict"].toString()));
    box.setDetailedText(QString::fromUtf8(QJsonDocument(result).toJson()));
    if (box.exec()!=QMessageBox::Yes) return;
    args<<"--execute";
    if (sync) args<<result["plan"].toString();
    QProcess job;
    job.setProgram(QCoreApplication::applicationFilePath());
    job.setArguments(args<<"--json");
    job.setStandardOutputFile(QProcess::nullDevice());
    job.setStandardErrorFile(QProcess::nullDevice());
    if (!job.startDetached()) QMessageBox::warning(parent,title,FscText::tr("Failed"));
  });
  QObject::connect(check,&QProcess::errorOccurred,parent,[=](QProcess::ProcessError error) {
    if (error==QProcess::FailedToStart) {
      check->deleteLater();
      QMessageBox::warning(parent,FscText::tr("Run again"),FscText::tr("Failed"));
    }
  });
  check->start(QCoreApplication::applicationFilePath(),args+QStringList{"--json"});
}

inline void show(QWidget *parent,std::function<void(QString)> workflow) {
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Automated tasks"));
  d.resize(930,550);
  QVBoxLayout layout(&d);
  QHBoxLayout filters;
  layout.addLayout(&filters);
  QLineEdit profile;
  profile.setObjectName("runProfile");
  profile.setPlaceholderText(FscText::tr("All profiles"));
  QDateEdit from(QDate(1970,1,1)),to(QDate::currentDate());
  QComboBox status;
  status.setObjectName("runStatus");
  status.addItem(FscText::tr("All results"),QString());
  for (const auto &s:{"enabled","running","paused","completed","changed","unchanged","cancelled",
                      "failed","conflict","locked","partial","interrupted","missed","stale","deletion-blocked"})
    status.addItem(label(s),s);
  filters.addWidget(&profile,1);
  for (auto *date:{&from,&to}) {
    date->setCalendarPopup(true);
    filters.addWidget(new QLabel(date==&from?FscText::tr("From"):FscText::tr("To")));
    filters.addWidget(date);
  }
  filters.addWidget(&status);
  QTableWidget table(0,6);
  table.setHorizontalHeaderLabels({FscText::tr("Profile"),FscText::tr("Action"),FscText::tr("Trigger"),
    FscText::tr("Start"),FscText::tr("Status"),FscText::tr("Next run")});
  table.setSelectionMode(QAbstractItemView::SingleSelection);
  table.setSelectionBehavior(QAbstractItemView::SelectRows);
  table.setEditTriggers(QAbstractItemView::NoEditTriggers);
  table.horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
  table.horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
  table.verticalHeader()->hide();
  layout.addWidget(&table,1);
  QPlainTextEdit details;
  details.setReadOnly(true);
  details.setMaximumHeight(106);
  layout.addWidget(&details);
  QHBoxLayout actions;
  layout.addLayout(&actions);
  QPushButton pause,stop(FscText::tr("Cancel job")),retry(FscText::tr("Run again")),
              logs(FscText::tr("Synchronization log")),close(FscText::tr("Close"));
  stop.setObjectName("stopRun");
  for (auto *b:{&pause,&stop,&retry,&logs,&close}) {b->setAutoDefault(false); actions.addWidget(b);}
  actions.insertWidget(0,handbook::button(&d,"automation"));
  auto selected=[&] {
    auto *item=table.item(table.currentRow(),0);
    return item?item->data(Qt::UserRole).toJsonObject():QJsonObject{};
  };
  auto update=[&] {
    const auto row=selected();
    const bool plan=row["source"]=="plan", running=row["status"]=="running";
    pause.setText(row["status"]=="enabled"?FscText::tr("Pause"):FscText::tr("Resume"));
    pause.setEnabled(plan);
    stop.setEnabled(running);
    retry.setEnabled(row["kind"]!="maintenance" && !row.isEmpty() && !running && row["ref"]!="[…]" &&
                     row["from"]!="[…]" && row["to"]!="[…]");
    logs.setEnabled(!row["logs"].toArray().isEmpty());
    QStringList text;
    if (!row.isEmpty()) {
      text<<safe(row["profile"].toString())+"   "+label(row["status"].toString());
      if (plan || row["kind"]=="maintenance") text<<safe(row["detail"].toString());
      const auto delivery=QSettings().value("webhook/results/"+row["id"].toString()).toString();
      if (!delivery.isEmpty()) text<<(delivery=="sent"?FscText::tr("Delivered"):FscText::tr("Webhook delivery failed"));
      if (row.contains("from")) text<<safe(row["from"].toString())+" → "+safe(row["to"].toString())
          +"   "+QString::number(row["bytes"].toInteger())+" B";
      for (const auto &id:row["logs"].toArray()) text<<FscText::tr("Synchronization log")+"   "+id.toString();
    }
    details.setPlainText(text.join("\n"));
  };
  auto refresh=[&] {
    const auto last=selected()["id"].toString();
    QSignalBlocker block(&table);
    table.setRowCount(0);
    auto rows=runs();
    for (const auto &job:maintenance::list()) {
      const auto plan=scheduled::Plan::load(job.id);
      rows.prepend(QJsonObject{{"id","plan/"+job.id},{"ref",job.id},{"source","plan"},{"kind","maintenance"},
        {"profile",safe(job.description())},{"status",plan.enabled?"enabled":"paused"},
        {"detail",plan.time.toString()+" "+QString::fromUtf8(plan.zone)+" · "+safe(plan.status)},{"due",plan.enabled?plan.due:0}});
    }
    for (const auto &pair:directorySync::namedPairs()) {
      const auto plan=scheduled::Plan::load(pair.id);
      if (plan.binding.isEmpty()) continue;
      rows.prepend(QJsonObject{{"id","plan/"+pair.id},{"ref",pair.id},{"source","plan"},
        {"kind","schedule"},{"profile",safe(pair.name)},{"status",plan.enabled?"enabled":"paused"},
        {"detail",safe(plan.status)},{"due",plan.enabled?plan.due:0}});
    }
    int current=0;
    for (const auto &row:rows) {
      const auto name=safe(row["profile"].toString());
      const auto start=QDateTime::fromMSecsSinceEpoch(row["start"].toInteger());
      const auto due=row["due"].toInteger();
      if (!name.contains(profile.text(),Qt::CaseInsensitive) ||
          (status.currentIndex() && status.currentData().toString()!=row["status"].toString()) ||
          (row.contains("start") && (start.date()<from.date() || start.date()>to.date()))) continue;
      const int index=table.rowCount();
      table.insertRow(index);
      const QStringList cells{name,label(row["kind"].toString()),row["source"]=="plan"?QString():label(row["source"].toString()),
        row.contains("start")?QLocale().toString(start,QLocale::ShortFormat):QString(),label(row["status"].toString()),
        due?QLocale().toString(QDateTime::fromSecsSinceEpoch(due),QLocale::ShortFormat):QString()};
      for (int i=0;i<cells.size();++i) table.setItem(index,i,new QTableWidgetItem(cells[i]));
      table.item(index,0)->setData(Qt::UserRole,row);
      if (row["id"].toString()==last) current=index;
    }
    if (table.rowCount()) table.setCurrentCell(current,0);
    update();
  };
  QObject::connect(&profile,&QLineEdit::textChanged,&d,refresh);
  QObject::connect(&status,&QComboBox::currentIndexChanged,&d,refresh);
  for (auto *date:{&from,&to}) QObject::connect(date,&QDateEdit::dateChanged,&d,refresh);
  QObject::connect(&table,&QTableWidget::currentCellChanged,&d,update);
  QObject::connect(&pause,&QPushButton::clicked,&d,[&] {
    const auto row=selected();
    if (!toggle(row["ref"].toString(),row["status"]!="enabled"))
      QMessageBox::warning(&d,d.windowTitle(),FscText::tr("Check the current schedule and try again."));
    refresh();
  });
  QObject::connect(&stop,&QPushButton::clicked,&d,[&]{requestStop(selected()["id"].toString());});
  QObject::connect(&retry,&QPushButton::clicked,&d,[&] {
    const auto row=selected();
    if (row["kind"]=="workflow") workflow(row["ref"].toString());
    else restart(&d,row);
  });
  QObject::connect(&logs,&QPushButton::clicked,&d,[&] {
    const auto ids=selected()["logs"].toArray();
    for (const auto &id:ids) if (syncLog::ids().contains(id.toString())) syncLog::show(&d,id.toString());
  });
  QObject::connect(&close,&QPushButton::clicked,&d,&QDialog::accept);
  QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,&d,refresh);
  timer.start(2000);
  refresh();
  d.exec();
}
}
