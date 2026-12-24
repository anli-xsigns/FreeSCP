#include "syncplanner.h"
#include <filesystem>
#include <set>

namespace directorySync {
std::vector<Decision> planHistory(const std::vector<SyncItem> & items, bool allowFolders,
                                  const VerifyRemoval & verify)
{
  namespace fs = std::filesystem;
  std::set<fs::path> handled;
  std::vector<Decision> decisions(items.size(), Decision::Keep);
  for (size_t i = 0; i < items.size(); ++i) {
    const auto & item = items[i];
    const fs::path name(item.name);
    // The local scan emits parents before children. A remote row covers a subtree.
    if (handled.count(name.parent_path())) {
      if (item.isDir) handled.insert(name);
      decisions[i] = Decision::CoveredByFolder;
      continue;
    }
    if (item.newFileIndex < 0 || (item.isDir && !allowFolders)) continue;
    if (item.action != Action::CopyLeft && item.action != Action::CopyRight) continue;
    const int side = item.action == Action::CopyLeft ? 1 : 0;
    if (!verify(item, side)) continue;
    decisions[i] = side ? Decision::DeleteRight : Decision::DeleteLeft;
    if (item.isDir) handled.insert(name);
  }
  return decisions;
}
} // namespace directorySync
