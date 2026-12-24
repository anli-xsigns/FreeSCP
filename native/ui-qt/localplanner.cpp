#include "localplanner.h"
#include <algorithm>
#include <stdexcept>

namespace localSync {
void filterSkipped(Snapshot & snapshot)
{
  // Exclude the same relative path and its descendants on both sides.
  // Otherwise a skipped item would look like a missing file during mirroring.
  for (const auto & link : snapshot.skipped) {
    for (auto p = link.parent_path(); !p.empty(); p = p.parent_path())
      snapshot.protectedDirs.insert(p);
    for (auto & tree : snapshot.files) {
      auto it = tree.lower_bound(link);
      while (it != tree.end() && std::mismatch(link.begin(), link.end(),
             it->first.begin(), it->first.end()).first == link.end())
        it = tree.erase(it);
    }
  }
}

std::vector<Change> planChanges(const Snapshot & snapshot, directorySync::Direction direction,
                                bool mirrorDeletes)
{
  using directorySync::Direction;
  std::vector<Change> changes;
  const auto & trees = snapshot.files;
  const int src = direction == Direction::Download ? 1 : 0, dst = 1 - src;
  for (const auto & [name, entry] : trees[src]) {
    const auto it = trees[dst].find(name);
    if (it == trees[dst].end()) {
      changes.push_back({name, dst, false, entry});
      continue;
    }
    const Entry & other = it->second;
    if (entry.dir != other.dir) throw std::runtime_error("File/folder conflict: " + name.string());
    if (entry.dir || entry == other) continue;
    if (direction == Direction::Both && entry.time == other.time)
      throw std::runtime_error("Same timestamp but different sizes. Choose a direction: " + name.string());
    if (direction == Direction::Both && other.time > entry.time) changes.push_back({name, src, false, other});
    else changes.push_back({name, dst, false, entry});
  }
  if (direction == Direction::Both) {
    for (const auto & [name, entry] : trees[dst])
      if (!trees[src].count(name)) changes.push_back({name, src, false, entry});
  } else if (mirrorDeletes) {
    // Children first. Never recursively delete files absent from the preview.
    for (auto it = trees[dst].rbegin(); it != trees[dst].rend(); ++it)
      if (!trees[src].count(it->first) && !snapshot.protectedDirs.count(it->first))
        changes.push_back({it->first, dst, true, it->second});
  }
  return changes;
}
} // namespace localSync
