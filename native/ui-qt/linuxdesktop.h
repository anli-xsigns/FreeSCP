#pragma once
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <functional>

class DesktopInbox final : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface","io.github.anli_xsigns.FreeSCP")
  const QString service="io.github.anli_xsigns.FreeSCP";
public:
  QList<QStringList> pending;
  std::function<void()> wake;

  // A timeout is ambiguous. Never deliver the same selection a second time.
  int start(const QStringList &paths) {
    auto bus=QDBusConnection::sessionBus();
    if (bus.isConnected() && bus.registerObject("/Files",this,QDBusConnection::ExportAllSlots)
        && !bus.registerService(service) && !paths.isEmpty()) {
      QDBusInterface existing(service,"/Files",service,bus);
      QDBusReply<bool> accepted=existing.call("Open",paths);
      return accepted.isValid() && accepted.value()?0:1;
    }
    return paths.isEmpty() || Open(paths)?-1:1;
  }
public slots:
  bool Open(QStringList paths) {
    if (paths.isEmpty() || paths.size()>4096 || pending.size()>=32) return false;
    for (const auto &path:paths)
      if (!QDir::isAbsolutePath(path) || path.contains(QChar::Null)) return false;
    paths.removeDuplicates();
    pending.append(paths);
    if (wake) wake();
    return true;
  }
};
