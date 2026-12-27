#pragma once
#include <QApplication>
#include <QDialog>
#include <QMainWindow>
#include <QScreen>
#include <QTimer>

namespace displayLayout {
// QWidget geometry, frame margins and availableGeometry are all logical pixels.
inline QRect fit(QRect requested,QRect area,QMargins border={}) {
  auto usable=area.marginsRemoved(border);
  if (!usable.isValid()) usable=area;
  requested.setSize(requested.size().boundedTo(usable.size()));
  requested.moveLeft(qBound(usable.left(),requested.left(),usable.right()-requested.width()+1));
  requested.moveTop(qBound(usable.top(),requested.top(),usable.bottom()-requested.height()+1));
  return requested;
}
inline QRect choose(QRect requested,const QList<QRect> &areas,QRect fallback) {
  qint64 best=0;
  for (auto area:areas) {
    if (area.contains(requested.center())) return area;
    auto overlap=area.intersected(requested);
    qint64 size=overlap.isValid()?qint64(overlap.width())*overlap.height():0;
    if (size>best) {best=size;fallback=area;}
  }
  return fallback;
}
inline QRect available(QRect wanted) {
  QList<QRect> areas;
  for (auto *s:QGuiApplication::screens()) areas.append(s->availableGeometry());
  auto *main=QGuiApplication::primaryScreen();
  return choose(wanted,areas,main?main->availableGeometry():wanted);
}
inline void constrain(QWidget *w,QRect wanted,QRect area) {
  if (!wanted.isValid() || !area.isValid() || w->isFullScreen() || w->isMaximized() || w->isMinimized()) return;
  auto margins=w->geometry();
  auto outer=w->frameGeometry();
  QMargins border(qMax(0,margins.left()-outer.left()),qMax(0,margins.top()-outer.top()),
                  qMax(0,outer.right()-margins.right()),qMax(0,outer.bottom()-margins.bottom()));
  auto adjusted=fit(wanted,area,border);
  if (w->property("commanderWindow").toBool()) w->setMinimumWidth(qMin(960,area.width()-border.left()-border.right()));
  if (adjusted!=w->geometry()) w->setGeometry(adjusted);
}
inline void restore(QWidget *w,QRect rect) {
  if (rect.isValid()) constrain(w,rect,available(rect));
}
class Monitor final : public QObject {
  QTimer settle;
  void observe(QScreen *s) {
    auto update=[this]{settle.start();};
    connect(s,&QScreen::availableGeometryChanged,this,update);
    connect(s,&QScreen::geometryChanged,this,update);
    connect(s,&QScreen::logicalDotsPerInchChanged,this,update);
  }
  static void adjust(QWidget *w,bool opening) {
    auto wanted=w->geometry();
    auto area=available(wanted);
    if (auto *dialog=qobject_cast<QDialog*>(w)) {
      auto *owner=dialog->parentWidget();
      if (owner && opening) {
        auto parent=owner->window()->geometry();
        area=available(parent);
        if (!area.contains(wanted.center())) wanted.moveCenter(parent.center());
      }
    }
    constrain(w,wanted,area);
  }
  bool eventFilter(QObject *obj,QEvent *e) override {
    if (e->type()==QEvent::Show || e->type()==QEvent::ScreenChangeInternal) {
      auto *w=qobject_cast<QWidget*>(obj);
      if (w && w->isWindow() && (qobject_cast<QMainWindow*>(w) || qobject_cast<QDialog*>(w))) {
        const bool opening=e->type()==QEvent::Show;
        QTimer::singleShot(0,w,[w,opening]{if (w->isVisible()) adjust(w,opening);});
      }
    }
    return false;
  }
public:
  Monitor() {
    settle.setSingleShot(true);settle.setInterval(150);
    connect(&settle,&QTimer::timeout,this,[]{
      for (auto *w:QApplication::topLevelWidgets())
        if (w->isVisible() && (qobject_cast<QMainWindow*>(w) || qobject_cast<QDialog*>(w))) adjust(w,false);
    });
    for (auto *s:QGuiApplication::screens()) observe(s);
    connect(qApp,&QGuiApplication::screenRemoved,this,[this]{settle.start();});
    connect(qApp,&QGuiApplication::screenAdded,this,[this](QScreen *s){observe(s);settle.start();});
    qApp->installEventFilter(this);
  }
};
}
