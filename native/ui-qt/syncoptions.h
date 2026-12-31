#pragma once
#include "syncdirection.h"
#include <QStringList>
#include <optional>

namespace directorySync {

struct Options {
  Direction direction = Direction::Upload;
  bool deleteOneWay = false;
  bool trackDeletes = false;
  QStringList exclusions;
  // Set only on the transient copy passed to compare. Empty means refuse.
  std::optional<QStringList> selection;

  bool mirrorDeletes() const { return direction != Direction::Both && deleteOneWay; }
  bool useHistory() const { return direction == Direction::Both && trackDeletes; }
  bool setExclusions(const QString & text);
  QString remoteMasks() const;
};

} // namespace directorySync
