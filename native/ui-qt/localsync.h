#pragma once
#include "localplanner.h"
#include "syncexclusions.h"
#include <functional>

namespace localSync {
struct Plan {
  fs::path roots[2];
  Snapshot snapshot;
  QStringList selected;
  directorySync::Exclusions exclude;
  std::vector<Change> changes;

  void compare(const std::string & left, const std::string & right, directorySync::Direction direction,
               bool mirrorDeletes, const QStringList & masks = {});
  // Run only after the directory snapshot passes its final check.
  void apply(const std::function<void()> & beforeChanges = {}, const std::function<bool()> &cancelled = {}) const;
};
} // namespace localSync
