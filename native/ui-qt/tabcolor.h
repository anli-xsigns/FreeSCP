#pragma once
#include "icons.h"
#include "translations.h"
#include <QComboBox>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <functional>

namespace tabColor {
struct Choice { const char * name; const char * value; };
inline constexpr Choice choices[] = {
  {QT_TRANSLATE_NOOP("FscText","No color"), ""}, {QT_TRANSLATE_NOOP("FscText","Red"), "#e64852"}, {QT_TRANSLATE_NOOP("FscText","Orange"), "#f18b2e"}, {QT_TRANSLATE_NOOP("FscText","Yellow"), "#efc52e"},
  {QT_TRANSLATE_NOOP("FscText","Green"), "#27b06f"}, {QT_TRANSLATE_NOOP("FscText","Teal"), "#13b8bf"}, {QT_TRANSLATE_NOOP("FscText","Blue"), "#3588ee"},
  {QT_TRANSLATE_NOOP("FscText","Purple"), "#9666ec"}, {QT_TRANSLATE_NOOP("FscText","Pink"), "#e05ba5"}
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
  QPixmap pix = icon.pixmap(QSize(32,32),2.0);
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
  menu->setTitle(mixed ? FscText::tr("Tab Color (mixed)") : FscText::tr("Tab Color"));
  for (const auto & c : choices) {
    auto * a = menu->addAction(swatch(c.value), FscText::tr(c.name), [choose, c] { choose(c.value); });
    a->setCheckable(true);
    a->setChecked(!mixed && current == c.value);
  }
}

inline constexpr Choice symbols[] = {
  {QT_TRANSLATE_NOOP("FscText","PC"), ""}, {QT_TRANSLATE_NOOP("FscText","Server"), "server"}, {QT_TRANSLATE_NOOP("FscText","Terminal"), "terminal"}, {QT_TRANSLATE_NOOP("FscText","Cloud"), "cloud"}
};

inline QString symbol(const QString & name)
{
  const auto key = QSettings().value("sites/" + name + "/symbol").toString();
  for (auto c : symbols) if (key == c.value) return key;
  return {};
}

inline QIcon icon(const QString & key, const QString & value, bool warning = false)
{
  if (key.isEmpty() && !warning) return computer(value);
  QPixmap pix(64, 64);
  pix.setDevicePixelRatio(2);
  pix.fill(Qt::transparent);
  QPainter p(&pix);
  p.scale(2,2);
  p.setRenderHint(QPainter::Antialiasing);
  p.setBrush(QColor(value.isEmpty() ? QString("#547da6") : value));
  p.setPen(QPen(QColor("#334255"), 0.7));
  if (key == "server") {
    for (int y : {2, 9}) {
      p.drawRoundedRect(QRectF(1, y, 14, 5), 1, 1);
      p.fillRect(QRectF(3, y + 1.5, 2, 2), Qt::white);
    }
  } else if (key == "terminal") {
    p.drawRoundedRect(QRectF(1, 2, 14, 12), 2, 2);
    p.setPen(QPen(Qt::white, 1.3));
    p.drawLine(4, 5, 7, 8);
    p.drawLine(7, 8, 4, 11);
    p.drawLine(8, 11, 12, 11);
  } else if (key == "cloud") {
    QPainterPath path;
    path.moveTo(4, 13);
    path.cubicTo(-1, 13, 0, 6, 4, 6);
    path.cubicTo(5, 1, 12, 1, 13, 7);
    path.cubicTo(17, 8, 16, 13, 12, 13);
    path.closeSubpath();
    p.drawPath(path);
  } else computer(value).paint(&p, QRect(0, 0, 16, 16));
  if (warning) {
    p.setBrush(QColor("#ffce34"));
    p.setPen(QPen(Qt::black, 0.7));
    p.drawPolygon(QPolygonF{{11, 5}, {16, 15.5}, {6, 15.5}});
    p.setPen(QPen(Qt::black, 1.4));
    p.drawLine(11, 9, 11, 12);
    p.drawPoint(11, 14);
  }
  p.end();
  QIcon result(pix);
  result.addPixmap(pix, QIcon::Selected);
  return result;
}

inline QIcon profileIcon(const QString & name)
{
  return icon(symbol(name), valid(QSettings().value("sites/" + name + "/tabColor").toString()));
}

inline QString saved(const QString & id, QString & key)
{
  if (id.isEmpty()) return {};
  QSettings s;
  s.beginGroup("sites");
  for (const auto & name : s.childGroups())
    if (s.value(name + "/siteId").toString() == id) {
      key = symbol(name);
      return valid(s.value(name + "/tabColor").toString());
    }
  return {};
}
}
