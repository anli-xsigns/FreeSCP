#pragma once
#include <QSettings>

namespace directoryPairs {
struct Pair { QString name, local, remote; };
inline QString key(const QString & scope) { return "directoryPairs/"+scope; }
inline QList<Pair> read(const QString & scope) {
  QList<Pair> result;
  if (scope.isEmpty()) return result;
  const auto rows = QSettings().value(key(scope)).toStringList();
  for (int i=0; i+2<rows.size(); i+=3) result.append(Pair{rows[i],rows[i+1],rows[i+2]});
  return result;
}
inline bool store(const QString & scope, QString old, const Pair & item) {
  if (scope.isEmpty()) return false;
  QStringList rows;
  bool found = old.isEmpty();
  for (const auto & p : read(scope)) {
    if (p.name==old) { found=true; continue; }
    if (p.name.compare(item.name,Qt::CaseInsensitive)==0) return false;
    rows << p.name << p.local << p.remote;
  }
  if (!found) return false;
  if (!item.name.isEmpty()) rows << item.name << item.local << item.remote;
  QSettings settings;
  settings.setValue(key(scope),rows);
  settings.sync();
  return settings.status()==QSettings::NoError;
}

}
