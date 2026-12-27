#pragma once
#include "mounts.h"
#include "storagelimits.h"
#include <QListWidget>
#include <limits>

namespace serverResources {
class StorageComparison final:public QDialog {
  QTimer timer;
  std::function<QList<Source>()> sources;
  QHash<int,QListWidgetItem*> choices;
  QHash<int,QList<Mount>> data;
  QSet<int> failed;
  QSet<int> stale;
  void applyFilter() {
    auto limit=qint64(maxFree->value())*1024*1024;
    for (int i=0;i<table->topLevelItemCount();++i) {
      auto *row=table->topLevelItem(i);
      auto bytes=row->data(4,Qt::UserRole+1).toLongLong();
      row->setHidden((limit && (bytes<0 || bytes>limit)) ||
        (warnings->isChecked() && !row->data(5,Qt::UserRole).toBool()));
    }
  }
  void render() {
    auto *current=table->currentItem();
    auto id=current?current->data(0,Qt::UserRole).toInt():0;
    auto path=current?current->text(1):QString();
    table->setSortingEnabled(false);
    table->clear();
    QStringList sums;
    QSettings settings;
    settings.beginGroup("storage/thresholds");
    for (const auto &source:sources()) {
      if (!choices.contains(source.id) || choices[source.id]->checkState()!=Qt::Checked) continue;
      const auto list=data.value(source.id);
      const auto when=measured.value(source.id);
      const bool pending=jobs.contains(source.id),error=failed.contains(source.id) || !source.online;
      const auto time=when.isValid()?when.toLocalTime().toString("HH:mm:ss"):QString("—");
      const auto label=source.label+" · "+source.address;
      bool complete=!pending && !error && !list.empty() && !stale.contains(source.id);
      QHash<QString,qint64> limits;
      for (const auto &key:settings.allKeys()) {
        auto rule=settings.value(key).toMap();
        if (rule["target"].toString()!=source.storageKey || !rule["enabled"].toBool() ||
            rule["metric"].toInt()!=int(storage::Metric::Free)) continue;
        auto dir=rule["path"].toString();
        QString best;
        for (const auto &m:list) if (m.covers(dir) && m.path.size()>best.size()) best=m.path;
        if (!best.isEmpty()) limits[best]=qMax(limits.value(best),rule["limit"].toLongLong());
      }
      QHash<QString,Mount> seen;
      QSet<QString> paths;
      qint64 total=0;
      for (const auto &m:list.isEmpty()?QList<Mount>{Mount{}}:list) {
        auto *row=new NumericRow(table);
        row->setText(0,label);
        row->setData(0,Qt::UserRole,source.id);
        row->setText(1,m.path);
        row->setText(6,time);
        const bool valid=m.size>=0 && m.available>=0 && m.used>=0 && m.used<=m.size && m.available<=m.size-m.used;
        const bool usable=valid && !pending && !error && !stale.contains(source.id);
        const bool warning=usable && limits.contains(m.path) && m.available<=limits[m.path];
        const double percent=usable && m.size>0?100.0*m.used/m.size:-1;
        row->setText(2,Mount::space(usable?m.used:-1));
        row->setText(3,percent>=0?QString::number(percent,'f',1)+"%":"—");
        row->setText(4,Mount::space(usable?m.available:-1));
        row->setData(2,Qt::UserRole+1,usable?m.used:-1);
        row->setData(3,Qt::UserRole+1,percent);
        row->setData(4,Qt::UserRole+1,usable?m.available:-1);
        row->setData(5,Qt::UserRole,warning);
        row->setText(5,pending?FscText::tr("Refreshing…"):error?FscText::tr("Read failed"):
          stale.contains(source.id)?FscText::tr("Out of date"):!usable?FscText::tr("Unknown"):
          warning?FscText::tr("Low space"):limits.contains(m.path)?FscText::tr("OK"):FscText::tr("No threshold"));
        if (id==source.id && path==m.path) table->setCurrentItem(row);
        static const QRegularExpression device("^[0-9]+:[0-9]+$");
        if (!usable || !device.match(m.device).hasMatch() || m.type.isEmpty() || paths.contains(m.path)) complete=false;
        paths.insert(m.path);
        if (seen.contains(m.device)) {
          const auto prev=seen.value(m.device);
          if (m.size!=prev.size || m.used!=prev.used || m.available!=prev.available || m.type!=prev.type) complete=false;
        } else {
          seen.insert(m.device,m);
          if (usable && total<=std::numeric_limits<qint64>::max()-m.available) total+=m.available;
          else complete=false;
        }
      }
      sums<<label+" · "+(complete?Mount::space(total):FscText::tr("Incomplete or ambiguous"));
    }
    table->setSortingEnabled(true);
    applyFilter();
    totals->setText(sums.isEmpty()?FscText::tr("Refresh checked"):
       FscText::tr("Free per server before filtering")+" · "+sums.join("   |   "));
  }
public:
  QListWidget *servers=new QListWidget;
  QTreeWidget *table=new QTreeWidget;
  QLabel *totals=new QLabel;
  QPushButton *refresh=new QPushButton(FscText::tr("Refresh checked")),*open=new QPushButton(FscText::tr("Open"));
  QCheckBox *warnings=new QCheckBox(FscText::tr("Low space"));
  QSpinBox *maxFree=new QSpinBox;
  QHash<int,std::shared_ptr<Read>> jobs;
  QHash<int,QDateTime> measured;
  std::function<engine::ResourceProbe(int,const std::function<bool()> &)> factory=
    [](int id,const std::function<bool()> &cancel){return engine::readServer(id,engine::ResourceView::Mounts,cancel);};
  StorageComparison(QWidget *parent,std::function<QList<Source>()> fetch,std::function<bool(int,QString)> visit)
    :QDialog(parent),sources(fetch) {
    setWindowTitle(FscText::tr("Compare storage"));
    resize(960,520);
    auto *layout=new QVBoxLayout(this);
    servers->setMaximumHeight(105);
    servers->setAccessibleName(FscText::tr("Session"));
    layout->addWidget(servers);
    auto *controls=new QHBoxLayout;
    controls->addWidget(refresh);
    controls->addStretch();
    maxFree->setMaximum(2147483647);
    maxFree->setSuffix(" MiB");
    maxFree->setSpecialValueText(FscText::tr("All"));
    maxFree->setAccessibleName(FscText::tr("At most free"));
    controls->addWidget(new QLabel(maxFree->accessibleName()));
    controls->addWidget(maxFree);
    controls->addWidget(warnings);
    layout->addLayout(controls);
    table->setHeaderLabels({FscText::tr("Target"),FscText::tr("Mount point"),FscText::tr("Used"),"%",
        FscText::tr("Available"),FscText::tr("Status"),FscText::tr("Time")});
    table->setRootIsDecorated(false);
    table->setAlternatingRowColors(true);
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->sortByColumn(4,Qt::AscendingOrder);
    layout->addWidget(table);
    totals->setTextFormat(Qt::PlainText);
    totals->setWordWrap(true);
    layout->addWidget(totals);
    layout->addWidget(open);
    connect(warnings,&QCheckBox::toggled,this,[this]{applyFilter();});
    connect(maxFree,&QSpinBox::valueChanged,this,[this]{applyFilter();});
    connect(servers,&QListWidget::itemChanged,this,[this]{render();});
    connect(refresh,&QPushButton::clicked,this,[this]{
      if (engine::credentialsLocked) return;
      for (auto s:sources()) {
        if (!choices.contains(s.id) || choices[s.id]->checkState()!=Qt::Checked || jobs.contains(s.id) || !s.online) continue;
        auto work=std::make_shared<Read>();
        jobs[s.id]=work;
        work->start(factory(s.id,[flag=work->stop]{return flag->load();}));
      }
      render();
    });
    connect(open,&QPushButton::clicked,this,[this,visit]{
      auto *row=table->currentItem();
      if (!row || row->isHidden() || row->text(1).isEmpty()) return;
      if (!visit(row->data(0,Qt::UserRole).toInt(),row->text(1))) totals->setText(FscText::tr("Cannot open this mount point."));
    });
    connect(&timer,&QTimer::timeout,this,[this]{sync();});
  }
  void sync() {
    if (engine::credentialsLocked) {close();return;}
    bool changed=false;
    QSet<int> present;
    QSignalBlocker guard(servers);
    for (auto s:sources()) {
      present.insert(s.id);
      if (!choices.contains(s.id)) {
        auto *item=new QListWidgetItem(s.label+" · "+s.address,servers);
        item->setCheckState(Qt::Unchecked);
        choices[s.id]=item;
        changed=true;
      }
      if (!s.online) {
        jobs.remove(s.id);
        if (!failed.contains(s.id)) {failed.insert(s.id);changed=true;}
      }
      if (auto job=jobs.value(s.id);job && job->done()) {
        jobs.remove(s.id);
        auto list=mounts(job->take());
        if (list.isEmpty()) failed.insert(s.id);
        else {
          failed.remove(s.id);
          data[s.id]=list;
          measured[s.id]=job->requested;
        }
        changed=true;
      }
      if (measured.contains(s.id)) {
        auto age=measured[s.id].secsTo(QDateTime::currentDateTime());
        if (stale.contains(s.id)!=(age>120 || age<0)) {
          if (stale.contains(s.id)) stale.remove(s.id); else stale.insert(s.id);
          changed=true;
        }
      }
    }
    for (auto id:choices.keys()) if (!present.contains(id)) {
      delete choices.take(id);
      jobs.remove(id);data.remove(id);measured.remove(id);stale.remove(id);failed.remove(id);
      changed=true;
    }
    if (changed) render();
  }
  void showEvent(QShowEvent *e) override {QDialog::showEvent(e);sync();if (isVisible()) {render();timer.start(400);}}
  void hideEvent(QHideEvent *e) override {timer.stop();jobs.clear();QDialog::hideEvent(e);}
};
}
