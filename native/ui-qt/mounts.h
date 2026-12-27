#pragma once
#include "serverinspector.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>

namespace serverResources {
struct Mount {
  QString path,type,device,access;
  qint64 size=-1,used=-1,available=-1;
  bool covers(const QString &dir) const {
    return dir==path || (dir.startsWith('/') && (path=="/" || dir.startsWith(path+"/")));
  }
  static QString space(qint64 bytes) {
    return bytes<0?FscText::tr("Unknown"):QLocale().formattedDataSize(bytes,1);
  }
};
inline QList<Mount> mounts(const Lines &lines) {
  QByteArray topology,stats;
  bool listed=false,complete=false;
  for (const auto &line:lines) {
    if (line=="FSC_MOUNTS") listed=true;
    else if (line=="FSC_END") complete=true;
    else (listed?stats:topology)+=QByteArray::fromStdString(line);
  }
  if (!listed) return {};
  const auto rows=QJsonDocument::fromJson(topology).object()["filesystems"].toArray();
  const auto values=complete?QJsonDocument::fromJson(stats).object()["filesystems"].toArray():QJsonArray{};
  QList<Mount> result;
  for (int i=0;i<rows.size();++i) {
    const auto row=rows.at(i).toObject();
    const auto options=row["vfs-options"].toString().split(',');
    Mount item{row["target"].toString(),row["fstype"].toString(),row["maj:min"].toString(),
      options.contains("ro")?FscText::tr("Read-only"):options.contains("rw")?FscText::tr("Read/write"):FscText::tr("Unknown")};
    if (!item.path.startsWith('/') || item.path.contains(QChar(0))) continue;
    if (i<values.size()) {
      auto v=values.at(i).toObject();
      if (v["target"]==row["target"] && v["maj:min"]==row["maj:min"] && v["fstype"]==row["fstype"]) {
        item.size=v["size"].toInteger(-1);
        item.used=v["used"].toInteger(-1);
        item.available=v["avail"].toInteger(-1);
      }
    }
    result.append(item);
  }
  return result;
}
class Mounts final:public Inspector {
  std::function<QString()> path;
public:
  QPushButton *open=new QPushButton(FscText::tr("Open"));
  QPushButton *stop=new QPushButton(FscText::tr("Stop"));
  Mounts(QWidget *parent,std::function<Target()> current,std::function<QString()> directory,
         std::function<bool(QString)> navigate)
    :Inspector(parent,current,engine::ResourceView::Mounts,FscText::tr("Server file systems"),
      {FscText::tr("Mount point"),FscText::tr("Type"),FscText::tr("Capacity"),FscText::tr("Used"),
       FscText::tr("Available"),FscText::tr("Access")}),path(directory) {
    actions->insertWidget(0,open);
    actions->insertWidget(1,stop);
    connect(stop,&QPushButton::clicked,this,[this]{cancelRead();});
    auto visit=[this,current,navigate] {
      auto *item=table->currentItem();
      if (!item || !refresh->isEnabled() || !owns(current())) return;
      if (navigate(item->text(0))) close();
      else status->setText(FscText::tr("Cannot open this mount point."));
    };
    connect(open,&QPushButton::clicked,this,visit);
    connect(table,&QTreeWidget::itemDoubleClicked,this,visit);
  }
  bool matches(QTreeWidgetItem *) override {return true;}
  QString populate(const Lines &lines) override {
    const auto list=mounts(lines);
    const auto dir=path();
    QTreeWidgetItem *best=nullptr;
    bool missing=false;
    for (const auto &m:list) {
      auto *row=new NumericRow(table,{m.path,m.type,Mount::space(m.size),Mount::space(m.used),Mount::space(m.available),m.access});
      row->setData(2,Qt::UserRole+1,m.size);
      row->setData(3,Qt::UserRole+1,m.used);
      row->setData(4,Qt::UserRole+1,m.available);
      if (m.size<0 || m.used<0 || m.available<0) missing=true;
      if (m.covers(dir) && (!best || m.path.size()>best->text(0).size())) best=row;
    }
    if (best) {
      auto font=best->font(0);
      font.setBold(true);
      best->setFont(0,font);
      table->setCurrentItem(best);
    }
    if (list.isEmpty()) return FscText::tr("No mount points available. Check findmnt and SSH access.");
    return missing?FscText::tr("Some file system measurements are unavailable."):FscText::tr("Mount points: %1").arg(list.size());
  }
};
}
