#pragma once
#include "enginebridge.h"
#include "translations.h"
#include <QDateTime>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QThreadPool>
#include <QTimer>
#include <QVBoxLayout>
#include <future>
#include <QTableWidget>
#include <QSpinBox>
#include <QHeaderView>
#include <cmath>

namespace serverResources {
using Lines=std::vector<std::string>;
struct Values {
  QString os,uptime,cpu,ram;
  QStringList disks;
  qint64 seconds=-1,memory=-1,free=-1,total=-1;
};
inline Values values(const Lines &lines) {
  const auto na=FscText::tr("Not available");
  QString os=na,uptime=na,cpu=na,ram=na;
  QStringList disks;
  Values result;
  for (const auto &raw:lines) {
    auto line=QString::fromStdString(raw).trimmed();
    auto fields=line.split(' ',Qt::SkipEmptyParts);
    if (fields.size()<2) continue;
    const auto key=fields.takeFirst();
    bool ok=false;
    const auto number=fields.first().toLongLong(&ok);
    if (key=="OS") os=fields.join(" ");
    if (key=="UP") {
      const auto seconds=fields.first().toDouble(&ok);
      if (ok && seconds>=0 && seconds<1e12) {
        result.seconds=qint64(seconds);
        uptime=QString::number(result.seconds)+" s";
      }
    }
    if (!ok || number<0) continue;
    if (key=="CPU" && number>0) cpu=QString::number(number);
    if (key=="RAM") {result.memory=number; ram=QString::number(number)+" KiB";}
    if (key=="FS" && fields.size()>=3) {
      const auto free=fields[1].toLongLong(&ok);
      if (ok && free>=0 && disks.isEmpty()) {result.free=free;result.total=number;}
      if (ok && free>=0) disks<<fields.mid(2).join(" ")+" · "+
        FscText::tr("%1 KiB total · %2 KiB free").arg(number).arg(free);
    }
  }
  result.os=os; result.uptime=uptime; result.cpu=cpu; result.ram=ram; result.disks=disks;
  return result;
}
inline QString summary(const Lines &lines) {
  const auto v=values(lines);
  const auto na=FscText::tr("Not available");
  return FscText::tr("Operating system: %1\nUptime: %2\nCPUs: %3\nRAM: %4\nFile systems:\n%5")
    .arg(v.os,v.uptime,v.cpu,v.ram,v.disks.isEmpty()?na:v.disks.join("\n"));
}

struct Sample {
  qint64 ticks=-1,idle=-1;
  double cpu=-1,memory=-1,load=-1;
};
inline Sample parse(const Lines &lines,const Sample &prior) {
  Sample next;
  for (const auto &line:lines) {
    const auto parts=QString::fromStdString(line).simplified().split(' ');
    if (parts.size()<2) continue;
    bool ok=false;
    if (parts[0]=="LOAD") {
      const double value=parts[1].toDouble(&ok);
      if (ok && std::isfinite(value) && value>=0) next.load=value;
      continue;
    }
    if (parts.size()!=3) continue;
    const auto total=parts[1].toLongLong(&ok);
    if (!ok || total<=0) continue;
    const auto available=parts[2].toLongLong(&ok);
    if (!ok || available<0 || available>total) continue;
    if (parts[0]=="MEM") next.memory=100.0*(total-available)/total;
    if (parts[0]=="TICKS") {
      next.ticks=total;
      next.idle=available;
      if (prior.ticks>=0 && total>prior.ticks && available>=prior.idle && available-prior.idle<=total-prior.ticks)
        next.cpu=100.0*(1.0-double(available-prior.idle)/(total-prior.ticks));
    }
  }
  return next;
}

// GUI thread only. Never key measurements by mutable tab index or host name.
struct Snapshot {
  Lines lines;
  Sample latest;
  QDateTime measured,sampled;
};
inline QMap<int,Snapshot> cache;
inline Snapshot &remember(int id) {
  if (!cache.contains(id) && cache.size()>=64) cache.erase(cache.begin());
  return cache[id];
}
class Series final: public QWidget {
  QTimer timer,poll;
  std::future<Lines> response;
  Sample prior;
  int session;
  bool ignore=false;
  QDateTime requested;
public:
  static constexpr int capacity=120;
  QTableWidget *table=new QTableWidget(0,4);
  QPushButton *start=new QPushButton(FscText::tr("Start"));
  QPushButton *pause=new QPushButton(FscText::tr("Pause"));
  QPushButton *stop=new QPushButton(FscText::tr("Stop"));
  QSpinBox *seconds=new QSpinBox;
  std::function<bool()> connected;
  std::function<engine::ResourceProbe()> factory;
  std::function<QDateTime()> clock=[]{return QDateTime::currentDateTime();};
  void record(const Lines &lines,const QDateTime &time) {
    prior=parse(lines,prior);
    auto &stored=remember(session);
    stored.latest=prior;
    stored.sampled=time;
    auto number=[](double v){return v<0?QString("—"):QString::number(v,'f',2);};
    if (table->rowCount()==capacity) table->removeRow(0);
    const int row=table->rowCount();
    table->insertRow(row);
    const QStringList cells{time.toString(Qt::ISODate),number(prior.cpu),number(prior.memory),number(prior.load)};
    for (int i=0;i<4;++i) table->setItem(row,i,new QTableWidgetItem(cells[i]));
    table->scrollToBottom();
  }
  void halt() {
    timer.stop();
    ignore=true;
    prior={};
    start->setEnabled(true);
    pause->setEnabled(false);
    stop->setEnabled(false);
    pause->setText(FscText::tr("Pause"));
  }
  void sample() {
    if (!timer.isActive()) return;
    if (!connected()) {halt();return;}
    if (poll.isActive()) {if (!ignore) record({},requested); ignore=true; record({},clock());return;}
    auto probe=factory();
    requested=clock();
    if (!probe) {record({},requested);return;}
    auto job=std::make_shared<std::packaged_task<Lines()>>(std::move(probe));
    response=job->get_future();
    ignore=false;
    QThreadPool::globalInstance()->start([job]{(*job)();});
    poll.start(50);
  }
  Series(int id):session(id) {
    auto *layout=new QVBoxLayout(this);
    auto *row=new QHBoxLayout;
    seconds->setRange(2,600);
    seconds->setSuffix(" s");
    seconds->setValue(15);
    row->addWidget(seconds);
    row->addWidget(start);
    row->addWidget(pause);
    row->addWidget(stop);
    layout->addLayout(row);
    auto *caption=new QLabel(FscText::tr("Last 120 samples · CPU and RAM in percent · 1-minute load average"));
    caption->setWordWrap(true);
    layout->addWidget(caption);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setHorizontalHeaderLabels({FscText::tr("Time"),"CPU %","RAM %",FscText::tr("Load")});
    table->horizontalHeader()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    layout->addWidget(table);
    connected=[id]{return !engine::credentialsLocked && id==engine::activeSessionId() && engine::remoteConnected();};
    factory=[id]{return engine::resourceProbe(id,true);};
    halt();
    QObject::connect(start,&QPushButton::clicked,this,[this]{
      table->setRowCount(0);
      start->setEnabled(false);
      pause->setEnabled(true);
      stop->setEnabled(true);
      timer.start(seconds->value()*1000);
      sample();
    });
    QObject::connect(pause,&QPushButton::clicked,this,[this]{
      if (timer.isActive()) {
        timer.stop();
        prior={};
        ignore=true;
        pause->setText(FscText::tr("Resume"));
      } else {
        pause->setText(FscText::tr("Pause"));
        timer.start(seconds->value()*1000);
        sample();
      }
    });
    QObject::connect(stop,&QPushButton::clicked,this,[this]{halt();});
    QObject::connect(seconds,&QSpinBox::valueChanged,this,[this](int n){timer.setInterval(n*1000);});
    QObject::connect(&timer,&QTimer::timeout,this,[this]{sample();});
    QObject::connect(&poll,&QTimer::timeout,this,[this] {
      if (!connected()) halt();
      if (response.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
      poll.stop();
      Lines lines;
      try {lines=response.get();} catch (...) {}
      if (!ignore && timer.isActive()) record(lines,requested);
    });
  }
protected:
  void hideEvent(QHideEvent *event) override {halt();QWidget::hideEvent(event);}
};
class Page final: public QWidget {
  int session;
  QString target;
  QTimer poll;
  std::future<Lines> response;
  bool discard=false;
public:
  QPlainTextEdit *text=new QPlainTextEdit;
  QPushButton *refresh=new QPushButton(FscText::tr("Read server resources"));
  QPushButton *cancel=new QPushButton(FscText::tr("Cancel"));
  std::function<engine::ResourceProbe()> factory;
  std::function<bool()> current;
  Page(int id,const QString &name):session(id),target(name) {
    auto *layout=new QVBoxLayout(this);
    text->setReadOnly(true);
    text->setPlainText(name+"\n"+FscText::tr("Request read-only system information using a separate SSH shell."));
    layout->addWidget(text);
    layout->addWidget(refresh);
    layout->addWidget(cancel);
    cancel->setEnabled(false);
    factory=[this]{return engine::resourceProbe(session);};
    current=[this]{return !engine::credentialsLocked && session==engine::activeSessionId() && engine::remoteConnected();};
    QObject::connect(refresh,&QPushButton::clicked,this,[this]{request();});
    QObject::connect(cancel,&QPushButton::clicked,this,[this]{discard=true;cancel->setEnabled(false);});
    QObject::connect(&poll,&QTimer::timeout,this,[this]{
      if (!isVisible() || !current()) discard=true;
      if (response.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
      poll.stop();
      refresh->setEnabled(true);
      cancel->setEnabled(false);
      Lines lines;
      try {lines=response.get();} catch (...) {}
      if (!discard) showResult(lines);
    });
  }
  void showResult(const Lines &lines) {
    auto &stored=remember(session);
    stored.lines=lines;
    stored.measured=QDateTime::currentDateTime();
    text->setPlainText(target+" · "+QDateTime::currentDateTime().toString(Qt::ISODate)+"\n"+summary(lines));
  }
  void request() {
    if (poll.isActive() || !current()) return;
    auto probe=factory();
    if (!probe) {showResult({});return;}
    auto job=std::make_shared<std::packaged_task<Lines()>>(std::move(probe));
    response=job->get_future();
    discard=false;
    cancel->setEnabled(true);
    refresh->setEnabled(false);
    QThreadPool::globalInstance()->start([job]{(*job)();});
    poll.start(60);
  }
protected:
  void hideEvent(QHideEvent *e) override {discard=true;QWidget::hideEvent(e);}
};
}
