#pragma once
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
    entries.append(QJsonObject{{"path",it.key()},{"total",it->total},{"folder",it->folder},
      {"file",it->file},{"complete",it->complete && !it->stale},{"size",it->size},{"own",it->own}});
  }
  return {{"target",target},{"root",s.root},{"blocks",s.blocks},{"complete",complete(s)},
          {"time",s.measured.toUTC().toString(Qt::ISODateWithMs)},{"entries",entries}};
}

struct History {
  QString dir=QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)+"/storage-history-v1";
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
    if (!prefs.value("storage/history",false).toBool() || target.isEmpty() || s.root.isEmpty()) return true;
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
  auto *save=buttons.addButton(FscText::tr("Save current analysis"),QDialogButtonBox::ActionRole);
  auto *remove=buttons.addButton(FscText::tr("Delete snapshot"),QDialogButtonBox::ActionRole);
  auto *clear=buttons.addButton(FscText::tr("Clear series"),QDialogButtonBox::ActionRole);
  layout.addWidget(&buttons);
  auto config=[&] {
    prefs.setValue("storage/history",enabled.isChecked());
    prefs.setValue("storage/limit",limit.value());
    save->setEnabled(enabled.isChecked() && !current.root.isEmpty() && !target.isEmpty());
  };
  save->setEnabled(enabled.isChecked() && !current.root.isEmpty() && !target.isEmpty());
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
