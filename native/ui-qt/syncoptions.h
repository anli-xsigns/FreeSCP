#pragma once
#include "syncdirection.h"
#include <QStringList>

namespace directorySync {

struct Options {
  Direction direction = Direction::Upload;
  bool deleteOneWay = false;
  bool trackDeletes = false;
  QStringList exclusions;

  bool mirrorDeletes() const { return direction != Direction::Both && deleteOneWay; }
  bool useHistory() const { return direction == Direction::Both && trackDeletes; }
  bool setExclusions(const QString & text);
  QString remoteMasks() const;
};

} // namespace directorySync
