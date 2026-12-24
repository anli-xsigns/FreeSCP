#pragma once
#include "syncsession.h"
#include <QAbstractTableModel>

namespace directorySync {

// Holds the display snapshot only. The executable plan stays in Session.
class PreviewModel final : public QAbstractTableModel {
public:
  using SizeFormatter = std::function<QString(std::int64_t)>;
  PreviewModel(bool local, SizeFormatter formatSize, QObject * parent = nullptr);
  void setPreview(PreviewSnapshot snapshot);
  PreviewSnapshot preview() const { return current; }

  int rowCount(const QModelIndex & parent = {}) const override;
  int columnCount(const QModelIndex & parent = {}) const override;
  QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
  QVariant data(const QModelIndex & index, int role = Qt::DisplayRole) const override;

private:
  const bool local;
  const SizeFormatter formatSize;
  PreviewSnapshot current;
};
} // namespace directorySync
