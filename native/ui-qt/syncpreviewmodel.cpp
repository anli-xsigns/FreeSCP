#include "translations.h"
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
    case 0: return FscText::tr("Action");
    case 1: return FscText::tr("File");
    case 2: return FscText::tr("Size");
    default: return {};
  }
}

QVariant PreviewModel::data(const QModelIndex & index, int role) const
{
  if (role != Qt::DisplayRole || !index.isValid() || index.model() != this || index.row() >= rowCount())
    return {};
  const auto & item = current->items[index.row()];
  switch (index.column()) {
    case 0:
      switch (item.action) {
        case Action::MoveRight: return FscText::tr("Move on server");
        case Action::MoveLeft: return FscText::tr("Move locally");
        case Action::CopyRight: return local ? FscText::tr("Left → Right") : FscText::tr("Upload");
        case Action::CopyLeft: return local ? FscText::tr("Right → Left") : FscText::tr("Download");
        case Action::DeleteRight: return local ? FscText::tr("Delete right") : FscText::tr("Delete remote");
        case Action::DeleteLeft: return local ? FscText::tr("Delete left") : FscText::tr("Delete local");
        default: return QStringLiteral("?");
      }
    case 1: return QString::fromStdString(item.previous.empty()?item.name:item.previous+" → "+item.name);
    case 2:
      if (item.isDir) return FscText::tr("Folder");
      return item.size < 0 ? QString() : formatSize(item.size);
    default: return {};
  }
}
} // namespace directorySync
