#pragma once
#include "serverresources.h"
#include "logindialog.h"
#include <QTreeWidget>
#include <QDialog>
#include <QSettings>

namespace serverResources {
struct Target {
  int id=0;
  QString site,address;
  QString profile() const {
    if (!site.isEmpty()) {
      QSettings db;
      for (const auto &name:savedSiteNames())
        if (db.value("sites/"+name+"/siteId").toString()==site) return name;
    }
    return FscText::tr("Direct connection");
  }
};
inline QString stamp(QDateTime time,QDateTime now) {
  if (!time.isValid()) return FscText::tr("No measurement yet");
  const auto age=time.secsTo(now);
  auto text=time.toLocalTime().toString("yyyy-MM-dd HH:mm:ss t");
  if (age<0 || age>120) text+=" · "+FscText::tr("Out of date");
  return text;
}
class Dashboard final:public QDialog {
  std::function<Target()> target;
  QTimer timer;
  QVBoxLayout *layout=new QVBoxLayout(this);
  QLabel *title=new QLabel,*endpoint=new QLabel,*timestamp=new QLabel;
  QTreeWidget *metrics=new QTreeWidget;
  QWidget *body=nullptr;
  QDateTime lastRead,lastSample;
  int id=-1;
public:
  Page *page=nullptr;
  Series *live=nullptr;
  Dashboard(QWidget *parent,std::function<Target()> active):QDialog(parent),target(active) {
    setWindowTitle(FscText::tr("Server dashboard"));
    resize(640,580);
    for (auto *label:{title,endpoint,timestamp}) {
      label->setTextFormat(Qt::PlainText);
      label->setTextInteractionFlags(Qt::TextSelectableByMouse);
      label->setWordWrap(true);
    }
    auto f=title->font();
    f.setBold(true);
    f.setPointSizeF(f.pointSizeF()+2);
    title->setFont(f);
    layout->addWidget(title);
    layout->addWidget(endpoint);
    layout->addWidget(timestamp);
    metrics->setObjectName("dashboardMetrics");
    metrics->setAccessibleName(FscText::tr("Server dashboard"));
    metrics->setHeaderLabels({FscText::tr("Resource"),FscText::tr("Value"),FscText::tr("Live")});
    metrics->setAlternatingRowColors(true);
    metrics->setStyleSheet("QTreeView::item { padding-top: 3px; padding-bottom: 3px; }");
    metrics->setExpandsOnDoubleClick(false);
    metrics->setMinimumHeight(168);
    metrics->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    metrics->header()->setStretchLastSection(false);
    metrics->header()->setSectionResizeMode(1,QHeaderView::Stretch);
    metrics->header()->setSectionResizeMode(2,QHeaderView::ResizeToContents);
    layout->addWidget(metrics,1);
    connect(metrics,&QTreeWidget::itemClicked,this,[](QTreeWidgetItem *row){
      if (!row->parent()) row->setExpanded(!row->isExpanded());
    });
    connect(metrics,&QTreeWidget::itemActivated,this,[](QTreeWidgetItem *row){
      if (!row->parent()) row->setExpanded(true);
    });
    connect(&timer,&QTimer::timeout,this,[this]{sync();});
    timer.setInterval(500);
  }
  void sync() {
    if (!isVisible()) return;
    const auto current=target();
    if (id!=current.id) {
      id=current.id;
      if (body) {
        body->hide();
        layout->removeWidget(body);
        body->deleteLater();
        body=nullptr;
        page=nullptr;
        live=nullptr;
      }
      metrics->clear();
      metrics->setVisible(id>0);
      timestamp->setVisible(id>0);
      endpoint->setVisible(id>0);
      title->setText(id?current.profile():FscText::tr("Connect a remote session first."));
      endpoint->setText(current.address);
      if (!id) return;
      body=new QWidget;
      auto *controls=new QVBoxLayout(body);
      controls->setContentsMargins(0,0,0,0);
      page=new Page(id,current.address);
      page->text->hide();
      page->layout()->setContentsMargins(0,0,0,0);
      page->cancel->hide();
      page->refresh->setText(FscText::tr("Refresh"));
      page->refresh->setToolTip(FscText::tr("Request read-only system information using a separate SSH shell."));
      page->refresh->setAutoDefault(false);
      controls->addWidget(page);
      live=new Series(id);
      live->layout()->setContentsMargins(0,0,0,0);
      live->start->setText(FscText::tr("Start live"));
      live->seconds->setAccessibleName(FscText::tr("Refresh interval"));
      live->table->setAccessibleName(FscText::tr("Server load"));
      live->table->setMinimumHeight(92);
      for (int column=1;column<=3;++column)
        live->table->horizontalHeader()->setSectionResizeMode(column,QHeaderView::Stretch);
      controls->addWidget(live);
      layout->addWidget(body,1);
      lastRead={};
      lastSample={};
    }
    if (!id) return;
    const auto data=cache.value(id);
    const auto now=QDateTime::currentDateTime();
    timestamp->setText(FscText::tr("Resources")+" · "+stamp(data.measured,now)+"\n"+
                       FscText::tr("Server load")+" · "+stamp(data.sampled,now));
    if (metrics->topLevelItemCount() && lastRead==data.measured && lastSample==data.sampled) return;
    lastRead=data.measured;
    lastSample=data.sampled;
    const auto v=values(data.lines);
    const auto na=FscText::tr("Not available");
    const auto &sample=data.latest;
    auto number=[&](double n,QString unit){return n<0?na:QString::number(n,'f',1)+unit;};
    int index=0;
    auto row=[&](QString key,QString value,QString reading,QStringList details) {
      auto *item=metrics->topLevelItem(index++);
      if (!item) item=new QTreeWidgetItem(metrics);
      item->setText(0,key);
      item->setText(1,value);
      item->setToolTip(1,Qt::convertFromPlainText(value));
      item->setText(2,reading);
      auto expanded=item->isExpanded();
      qDeleteAll(item->takeChildren());
      for (const auto &detail:details) {
        auto *child=new QTreeWidgetItem(item,{detail});
        child->setFirstColumnSpanned(true);
        child->setToolTip(0,Qt::convertFromPlainText(detail));
      }
      item->setExpanded(expanded);
    };
    const auto os=FscText::tr("Operating system");
    const auto uptime=FscText::tr("Uptime");
    row(os,v.os,{}, {current.address+" · "+v.os});
    auto size=[&](qint64 kib) {
      return kib<0 || kib>std::numeric_limits<qint64>::max()/1024?na:QLocale().formattedDataSize(kib*1024,1);
    };
    auto duration=v.uptime;
    if (v.seconds>=3600) duration=QString::number(v.seconds/3600)+" h "+QString::number(v.seconds/60%60)+" min";
    row(uptime,duration,{}, {stamp(data.measured,now)+" · "+v.uptime});
    row("CPU",v.cpu==na?na:FscText::tr("CPUs: %1").arg(v.cpu),number(sample.cpu," %"),
        {FscText::tr("Load")+" (1 min) · "+number(sample.load,{})});
    row("RAM",size(v.memory),number(sample.memory," %"), {v.ram+" · "+number(sample.memory," %")+" · "+stamp(data.sampled,now)});
    row(FscText::tr("File systems"),v.total<0?na:FscText::tr("%1 free of %2").arg(size(v.free),size(v.total)),{},v.disks.isEmpty()?QStringList{na}:v.disks);
  }
protected:
  void showEvent(QShowEvent *e) override {QDialog::showEvent(e);timer.start();sync();}
  void hideEvent(QHideEvent *e) override {timer.stop();if (live) live->halt();QDialog::hideEvent(e);}
};
}
