#pragma once
#include "translations.h"
#include <QSettings>
#include <QColor>
#include <QDir>

namespace fileMarks {
inline QString label(int id) {
  switch (id) {
    case 1: return FscText::tr("Red");
    case 2: return FscText::tr("Orange");
    case 3: return FscText::tr("Green");
    case 4: return FscText::tr("Blue");
    case 5: return FscText::tr("Purple");
    default: return FscText::tr("Remove color");
  }
}
inline QColor color(int id) {
  static const QColor colors[]={{},QColor("#ec4949"),QColor("#ed9b20"),QColor("#23b56b"),
                                QColor("#4098fb"),QColor("#ad68ed")};
  return colors[qBound(0,id,5)];
}
inline QString key(QString scope) { return "fileMarks/"+scope+"/paths"; }
inline QVariantMap read(const QString &scope) {
  return scope.isEmpty()?QVariantMap():QSettings().value(key(scope)).toMap();
}
inline void set(QString scope,QString dir,QStringList names,int id) {
  if (scope.isEmpty()) return;
  auto marks=read(scope);
  for (const auto &name:names) {
    const auto path=QDir(dir).filePath(name);
    if (id) marks.insert(path,id);
    else marks.remove(path);
  }
  QSettings().setValue(key(scope),marks);
}
// Only confirmed operations call this. A directory move includes marked children.
inline void relocate(QString scope,QString from,QString to={}) {
  if (scope.isEmpty() || from.isEmpty() || from==to) return;
  const auto original=read(scope);
  if (original.isEmpty()) return;
  auto marks=original;
  for (auto it=original.cbegin();it!=original.cend();++it)
    if (it.key()==from || it.key().startsWith(from+"/")) {
      marks.remove(it.key());
      if (!to.isEmpty()) marks.insert(to+it.key().mid(from.size()),it.value());
    }
  if (original!=marks) QSettings().setValue(key(scope),marks);
}
}
