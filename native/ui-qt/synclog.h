#pragma once
#include "automation.h"
#include "translations.h"
#include "syncitem.h"
#include <QDateEdit>
#include <QCoreApplication>
#include <functional>
#include <vector>
#include <algorithm>
#include <QComboBox>
#include <QDialog>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QUuid>
#include <QVBoxLayout>

namespace syncLog {
enum Source { Manual, Schedule, Watch };
enum Result { Done, Skipped, Cancelled, Conflict, Failed, Excluded, Unverified, Listing, History };
inline QString outcome(int code) {
  switch(code) {
    case Done:return FscText::tr("Completed");
    case Skipped:return FscText::tr("Skipped");
    case Cancelled:return FscText::tr("Cancelled");
    case Conflict:return FscText::tr("Conflict");
    case Excluded:return FscText::tr("Excluded");
    case Listing:return FscText::tr("Incomplete comparison");
    case History:return FscText::tr("History update failed");
    case Unverified:return FscText::tr("Batch interrupted. Check the target.");
    default:return FscText::tr("Transfer or verification failed");
  }
}
inline QString clean(QString value) {
  static const QRegularExpression sensitive(
    R"((://|[?&](sig|key|auth)=|(?:password|passwd|token|secret|signature|authorization|api[_-]?key)\s*[:=]|[^\s/]+:[^/\s]+@))",
    QRegularExpression::CaseInsensitiveOption);
  if (value.contains(sensitive)) return "[…]";
  return value.replace('\n',' ').replace('\r',' ');
}
inline QString key(QString id) { return "syncRuns/items/"+id; }
inline QStringList ids() {
  QSettings s;
  s.beginGroup("syncRuns/items");
  auto list=s.childKeys();
  list.sort();
  std::reverse(list.begin(),list.end());
  return list;
}
inline int limit() { return qBound(1,QSettings().value("syncRuns/limit",100).toInt(),1000); }
inline void trim(int keep) {
  QSettings s;
  const auto list=ids();
  for (int i=keep;i<list.size();++i) s.remove(key(list[i]));
}
inline QJsonObject read(QString id) {
  return QJsonDocument::fromJson(QSettings().value(key(id)).toByteArray()).object();
}
// Store only typed actions, results and display paths. No engine errors or connection objects.
inline std::function<void(QString)> finished;
struct Run {
  QString saved;
  QJsonObject data;
  QJsonArray rows;
  Result result=Done;
  bool changed=false;
  Run(Source trigger,QString left,QString right,int direction=0,QString profile={})
    :data{{"source",int(trigger)},{"start",double(QDateTime::currentMSecsSinceEpoch())},
          {"left",clean(left)},{"right",clean(right)},{"direction",direction},{"profile",clean(profile)}} {}
  void add(QString path,int action,Result state) {
    rows.append(QJsonArray{clean(path),action,int(state)});
    if (state==Done) {
      changed=true;
      if (result==Skipped) result=Done;
    }
    if (state==Conflict || state==Cancelled || state>=Unverified || state==Failed) result=state;
    else if ((state==Skipped || state==Excluded) && result==Done && !changed) result=Skipped;
  }
  void batch(const std::vector<directorySync::SyncItem> &items,bool success,QString prefix={}) {
    for (const auto &item:items) add(prefix+QString::fromStdString(item.previous.empty()?item.name:item.previous+" → "+item.name),int(item.action),success?Done:Unverified);
    if (!success) result=Failed;
  }
  QString save(bool retrying=false) {
    if (!saved.isEmpty()) return saved;
    const auto end=QDateTime::currentMSecsSinceEpoch();
    data["end"]=double(end);
    data["result"]=int(result);
    data["rows"]=rows;
    const auto id=QString::number(end)+"-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSettings s;
    s.setValue(key(id),QJsonDocument(data).toJson(QJsonDocument::Compact));
    trim(limit());
    saved=id;
    automation::link(id);
    if (!retrying && QCoreApplication::instance())
      QMetaObject::invokeMethod(QCoreApplication::instance(),[id]{ if (finished) finished(id); },Qt::QueuedConnection);
    return id;
  }
};
inline bool matches(const QJsonObject &run,QDate from,QDate to,QString profile,int result,QString query) {
  const auto day=QDateTime::fromMSecsSinceEpoch(qint64(run["start"].toDouble())).date();
  if (day<from || day>to || (!profile.isEmpty() && run["profile"].toString()!=profile) ||
      (result>=0 && run["result"].toInt()!=result)) return false;
  if (query.isEmpty()) return true;
  for (const auto &entry:run["rows"].toArray())
    if (entry.toArray().at(0).toString().contains(query,Qt::CaseInsensitive)) return true;
  return false;
}
inline void show(QWidget *parent,QString selected={}) {
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Synchronization log"));
  d.resize(920,590);
  QVBoxLayout layout(&d);
  auto *filters=new QHBoxLayout;
  layout.addLayout(filters);
  QDateEdit from(QDate(1970,1,1)),to(QDate::currentDate());
  for (auto *date:{&from,&to}) { date->setCalendarPopup(true); filters->addWidget(date); }
  QComboBox profile,result;
  profile.addItem(FscText::tr("All profiles"),QString());
  for (const auto &id:ids()) {
    const auto name=read(id)["profile"].toString();
    if (!name.isEmpty() && profile.findData(name)<0) profile.addItem(name,name);
  }
  result.addItem(FscText::tr("All results"),-1);
  for (int i=0;i<=History;++i) result.addItem(outcome(i),i);
  filters->addWidget(&profile);
  filters->addWidget(&result);
  QLineEdit query;
  query.setPlaceholderText(FscText::tr("File name"));
  filters->addWidget(&query);
  QTableWidget runs(0,6),details(0,3);
  runs.setObjectName("syncRuns");
  details.setObjectName("syncDetails");
  runs.setHorizontalHeaderLabels({FscText::tr("Start"),FscText::tr("End"),FscText::tr("Trigger"),
    FscText::tr("Profile"),FscText::tr("Folders"),FscText::tr("Result")});
  details.setHorizontalHeaderLabels({FscText::tr("Path"),FscText::tr("Action"),FscText::tr("Result")});
  for (auto *table:{&runs,&details}) {
    layout.addWidget(table);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->horizontalHeader()->setStretchLastSection(true);
    table->verticalHeader()->hide();
  }
  auto append=[](QTableWidget &table,const QStringList &values) {
    const auto row=table.rowCount();
    table.insertRow(row);
    for (int col=0;col<values.size();++col) table.setItem(row,col,new QTableWidgetItem(values[col]));
  };
  const QStringList sources{FscText::tr("Manual"),FscText::tr("Schedule"),FscText::tr("Watch")};
  const QStringList arrows{" → "," ← "," ↔ "};
  const QStringList actions{"—",FscText::tr("Copy")+" →",FscText::tr("Copy")+" ←",
                             FscText::tr("Delete")+" →",FscText::tr("Delete")+" ←",
                             FscText::tr("Move on server"),FscText::tr("Move locally")};
  auto refresh=[&] {
    runs.setRowCount(0);
    details.setRowCount(0);
    for (const auto &id:ids()) {
      const auto r=read(id);
      if (!matches(r,from.date(),to.date(),profile.currentData().toString(),result.currentData().toInt(),query.text())) continue;
      auto time=[&](QString k){return QDateTime::fromMSecsSinceEpoch(qint64(r[k].toDouble())).toString("yyyy-MM-dd HH:mm:ss");};
      append(runs,{time("start"),time("end"),sources.value(r["source"].toInt()),r["profile"].toString(),
        r["left"].toString()+arrows.value(r["direction"].toInt())+r["right"].toString(),outcome(r["result"].toInt())});
      runs.item(runs.rowCount()-1,0)->setData(Qt::UserRole,id);
    }
    if (!selected.isEmpty()) {
      for (int row=0;row<runs.rowCount();++row)
        if (runs.item(row,0)->data(Qt::UserRole)==selected) runs.setCurrentCell(row,0);
      selected.clear();
    } else if (runs.rowCount()) runs.setCurrentCell(0,0);
  };
  QObject::connect(&runs,&QTableWidget::currentCellChanged,&d,[&](int row) {
    details.setRowCount(0);
    if (row<0 || !runs.item(row,0)) return;
    const auto run=read(runs.item(row,0)->data(Qt::UserRole).toString());
    int decision=-1;
    for (const auto &value:run["rows"].toArray()) {
      const auto entry=value.toArray();
      if (decision<0 && entry.at(2).toInt()==Conflict) decision=details.rowCount();
      append(details,{entry.at(0).toString(),actions.value(entry.at(1).toInt()),outcome(entry.at(2).toInt())});
    }
    if (decision>=0) details.setCurrentCell(decision,0);
  });
  for (auto *date:{&from,&to}) QObject::connect(date,&QDateEdit::dateChanged,&d,refresh);
  for (auto *list:{&profile,&result}) QObject::connect(list,&QComboBox::currentIndexChanged,&d,refresh);
  QObject::connect(&query,&QLineEdit::textChanged,&d,refresh);
  auto *buttons=new QHBoxLayout;
  layout.addLayout(buttons);
  QSpinBox keep;
  keep.setRange(1,1000);
  keep.setValue(limit());
  buttons->addWidget(new QLabel(FscText::tr("Maximum runs")));
  buttons->addWidget(&keep);
  QPushButton save(FscText::tr("Save")),remove(FscText::tr("Remove selected")),clear(FscText::tr("Clear log"));
  for (auto *button:{&save,&remove,&clear}) buttons->addWidget(button);
  auto confirm=[&]{return QMessageBox::question(&d,d.windowTitle(),FscText::tr("Remove log entries permanently?"),
    QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes;};
  QObject::connect(&save,&QPushButton::clicked,&d,[&] {
    if (keep.value()<ids().size() && !confirm()) return;
    QSettings().setValue("syncRuns/limit",keep.value());
    trim(keep.value());
    refresh();
  });
  QObject::connect(&remove,&QPushButton::clicked,&d,[&] {
    const auto rows=runs.selectionModel()->selectedRows();
    if (rows.isEmpty() || !confirm()) return;
    for (auto index:rows) QSettings().remove(key(index.data(Qt::UserRole).toString()));
    refresh();
  });
  QObject::connect(&clear,&QPushButton::clicked,&d,[&]{ if (confirm()) { trim(0); refresh(); } });
  refresh();
  d.exec();
}
}
