#pragma once
#include "portable.h"
#include "storageranking.h"
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonDocument>
#include <QMessageBox>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>

namespace storage {
inline QString seriesId(const QString &target,const QString &root,bool blocks) {
  const auto data=QJsonDocument(QJsonArray{target,root,blocks}).toJson(QJsonDocument::Compact);
  return QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex();
}
inline bool complete(const Scan &s) {
  const auto root=s.entries.value(s.root);
  return root.folder && !s.cancelled && root.complete && !root.stale;
}
inline QJsonObject snapshot(const QString &target,const Scan &s) {
  QJsonArray entries;
  for (auto it=s.entries.begin();it!=s.entries.end();++it) {
    entries.append(QJsonObject{{"at",it->measured.toUTC().toString(Qt::ISODateWithMs)},{"path",it.key()},{"total",it->total},{"folder",it->folder},
      {"file",it->file},{"complete",it->complete && !it->stale},{"size",it->size},{"own",it->own}});
  }
  return {{"origin",s.origin},{"summaries",s.summaries},{"target",target},{"root",s.root},{"blocks",s.blocks},{"complete",complete(s)},
          {"time",s.measured.toUTC().toString(Qt::ISODateWithMs)},{"entries",entries}};
}

struct History {
  QString dir=portable::state(QStandardPaths::AppLocalDataLocation)+"/storage-history-v1";
  // The opt-in belongs to one remote site and endpoint, never the local pane.
  QString enabledTarget;
  bool enabled(const QString &target) const {
    return (!enabledTarget.isEmpty() && enabledTarget==target) || QSettings().value("storage/history",false).toBool();
  }
  QStringList series() const {
    QStringList ids;
    for (const auto &file:QDir(dir).entryList({"*.json"},QDir::Files|QDir::NoSymLinks))
      if (file.size()==69) ids<<file.left(64);
    return ids;
  }
  QJsonArray read(const QString &id,bool *ok=nullptr) const {
    if (ok) *ok=false;
    QFile file(dir+"/"+id+".json");
    if (!file.exists()) { if (ok) *ok=true; return {}; }
    if (QFileInfo(file).isSymLink() || !file.open(QIODevice::ReadOnly)) return {};
    const auto doc=QJsonDocument::fromJson(file.readAll());
    if (!doc.isArray() || file.error()!=QFile::NoError) return {};
    for (const auto &value:doc.array()) {
      const auto item=value.toObject();
      if (seriesId(item["target"].toString(),item["root"].toString(),item["blocks"].toBool())!=id ||
          !item["entries"].isArray()) return {};
    }
    if (ok) *ok=true;
    return doc.array();
  }
  // Only read ancestor series for this endpoint. Old local snapshots have
  // no site identity and remain available solely in the explicit timeline.
  Scan restore(const QString &target,const QString &origin,QString path,bool blocks,bool exact=false) const {
    Scan best;
    if (origin.isEmpty() || target.isEmpty() || !enabled(target) ||
        !path.startsWith('/') || QDir::cleanPath(path)!=path) return best;
    for (auto root=path;;root=parent(root)) {
      for (const auto &value:read(seriesId(target,root,blocks))) {
        const auto item=value.toObject();
        if (!item["blocks"].isBool() || !item["complete"].toBool() ||
            item["origin"].toString(item.contains("origin") || target=="local" ? QString() : target)!=origin) continue;
        Scan scan;
        scan.origin=origin;
        scan.root=root;
        scan.blocks=blocks;
        scan.summaries=item["summaries"].toBool();
        scan.measured=QDateTime::fromString(item["time"].toString(),Qt::ISODateWithMs).toLocalTime();
        if (!scan.measured.isValid() || scan.measured<=best.measured || (scan.summaries && !blocks)) continue;
        bool valid=true;
        for (const auto &row:item["entries"].toArray()) {
          const auto data=row.toObject();
          const auto key=data["path"].toString();
          Node n;
          n.historical=true;
          n.folder=data["folder"].toBool();
          n.file=data["file"].toBool();
          n.total=data["total"].toInteger(-1);
          n.own=data["own"].toInteger(-1);
          n.size=data["size"].toInteger(-1);
          n.measured=data.contains("at") ? QDateTime::fromString(data["at"].toString(),Qt::ISODateWithMs).toLocalTime() : scan.measured;
          if (!under(root,key) || QDir::cleanPath(key)!=key || key.contains(QChar::Null) ||
              scan.entries.contains(key) || !data["complete"].toBool() || !data["folder"].isBool() ||
              !data["file"].isBool() || (n.folder && n.file) || (scan.summaries && !n.folder) ||
              !n.measured.isValid() || n.total<0 || n.size<0 || n.own<0) { valid=false; break; }
          scan.entries.insert(key,n);
        }
        if (!valid || !scan.entries.value(path).folder || !scan.entries.value(root).folder) continue;
        for (auto it=scan.entries.cbegin();it!=scan.entries.cend();++it) {
          if (it.key()==root) continue;
          const auto up=scan.entries.value(parent(it.key()));
          if (!up.folder || up.total<it->total) { valid=false; break; }
        }
        if (valid) best=std::move(scan);
      }
      if (exact || root=="/") break;
    }
    return best;
  }
  bool write(const QString &id,const QJsonArray &list) const {
    if (id.size()!=64 || id.contains('/') || !QDir().mkpath(dir)) return false;
    const auto path=dir+"/"+id+".json";
    if (list.isEmpty()) return QFile::remove(path);
    QSaveFile file(path);
    const auto data=QJsonDocument(list).toJson(QJsonDocument::Compact);
    return file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner|QFile::WriteOwner) &&
           file.write(data)==data.size() && file.commit();
  }
  bool save(const QString &target,const Scan &s) const {
    QSettings prefs;
    if (!enabled(target) || target.isEmpty() || s.root.isEmpty()) return true;
    const auto id=seriesId(target,s.root,s.blocks);
    bool ok=false;
    auto list=read(id,&ok);
    if (!ok) return false;
    const auto item=snapshot(target,s);
    if (list.isEmpty() || list.first()!=item) list.prepend(item);
    const auto limit=qBound(1,prefs.value("storage/limit",10).toInt(),100);
    while (list.size()>limit) list.removeLast();
    return write(id,list);
  }
};

inline QString describe(const QJsonObject &item) {
  return item["target"].toString()+" · "+item["root"].toString()+" · "+unit(item["blocks"].toBool());
}
struct Change {
  QString path,state,percent;
  qint64 delta=0;
  bool known=false;
};
inline QString signedValue(qint64 value) {
  return (value>0?QString("+"):QString())+QString::number(value);
}
inline QList<Change> changes(const QJsonObject &before,const QJsonObject &after,bool growth) {
  for (QString key:{"target","root","blocks"})
    if (!before.contains(key) || before[key]!=after[key]) return {};
  QMap<QString,QJsonObject> old,current;
  QSet<QString> paths;
  auto index=[&](const QJsonObject &snapshot,QMap<QString,QJsonObject> &out) {
    for (const auto &v:snapshot["entries"].toArray()) {
      const auto path=v.toObject()["path"].toString();
      paths.insert(path);
      out[path]=v.toObject();
    }
  };
  index(before,old);
  index(after,current);
  QList<Change> result;
  for (const auto &path:paths) {
    const auto a=old.value(path),b=current.value(path);
    Change row{path,FscText::tr("Unknown"),"—"};
    const bool validA=a.isEmpty()?before["complete"].toBool():a["complete"].toBool();
    const bool validB=b.isEmpty()?after["complete"].toBool():b["complete"].toBool();
    if (validA && validB) {
      row.known=true;
      const auto start=a["total"].toInteger();
      row.delta=b["total"].toInteger()-start;
      row.state=a.isEmpty()?FscText::tr("New"):b.isEmpty()?FscText::tr("Removed"):FscText::tr("Measured");
      if (start>0) row.percent=(row.delta>0?QString("+"):QString())+
          QString::number(100.0*row.delta/start,'g',6)+" %";
    }
    result.append(row);
  }
  std::sort(result.begin(),result.end(),[&](const Change &a,const Change &b) {
    if (a.known!=b.known) return a.known;
    if (a.delta==b.delta) return a.path<b.path;
    return growth?a.delta>b.delta:a.delta<b.delta;
  });
  return result;
}

inline void compareHistory(QWidget *parent,const QJsonArray &list,int selected) {
  if (list.size()<2) return;
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Compare measurements"));
  QVBoxLayout layout(&dialog);
  QComboBox from,to;
  for (const auto &v:list) {
    const auto time=v.toObject()["time"].toString();
    from.addItem(time);
    to.addItem(time);
  }
  from.setCurrentIndex(selected>0?selected:1);
  to.setCurrentIndex(selected>0?selected-1:0);
  layout.addWidget(&from);
  layout.addWidget(&to);
  QCheckBox shrink(FscText::tr("Largest decrease first"));
  layout.addWidget(&shrink);
  QLabel summary;
  summary.setTextFormat(Qt::PlainText);
  layout.addWidget(&summary);
  QTableWidget table(0,4);
  table.setEditTriggers(QAbstractItemView::NoEditTriggers);
  table.setHorizontalHeaderLabels({FscText::tr("Path"),FscText::tr("Change (B)"),"%",FscText::tr("Status")});
  table.horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
  layout.addWidget(&table);
  auto render=[&] {
    const auto a=list.at(from.currentIndex()).toObject(),b=list.at(to.currentIndex()).toObject();
    auto rows=changes(a,b,!shrink.isChecked());
    table.setRowCount(rows.size());
    summary.setText(FscText::tr("Unknown"));
    for (int i=0;i<rows.size();++i) {
      const auto &row=rows[i];
      const auto delta=row.known?signedValue(row.delta):QString("—");
      if (row.path==a["root"].toString())
        summary.setText(row.path+" · "+unit(a["blocks"].toBool())+" · "+delta+" B · "+row.percent);
      table.setItem(i,0,new QTableWidgetItem(row.path));
      table.setItem(i,1,new QTableWidgetItem(delta));
      table.setItem(i,2,new QTableWidgetItem(row.percent));
      table.setItem(i,3,new QTableWidgetItem(row.state));
    }
  };
  for (auto *choice:{&from,&to}) QObject::connect(choice,&QComboBox::currentIndexChanged,&dialog,render);
  QObject::connect(&shrink,&QCheckBox::toggled,&dialog,render);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  layout.addWidget(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  render();
  dialog.resize(800,520);
  dialog.exec();
}
inline void timeline(QWidget *parent,const QString &target,const Scan &current,const History &history={})
{
  QSettings prefs;
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Storage history"));
  QVBoxLayout layout(&dialog);
  auto *hint=new QLabel(FscText::tr("Store future measurements locally with target reference, full paths, sizes, measurement type, time and completeness. Oldest snapshots are removed per series on save."));
  hint->setWordWrap(true);
  layout.addWidget(hint);
  QCheckBox enabled(FscText::tr("Save storage history"));
  enabled.setChecked(prefs.value("storage/history",false).toBool());
  layout.addWidget(&enabled);
  if (!target.isEmpty() && history.enabledTarget==target) {
    auto *note=new QLabel(FscText::tr("Automatic analysis saves history for this site independently of the global setting."));
    note->setWordWrap(true);
    layout.addWidget(note);
  }
  QSpinBox limit;
  limit.setRange(1,100);
  limit.setPrefix(FscText::tr("Snapshots per series: "));
  limit.setValue(prefs.value("storage/limit",10).toInt());
  layout.addWidget(&limit);
  QComboBox series,times;
  layout.addWidget(&series);
  layout.addWidget(&times);
  QTableWidget entries(0,3);
  entries.setEditTriggers(QAbstractItemView::NoEditTriggers);
  entries.setHorizontalHeaderLabels({FscText::tr("Path"),FscText::tr("Bytes"),FscText::tr("Status")});
  entries.horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
  layout.addWidget(&entries);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  auto *compare=buttons.addButton(FscText::tr("Compare measurements"),QDialogButtonBox::ActionRole);
  auto *save=buttons.addButton(FscText::tr("Save current analysis"),QDialogButtonBox::ActionRole);
  auto *remove=buttons.addButton(FscText::tr("Delete snapshot"),QDialogButtonBox::ActionRole);
  auto *clear=buttons.addButton(FscText::tr("Clear series"),QDialogButtonBox::ActionRole);
  layout.addWidget(&buttons);
  auto config=[&] {
    prefs.setValue("storage/history",enabled.isChecked());
    prefs.setValue("storage/limit",limit.value());
    save->setEnabled(history.enabled(target) && !current.root.isEmpty() && !target.isEmpty());
  };
  save->setEnabled(history.enabled(target) && !current.root.isEmpty() && !target.isEmpty());
  QObject::connect(&enabled,&QCheckBox::toggled,&dialog,config);
  QObject::connect(&limit,&QSpinBox::valueChanged,&dialog,config);
  QJsonArray list;
  auto render=[&] {
    const int index=times.currentIndex();
    const auto rows=index<0?QJsonArray():list.at(index).toObject()["entries"].toArray();
    entries.setRowCount(rows.size());
    for (int i=0;i<rows.size();++i) {
      auto item=rows.at(i).toObject();
      entries.setItem(i,0,new QTableWidgetItem(item["path"].toString()));
      entries.setItem(i,1,new QTableWidgetItem(QString::number(item["total"].toInteger())));
      entries.setItem(i,2,new QTableWidgetItem(item["complete"].toBool()?FscText::tr("Measured"):FscText::tr("Incomplete")));
    }
    compare->setEnabled(list.size()>1);
    clear->setEnabled(index>=0);
    remove->setEnabled(index>=0);
  };
  auto load=[&] {
    QSignalBlocker block(times);
    times.clear();
    list=history.read(series.currentData().toString());
    for (const auto &v:list) {
      auto item=v.toObject();
      times.addItem(item["time"].toString()+" · "+(item["complete"].toBool()?FscText::tr("Measured"):FscText::tr("Incomplete")));
    }
    render();
  };
  auto refresh=[&](const QString &id) {
    QSignalBlocker block(series);
    series.clear();
    for (const auto &key:history.series()) {
      const auto values=history.read(key);
      if (!values.isEmpty()) series.addItem(describe(values.first().toObject()),key);
    }
    if (series.findData(id)>=0) series.setCurrentIndex(series.findData(id));
    load();
  };
  auto failed=[&] {QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Could not update storage history."));};
  auto erase=[&](bool all) {
    if (QMessageBox::question(&dialog,dialog.windowTitle(),all?FscText::tr("Clear this series?"):FscText::tr("Delete this snapshot?"),
                              QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    const auto id=series.currentData().toString();
    auto next=list;
    if (all) next={}; else next.removeAt(times.currentIndex());
    if (history.read(id)!=list || !history.write(id,next)) failed();
    refresh(id);
  };
  QObject::connect(&series,&QComboBox::currentIndexChanged,&dialog,load);
  QObject::connect(&times,&QComboBox::currentIndexChanged,&dialog,render);
  QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{erase(false);});
  QObject::connect(clear,&QPushButton::clicked,&dialog,[&]{erase(true);});
  QObject::connect(compare,&QPushButton::clicked,&dialog,[&]{compareHistory(&dialog,list,times.currentIndex());});
  QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
    if (!history.save(target,current)) failed();
    refresh(seriesId(target,current.root,current.blocks));
  });
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  refresh(seriesId(target,current.root,current.blocks));
  dialog.resize(820,520);
  dialog.exec();
}
}
