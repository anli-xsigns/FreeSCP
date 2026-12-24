#include "syncpreviewmodel.h"
#include "synclabels.h"
#include <limits>
#include <stdexcept>
#include <utility>

namespace directorySync {
PreviewModel::PreviewModel(bool local, SizeFormatter formatSize, QObject * parent)
  : QAbstractTableModel(parent), local(local), formatSize(std::move(formatSize))
{}

void PreviewModel::setPreview(PreviewSnapshot snapshot)
{
  if (snapshot == current) return;
  if (snapshot && snapshot->items.size() > std::numeric_limits<int>::max())
    throw std::length_error("Too many changes to display. Compare a smaller folder.");
  beginResetModel();
  current = std::move(snapshot);
  endResetModel();
}

int PreviewModel::rowCount(const QModelIndex & parent) const
{
  return parent.isValid() || !current ? 0 : static_cast<int>(current->items.size());
}

int PreviewModel::columnCount(const QModelIndex & parent) const
{
  return parent.isValid() ? 0 : 3;
}

QVariant PreviewModel::headerData(int section, Qt::Orientation orientation, int role) const
{
  if (orientation != Qt::Horizontal || role != Qt::DisplayRole) return {};
  switch (section) {
    case 0: return QStringLiteral("Action");
    case 1: return QStringLiteral("File");
    case 2: return QStringLiteral("Size");
    default: return {};
  }
}

QVariant PreviewModel::data(const QModelIndex & index, int role) const
{
  if (role != Qt::DisplayRole || !index.isValid() || index.model() != this || index.row() >= rowCount())
    return {};
  const auto & item = current->items[index.row()];
  switch (index.column()) {
    case 0: return QString::fromUtf8(actionLabel(item.action, local));
    case 1: return QString::fromStdString(item.name);
    case 2:
      if (item.isDir) return QStringLiteral("Folder");
      return item.size < 0 ? QString() : formatSize(item.size);
    default: return {};
  }
}
} // namespace directorySync
