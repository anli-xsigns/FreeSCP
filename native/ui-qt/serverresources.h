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

namespace serverResources {
using Lines=std::vector<std::string>;
inline QString summary(const Lines &lines) {
  const auto na=FscText::tr("Not available");
  QString os=na,uptime=na,cpu=na,ram=na;
  QStringList disks;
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
      if (ok && seconds>=0 && seconds<1e12) uptime=QString::number(qint64(seconds))+" s";
    }
    if (!ok || number<0) continue;
    if (key=="CPU" && number>0) cpu=QString::number(number);
    if (key=="RAM") ram=QString::number(number)+" KiB";
    if (key=="FS" && fields.size()>=3) {
      const auto free=fields[1].toLongLong(&ok);
      if (ok && free>=0) disks<<fields.mid(2).join(" ")+" · "+
        FscText::tr("%1 KiB total · %2 KiB free").arg(number).arg(free);
    }
  }
  return FscText::tr("Operating system: %1\nUptime: %2\nCPUs: %3\nRAM: %4\nFile systems:\n%5")
    .arg(os,uptime,cpu,ram,disks.isEmpty()?na:disks.join("\n"));
}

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
