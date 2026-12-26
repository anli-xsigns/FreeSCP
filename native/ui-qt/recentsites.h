#pragma once
#include <QDateTime>
#include <QSettings>
#include <QStringList>

namespace recentSites {
inline QStringList ids() { return QSettings().value("menu/recentIds").toStringList(); }
inline void store(const QStringList &list) {
  QSettings s;
  for (const auto &id:ids())
    if (!list.contains(id)) s.remove("menu/recentTime/"+id);
  if (list.isEmpty()) s.remove("menu/recentIds");
  else s.setValue("menu/recentIds",list);
}
inline void remember(const QString &id) {
  if (id.isEmpty() || id.contains('/')) return;
  auto list=ids();
  list.removeAll(id);
  list.prepend(id);
  store(list.mid(0,10));
  QSettings().setValue("menu/recentTime/"+id,QDateTime::currentMSecsSinceEpoch());
}
inline void forget(const QString &id) {
  auto list=ids();
  if (list.removeAll(id)) store(list);
}
}
