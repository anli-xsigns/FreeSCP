#pragma once
#include <QStyledItemDelegate>
#include <QStandardItemModel>
#include "translations.h"
#include <QDrag>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QTableView>
#include <QToolTip>
#include <functional>

namespace transfer {
// Keep the queue state machine and persisted identifiers language independent.
class QueueLabel final : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;
  QString displayText(const QVariant &value,const QLocale &locale) const override {
    const auto text=value.toString();
    if (text=="active") return FscText::tr("active");
    if (text=="paused") return FscText::tr("paused");
    if (text=="waiting") return FscText::tr("waiting");
    if (text=="cancelled") return FscText::tr("cancelled");
    if (text=="done") return FscText::tr("done");
    if (text=="skipped") return FscText::tr("skipped");
    if (text=="cancelling") return FscText::tr("cancelling");
    if (text=="pause requested") return FscText::tr("pause requested");
    if (text=="failed") return FscText::tr("failed");
    if (text=="interrupted") return FscText::tr("interrupted");
    if (text=="Restored · interrupted") return FscText::tr("Restored · interrupted");
    if (text=="Restored · connect and resume") return FscText::tr("Restored · connect and resume");
    if (text=="Edit-upload") return FscText::tr("Edit-upload");
    if (text=="Move") return FscText::tr("Move");
    if (text=="Download") return FscText::tr("Download");
    if (text=="Upload") return FscText::tr("Upload");
    if (text=="Copy") return FscText::tr("Copy");
    if (text=="High") return FscText::tr("High");
    if (text=="Normal") return FscText::tr("Normal");
    if (text=="Low") return FscText::tr("Low");
    if (text.startsWith("failed: ")) return FscText::tr("Failed: %1").arg(text.mid(8));
    return QStyledItemDelegate::displayText(value,locale);
  }
};
// Screen readers query model data without going through the paint delegate.
class QueueModel final : public QStandardItemModel {
  QueueLabel labels;
public:
  using QStandardItemModel::QStandardItemModel;
  QVariant data(const QModelIndex &index,int role=Qt::DisplayRole) const override {
    if (role==Qt::AccessibleTextRole &&
        (index.column()==0 || index.column()==6 || index.column()==10))
      return labels.displayText(QStandardItemModel::data(index,Qt::DisplayRole),QLocale());
    return QStandardItemModel::data(index,role);
  }
};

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
