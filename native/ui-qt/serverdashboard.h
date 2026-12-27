#pragma once
#include "serverresources.h"
#include "logindialog.h"
#include <QTreeWidget>
#include <QDialog>
#include <QSettings>
#include "dashboardlayout.h"
#include <atomic>
#include <QJsonDocument>
#include <QJsonArray>
#include <QJsonObject>

namespace serverResources {
// The worker captures no widgets. Cancellation invalidates even a completed
// but uncollected reply, and is checked before login, command and each line.
struct Read {
  std::shared_ptr<std::atomic_bool> stop=std::make_shared<std::atomic_bool>(false);
  std::future<Lines> pending;
  QDateTime requested=QDateTime::currentDateTime();
  ~Read() {*stop=true;}
  bool done() const {
    return !pending.valid() || pending.wait_for(std::chrono::seconds(0))==std::future_status::ready;
  }
  Lines take() {
    if (*stop || !pending.valid()) return {};
    try {return pending.get();} catch (...) {return {};}
  }
  void start(engine::ResourceProbe probe) {
    if (!probe) return;
    auto work=std::make_shared<std::packaged_task<Lines()>>(std::move(probe));
    pending=work->get_future();
    QThreadPool::globalInstance()->start([work]{(*work)();});
  }
};
class PanelSummary final:public QWidget {
  std::shared_ptr<Read> task;
  QTimer poll;
public:
  QLabel *value=new QLabel(FscText::tr("No measurement yet"));
  QPushButton *refresh=new QPushButton(FscText::tr("Refresh"));
  PanelSummary(int session,QString key) {
    setObjectName("summary-"+key);
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(0,0,0,0);
    row->addWidget(value,1);
    row->addWidget(refresh);
    refresh->setAutoDefault(false);
    connect(refresh,&QPushButton::clicked,this,[this,key,session]{
      if (!isVisible() || task || engine::activeSessionId()!=session || engine::credentialsLocked) return;
      auto view=key=="services"?engine::ResourceView::Services:key=="processes"?engine::ResourceView::Processes:
                key=="containers"?engine::ResourceView::Containers:key=="mounts"?engine::ResourceView::Mounts:engine::ResourceView::CronCount;
      task=std::make_shared<Read>();
      task->start(engine::readServer(session,view,[flag=task->stop]{return flag->load();}));
      value->setText(FscText::tr("Refreshing…"));
      refresh->setEnabled(false);
      poll.start(150);
    });
    connect(&poll,&QTimer::timeout,this,[this,key]{
      if (!task || !task->done()) return;
      auto lines=task->take();
      task.reset();
      poll.stop();
      refresh->setEnabled(true);
      int count=-1;
      if (!lines.empty()) {
        if (key=="cron" && lines.size()==1) {
          bool ok=false;
          count=QString::fromStdString(lines.front()).toInt(&ok);
          if (!ok) count=-1;
        } else if (key=="mounts") {
          QByteArray json;
          for (const auto &line:lines) {
            if (line=="FSC_MOUNTS") {
              const QJsonValue rows=QJsonDocument::fromJson(json).object()["filesystems"];
              if (rows.isArray()) count=rows.toArray().size();
              break;
            }
            json+=QByteArray::fromStdString(line);
          }
        } else if (key=="services") {
          auto end=std::find(lines.begin(),lines.end(),"FSC_UNITS");
          if (end!=lines.end()) count=int(end-lines.begin());
        } else if (lines.back()==(key=="processes"?"FSC_OK":"FSC_END")) count=int(lines.size())-1;
      }
      value->setText(count<0?FscText::tr("Not available"):FscText::tr("Entries: %1").arg(count)+" · "+QTime::currentTime().toString("HH:mm:ss"));
    });
  }
  void hideEvent(QHideEvent *event) override {
    if (task) {
      task.reset();
      poll.stop();
      refresh->setEnabled(true);
      value->setText(FscText::tr("Stopped"));
    }
    QWidget::hideEvent(event);
  }
};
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
  QScrollArea *scroll=new QScrollArea;
  QPushButton *customize=new QPushButton(FscText::tr("Customize dashboard"));
  QHash<int,QStringList> temporary;
  QStringList panels;
  void arrange() {
    if (!body) return;
    auto *stack=static_cast<QVBoxLayout*>(body->layout());
    for (auto key:panelIds()) {
      auto *box=body->findChild<QGroupBox*>("section-"+key);
      stack->removeWidget(box);
      box->hide();
    }
    for (auto key:panels) {
      auto *box=body->findChild<QGroupBox*>("section-"+key);
      stack->addWidget(box);
      box->show();
    }
    if (!panels.contains("load")) live->halt();
    metrics->setColumnHidden(2,!panels.contains("load"));
    timestamp->setVisible(panels.contains("load") || panels.contains("system"));
  }
  QDateTime lastRead,lastSample;
  int id=-1;
public:
  std::function<void(QString)> details;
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
    layout->addWidget(customize);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    layout->addWidget(scroll,1);
    metrics->setParent(this);
    metrics->hide();
    connect(customize,&QPushButton::clicked,this,[this] {
      auto current=target();
      if (!id || id!=current.id) return;
      LayoutEditor editor(this,current.site,panels);
      if (editor.exec()!=QDialog::Accepted || id!=current.id) return;
      if (current.site.isEmpty()) temporary[id]=editor.reset?profileLayout({}):editor.selection();
      panels=current.site.isEmpty()?temporary[id]:profileLayout(current.site);
      arrange();
      sync();
    });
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
        live->halt();
        metrics->setParent(this);
        scroll->takeWidget();
        body->deleteLater();
        body=nullptr;
        page=nullptr;
        live=nullptr;
      }
      metrics->clear();
      metrics->hide();
      customize->setEnabled(id>0);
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

      live=new Series(id);
      live->layout()->setContentsMargins(0,0,0,0);
      live->start->setText(FscText::tr("Start live"));
      live->seconds->setAccessibleName(FscText::tr("Refresh interval"));
      live->table->setAccessibleName(FscText::tr("Server load"));
      live->table->setMinimumHeight(92);
      for (int column=1;column<=3;++column)
        live->table->horizontalHeader()->setSectionResizeMode(column,QHeaderView::Stretch);
      controls->setAlignment(Qt::AlignTop);
      panels=current.site.isEmpty()?temporary.value(id,profileLayout({})):profileLayout(current.site);
      for (auto key:panelIds()) {
        auto *box=new QGroupBox(panelLabel(key),body);
        box->setObjectName("section-"+key);
        auto *inside=new QVBoxLayout(box);
        if (key=="system") {
          inside->addWidget(metrics);
          metrics->show();
          inside->addWidget(page);
        } else if (key=="load") inside->addWidget(live);
        else {
          auto *open=new QPushButton(FscText::tr("Open"));
          open->setAutoDefault(false);
          auto *row=new QHBoxLayout;
          row->addWidget(new PanelSummary(id,key),1);
          row->addWidget(open);
          inside->addLayout(row);
          connect(open,&QPushButton::clicked,box,[this,key,session=id]{
            if (session==id && session==target().id && panels.contains(key) && details) details(key);
          });
        }
      }
      scroll->setWidget(body);
      arrange();
      lastRead={};
      lastSample={};
    }
    if (!id) return;
    const auto data=cache.value(id);
    const auto now=QDateTime::currentDateTime();
    QStringList dates;
    if (panels.contains("system")) dates<<FscText::tr("Resources")+" · "+stamp(data.measured,now);
    if (panels.contains("load")) dates<<FscText::tr("Server load")+" · "+stamp(data.sampled,now);
    timestamp->setText(dates.join("\n"));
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
