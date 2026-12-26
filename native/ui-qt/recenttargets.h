#pragma once
#include <QSettings>
#include <QVariantList>

namespace recentTargets {
inline bool enabled() { return QSettings().value("visited/record",true).toBool(); }
inline QVariantList list() { return QSettings().value("visited/targets").toList(); }
inline void clear() { QSettings().remove("visited/targets"); }
inline void forget(const QVariant &item) {
  auto items=list();
  items.removeAll(item);
  QSettings().setValue("visited/targets",items);
}
inline void add(QString scope,QString path,bool file) {
  if (scope.isEmpty() || !path.startsWith('/') || !enabled()) return;
  const QVariant row=QStringList{scope,path,file?"file":"folder"};
  auto items=list();
  if (!items.isEmpty() && items.first()==row) return;
  items.removeAll(row);
  items.prepend(row);
  while (items.size()>30) items.removeLast();
  QSettings().setValue("visited/targets",items);
}
}
