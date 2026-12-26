#pragma once
#include <functional>
#include <QObject>
#ifdef Q_OS_LINUX
#include <QDBusConnection>
class ScreenLock : public QObject {
  Q_OBJECT
public:
  std::function<void()> notify;
  void watch() {
    auto bus=QDBusConnection::sessionBus();
    for (auto name:{"org.freedesktop.ScreenSaver","org.gnome.ScreenSaver","org.cinnamon.ScreenSaver","org.mate.ScreenSaver"})
      bus.connect({}, {}, name, "ActiveChanged",this,SLOT(active(bool)));
  }
public slots:
  void active(bool on) { if (on) locked(); }
  void locked() { notify(); }
};
#elif defined(Q_OS_MACOS)
void watchScreenLock(QObject *owner,std::function<void()> notify);
#endif
