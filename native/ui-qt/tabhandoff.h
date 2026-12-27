#pragma once
#include <QDrag>
#include <QDropEvent>
#include <QMimeData>
#include <QPointer>
#include <QTabBar>

// Local capability: the MIME object itself must be the one from this drag.
// No session identifier or connection information leaves the process.
class TabHandoff final : public QObject {
public:
  std::function<quint64(QTabBar*,int)> identify;
  std::function<bool(QTabBar*,quint64,QTabBar*,int)> move;
  QPointer<QTabBar> source;
  QPointer<QMimeData> payload;
  quint64 identity=0;
  bool dragging=false;
  void watch(QTabBar *bar) {
    bar->setAcceptDrops(true);
    bar->installEventFilter(this);
  }
  bool eventFilter(QObject *object,QEvent *event) override {
    auto *bar=static_cast<QTabBar*>(object);
    const auto type=event->type();
    if (type==QEvent::DragEnter || type==QEvent::DragMove || type==QEvent::Drop) {
      auto *drop=static_cast<QDropEvent*>(event);
      if (!payload || drop->mimeData()!=payload.data()) return false;
      if (!source || source==bar || !identity) {drop->ignore();return true;}
      int at=bar->tabAt(drop->position().toPoint());
      if (at<0) at=bar->count();
      else if (drop->position().x()>bar->tabRect(at).center().x()) ++at;
      if (type==QEvent::Drop && !move(source,identity,bar,at)) {drop->ignore();return true;}
      drop->setDropAction(Qt::MoveAction);
      drop->accept();
      return true;
    }
    if (dragging) return false;
    if (type==QEvent::MouseButtonPress) {
      auto *mouse=static_cast<QMouseEvent*>(event);
      source=bar;
      identity=mouse->button()==Qt::LeftButton?identify(bar,bar->tabAt(mouse->pos())):0;
    } else if (type==QEvent::MouseButtonRelease) {
      identity=0;
    } else if (type==QEvent::MouseMove && bar==source && identity) {
      auto *mouse=static_cast<QMouseEvent*>(event);
      if (!(mouse->buttons()&Qt::LeftButton) || bar->rect().adjusted(-8,-8,8,8).contains(mouse->pos())) return false;
      dragging=true;
      QMouseEvent release(QEvent::MouseButtonRelease,mouse->position(),mouse->globalPosition(),
                          Qt::LeftButton,Qt::NoButton,mouse->modifiers());
      QCoreApplication::sendEvent(bar,&release);
      auto *drag=new QDrag(bar);
      payload=new QMimeData;
      payload->setData("application/x-freescp-tab","tab");
      drag->setMimeData(payload);
      drag->exec(Qt::MoveAction);
      payload.clear();identity=0;dragging=false;
      return true;
    }
    return false;
  }
};
