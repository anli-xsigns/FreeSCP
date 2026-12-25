#pragma once
#include "icons.h"
#include <QComboBox>
#include <QMenu>
#include <QPainter>
#include <QSettings>
#include <functional>

namespace tabColor {
struct Choice { const char * name; const char * value; };
inline constexpr Choice choices[] = {
  {"No color", ""}, {"Red", "#e64852"}, {"Orange", "#f18b2e"}, {"Yellow", "#efc52e"},
  {"Green", "#27b06f"}, {"Teal", "#13b8bf"}, {"Blue", "#3588ee"},
  {"Purple", "#9666ec"}, {"Pink", "#e05ba5"}
};

inline QString valid(const QString & value)
{
  for (const auto & c : choices) if (value == c.value) return value;
  return {};
}

inline QIcon swatch(const QString & value)
{
  if (value.isEmpty()) return {};
  QPixmap pix(32, 32);
  pix.setDevicePixelRatio(2);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.setPen(QColor("#707070"));
  p.setBrush(QColor(value));
  p.drawRoundedRect(QRectF(1, 1, 14, 14), 3, 3);
  return QIcon(pix);
}

inline QIcon computer(const QString & value)
{
  auto icon = appIcon("login");
  if (value.isEmpty()) return icon;
  QPixmap pix = icon.pixmap(32, 32);
  QPainter p(&pix);
  p.scale(pix.width() / (16.0 * pix.devicePixelRatio()), pix.height() / (16.0 * pix.devicePixelRatio()));
  p.fillRect(QRectF(2.4, 2.6, 11.2, 7.6), QColor(value));
  p.end();
  QIcon result(pix);
  result.addPixmap(pix, QIcon::Selected);
  return result;
}

inline void populate(QMenu * menu, const QString & current, bool mixed,
                     const std::function<void(QString)> & choose)
{
  menu->clear();
  menu->setTitle(mixed ? "Tab Color (mixed)" : "Tab Color");
  for (const auto & c : choices) {
    auto * a = menu->addAction(swatch(c.value), c.name, [choose, c] { choose(c.value); });
    a->setCheckable(true);
    a->setChecked(!mixed && current == c.value);
  }
}

inline QString saved(const QString & id)
{
  if (id.isEmpty()) return {};
  QSettings s;
  s.beginGroup("sites");
  for (const auto & name : s.childGroups())
    if (s.value(name + "/siteId").toString() == id)
      return valid(s.value(name + "/tabColor").toString());
  return {};
}
}
