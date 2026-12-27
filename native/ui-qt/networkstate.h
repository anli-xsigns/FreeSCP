#pragma once
#include <QNetworkInformation>
#include <QDateTime>
#include <QElapsedTimer>
#include <QTimer>
#include <functional>

namespace connectivity {
// A path change is a reason to wait for the network to settle, never a
// reason to replay a command or restart a worker. Existing sockets can drain.
class Monitor final:public QObject {
  QTimer poll,settle;
  QElapsedTimer changed;
  qint64 last=0;
  bool offline=false,locked=false;
  void notify() {
    if (onChange) onChange();
  }
public:
  std::function<void()> onChange;
  bool waiting() const {return offline || settle.isActive();}
  bool recent() const {return waiting() || (changed.isValid() && changed.elapsed()<60000);}
  void update(bool disconnected) {
    offline=disconnected;
    changed.start();
    if (offline) settle.stop();
    else settle.start(1800);
    notify();
  }
  void sample(qint64 now,bool credentialsLocked) {
    const auto gap=now-last;
    if (last && (gap>10000 || gap<0)) update(offline);
    last=now;
    if (locked!=credentialsLocked) {locked=credentialsLocked;notify();}
  }
  void start(bool system) {
    settle.setSingleShot(true);
    connect(&settle,&QTimer::timeout,this,[this]{changed.start();notify();});
    if (!system) return;
#if QT_VERSION >= QT_VERSION_CHECK(6,3,0)
    QNetworkInformation::loadDefaultBackend();
#else
    QNetworkInformation::load(QNetworkInformation::Feature::Reachability);
#endif
    if (auto *info=QNetworkInformation::instance()) {
      auto event=[this,info]{
        update(info->reachability()==QNetworkInformation::Reachability::Disconnected ||
               info->isBehindCaptivePortal());
      };
      connect(info,&QNetworkInformation::reachabilityChanged,this,event);
#if QT_VERSION >= QT_VERSION_CHECK(6,3,0)
      connect(info,&QNetworkInformation::transportMediumChanged,this,event);
#endif
      connect(info,&QNetworkInformation::isBehindCaptivePortalChanged,this,event);
      if (info->reachability()==QNetworkInformation::Reachability::Disconnected ||
          info->isBehindCaptivePortal()) event();
    }
    connect(&poll,&QTimer::timeout,this,[this]{sample(QDateTime::currentMSecsSinceEpoch(),engine::credentialsLocked);});
    poll.start(1000);
  }
};
}
