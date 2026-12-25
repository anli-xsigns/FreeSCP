#pragma once
#include "tabcolor.h"

namespace folderStyle {
inline constexpr tabColor::Choice symbols[] = {
  {QT_TRANSLATE_NOOP("FscText","Default Folder"), ""}, {QT_TRANSLATE_NOOP("FscText","Star"), "star"}, {QT_TRANSLATE_NOOP("FscText","Circle"), "circle"}, {QT_TRANSLATE_NOOP("FscText","Diamond"), "diamond"}
};

inline QIcon icon(const QString & value, const QString & symbol)
{
  if (value.isEmpty() && symbol.isEmpty()) return appIcon("folder");
  QPixmap pix(64, 64);
  pix.setDevicePixelRatio(2);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.scale(2,2);
  p.setRenderHint(QPainter::Antialiasing);
  p.setPen(QPen(QColor("#5b5550"), 0.6));
  p.setBrush(QColor(value.isEmpty() ? QString("#ecc25d") : value));
  p.drawPolygon(QPolygonF{{1,2},{6,2},{8,4},{15,4},{15,14},{1,14}});
  if (!symbol.isEmpty()) {
    p.setBrush(Qt::white);
    p.setPen(QPen(QColor("#303030"), 0.7));
    if (symbol == "circle") p.drawEllipse(QPointF(8,9), 3, 3);
    if (symbol == "diamond") p.drawPolygon(QPolygonF{{8,5},{12,9},{8,13},{4,9}});
    if (symbol == "star") p.drawPolygon(QPolygonF{{8,5},{9,8},{12,8},{10,10},{11,13},
                                                  {8,11},{5,13},{6,10},{4,8},{7,8}});
  }
  p.end();
  QIcon result(pix);
  result.addPixmap(pix, QIcon::Selected);
  return result;
}

inline QVariantMap read()
{
  return QSettings().value("folderStyles").toMap();
}

// Remap the original snapshot in one pass, including hidden subfolders.
inline void moveBranch(const QString & from, const QString & to, bool remove, bool promote = false)
{
  const auto old = read();
  auto result = old;
  for (const auto & path : old.keys())
    if (path == from || path.startsWith(from + "/")) result.remove(path);
  for (auto it = old.cbegin(); it != old.cend(); ++it) {
    if (it.key() != from && !it.key().startsWith(from + "/")) continue;
    if (!remove) result.insert(to + it.key().mid(from.size()), it.value());
    else if (promote && it.key() != from)
      result.insert(to + it.key().mid(from.size() + 1), it.value());
  }
  QSettings().setValue("folderStyles", result);
}
}
