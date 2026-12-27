#pragma once
#include "translations.h"
#include <QComboBox>
#include <QDialog>
#include <QElapsedTimer>
#include <QLabel>
#include <QMap>
#include <QPainter>
#include <QPainterPath>
#include <QTimer>
#include <QVBoxLayout>
#include <array>

namespace transfer {
class Statistics {
  struct JobSample {
    int session,direction;
    qint64 last;
    bool retry,paused;
  };
  QHash<quint64,JobSample> active;
public:
  static constexpr int seconds=120;
  enum State { Observed=1, Paused=2, Disconnected=4 };
  struct Point {
    qint64 bytes=0,retry=0,completed=0;
    int flags=0;
    void add(const Point &p) {
      bytes+=p.bytes;
      retry+=p.retry;
      completed+=p.completed;
      flags|=p.flags;
    }
  };
  using Pair=std::array<Point,2>;
  struct View {
    QList<Pair> samples;
    Pair total{};
    int missing=0;
  };
private:
  QMap<qint64,QMap<int,Pair>> series;
  void expire(qint64 now) {
    while (!series.isEmpty() && series.firstKey()<now-seconds) series.erase(series.begin());
  }
public:
  void start(quint64 id,int session,bool upload,bool retry,qint64 now) {
    expire(now);
    active.insert(id,{session,upload?0:1,0,retry,false});
    series[now][session][upload?0:1].flags|=Observed;
  }
  void update(quint64 id,qint64 bytes,qint64 now) {
    auto it=active.find(id);
    if (it==active.end()) return;
    expire(now);
    auto &sample=series[now][it->session][it->direction];
    sample.flags|=Observed;
    const auto delta=qMax<qint64>(0,bytes-it->last);
    it->last+=delta;
    sample.bytes+=delta;
    if (it->retry) sample.retry+=delta;
  }
  void pause(quint64 id,bool on,qint64 now) {
    auto it=active.find(id);
    if (it==active.end()) return;
    it->paused=on;
    if (on) series[now][it->session][it->direction].flags|=Paused;
  }
  void tick(qint64 now) {
    expire(now);
    for (auto it=active.cbegin();it!=active.cend();++it)
      if (it->paused) series[now][it->session][it->direction].flags|=Paused;
  }
  void finish(quint64 id,qint64 payload,bool lost,qint64 now) {
    if (!active.contains(id)) return;
    expire(now);
    auto job=active.take(id);
    auto &point=series[now][job.session][job.direction];
    point.flags|=lost?Disconnected:Observed;
    if (payload>=0) point.completed+=payload;
  }
  QList<int> sessions() const {
    QMap<int,bool> keys;
    for (const auto &bucket:series)
      for (int key:bucket.keys()) keys.insert(key,true);
    return keys.keys();
  }
  View view(int session,qint64 now) const {
    View result;
    // Display only full seconds. Empty buckets are gaps, never interpolated.
    for (auto t=now-seconds;t<now;++t) {
      Pair row{};
      const auto bucket=series.constFind(t);
      if (bucket!=series.cend()) {
        for (auto it=bucket->cbegin();it!=bucket->cend();++it)
          if (!session || session==it.key())
            for (int i=0;i<2;++i) row[i].add(it.value()[i]);
      }
      if (!row[0].flags && !row[1].flags) {
        if (result.samples.empty()) continue;
        ++result.missing;
      }
      for (int i=0;i<2;++i) result.total[i].add(row[i]);
      result.samples.append(row);
    }
    return result;
  }
};

class RateGraph final: public QWidget {
public:
  using QWidget::QWidget;
  Statistics::View data;
  void paintEvent(QPaintEvent *) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const auto area=rect().adjusted(76,14,-18,-28);
    qint64 peak=1;
    for (const auto &row:data.samples)
      for (const auto &sample:row) peak=qMax(peak,sample.bytes);
    const double unit=1048576.;
    for (int i=0;i<=4;++i) {
      const int y=area.bottom()-i*area.height()/4;
      painter.setPen(palette().mid().color());
      painter.drawLine(area.left(),y,area.right(),y);
      painter.setPen(palette().text().color());
      painter.drawText(0,y+4,QString::number(peak*i/(4*unit),'f',2));
    }
    painter.drawText(area.left(),height()-6,QString("−%1 s").arg(data.samples.size()));
    painter.drawText(area.right()-22,height()-6,"0 s");
    for (int i=0;i<2;++i) {
      const auto color=i?palette().text().color():palette().highlight().color();
      QPainterPath path;
      bool connected=false;
      for (int k=0;k<data.samples.size();++k) {
        const auto &s=data.samples[k][i];
        if (!(s.flags&Statistics::Observed)) {connected=false;continue;}
        QPointF point(area.left()+area.width()*(k+1.)/data.samples.size(),
                      area.bottom()-area.height()*double(s.bytes)/peak);
        if (connected) path.lineTo(point);
        else path.moveTo(point);
        painter.setPen(QPen(color,3));
        painter.drawPoint(point);
        connected=!(s.flags&(Statistics::Disconnected|Statistics::Paused));
      }
      painter.setPen(QPen(color,2,i?Qt::DashLine:Qt::SolidLine));
      painter.drawPath(path);
    }
  }
};
inline void showStats(QWidget *parent,Statistics &stats,const QElapsedTimer &clock) {
  auto *dialog=new QDialog(parent);
  dialog->setAttribute(Qt::WA_DeleteOnClose);
  dialog->setWindowTitle(FscText::tr("Transfer statistics"));
  auto *layout=new QVBoxLayout(dialog);
  auto *filter=new QComboBox;
  filter->setObjectName("statsSession");
  filter->setAccessibleName(FscText::tr("Connection"));
  filter->addItem(FscText::tr("All connections"),0);
  layout->addWidget(filter);
  auto *graph=new RateGraph;
  graph->setMinimumSize(420,170);
  layout->addWidget(graph,1);
  auto *legend=new QLabel;
  legend->setObjectName("statsLegend");
  legend->setWordWrap(true);
  legend->setTextFormat(Qt::PlainText);
  layout->addWidget(legend);
  auto draw=[=,&stats,&clock] {
    const auto now=clock.elapsed()/1000;
    const auto ids=stats.sessions();
    QSignalBlocker block(filter);
    for (int i=filter->count()-1;i>0;--i)
      if (!ids.contains(filter->itemData(i).toInt())) filter->removeItem(i);
    for (int id:ids) if (filter->findData(id)<0) filter->addItem(FscText::tr("Session %1").arg(id),id);
    graph->data=stats.view(filter->currentData().toInt(),now);
    const auto &data=graph->data;
    QStringList lines;
    lines<<FscText::tr("Last %1 s · Missing samples: %2").arg(data.samples.size()).arg(data.missing);
    auto mib=[](double n){return QString::number(n/1048576.,'g',6);};
    for (int i=0;i<2;++i) {
      const auto &sum=data.total[i];
      auto label=i?FscText::tr("Download (dashed)"):FscText::tr("Upload (solid)");
      const auto last=data.samples.empty()?Statistics::Point{}:data.samples.last()[i];
      if (sum.flags&Statistics::Paused) label+=" · "+FscText::tr("Paused");
      if (sum.flags&Statistics::Disconnected) label+=" · "+FscText::tr("Disconnected");
      lines<<label+" · "+FscText::tr("Now %1 MiB/s · Average %2 MiB/s · Traffic %3 MiB · Retries %4 MiB · Completed %5 MiB")
        .arg((last.flags&Statistics::Observed)?mib(last.bytes):"—",
             data.samples.empty()?"—":mib(double(sum.bytes)/data.samples.size()),
             mib(sum.bytes),mib(sum.retry),mib(sum.completed));
    }
    legend->setText(lines.join("\n"));
    graph->setAccessibleName(legend->text());
    graph->update();
  };
  auto *timer=new QTimer(dialog);
  QObject::connect(timer,&QTimer::timeout,dialog,draw);
  QObject::connect(filter,&QComboBox::currentIndexChanged,dialog,draw);
  draw();
  timer->start(1000);
  dialog->resize(740,390);
  dialog->show();
}
}
