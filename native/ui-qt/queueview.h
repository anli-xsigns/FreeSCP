#pragma once
#include <QDrag>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QTableView>
#include <QToolTip>
#include <functional>

namespace transfer {
class QueueView final : public QTableView {
  QList<quint64> dragged;
  quint64 target(const QPoint & point) const {
    const auto index = indexAt(point);
    if (!index.isValid()) return 0;
    const auto id = index.siblingAtColumn(0).data(Qt::UserRole + 1).toULongLong();
    return dragged.contains(id) || priority(id).isEmpty() ? 0 : id;
  }
public:
  std::function<QList<quint64>()> selectedWaiting;
  std::function<QString(quint64)> priority;
  std::function<void(QList<quint64>, quint64, bool)> reorder;

  QueueView() {
    setDragEnabled(true);
    setAcceptDrops(true);
    setDragDropMode(DragDrop);
    setDragDropOverwriteMode(false);
  }
  void startDrag(Qt::DropActions) override {
    dragged = selectedWaiting();
    if (dragged.isEmpty()) return;
    auto * mime = new QMimeData;
    mime->setData("application/x-freescp-queue", "move");
    QDrag drag(this);
    drag.setMimeData(mime);
    drag.exec(Qt::MoveAction);
    dragged.clear();
    QToolTip::hideText();
  }
  void dragEnterEvent(QDragEnterEvent * event) override {
    if (event->source() == this && !dragged.isEmpty()) event->acceptProposedAction();
    else event->ignore();
  }
  void dragMoveEvent(QDragMoveEvent * event) override {
    const auto point = event->position().toPoint();
    const auto id = target(point);
    if (event->source() != this || !id) {
      event->ignore();
      QToolTip::hideText();
      return;
    }
    const bool after = point.y() > visualRect(indexAt(point)).center().y();
    QToolTip::showText(viewport()->mapToGlobal(point),
                       (after ? "Move below · " : "Move above · ") + priority(id), viewport());
    event->acceptProposedAction();
  }
  void dropEvent(QDropEvent * event) override {
    const auto point = event->position().toPoint();
    const auto id = target(point);
    if (event->source() != this || !id) { event->ignore(); return; }
    reorder(dragged, id, point.y() > visualRect(indexAt(point)).center().y());
    event->acceptProposedAction();
  }
};
}
