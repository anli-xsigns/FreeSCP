#include "syncplanner.h"
#include <filesystem>
#include <set>
#include <map>
#include <tuple>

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
std::vector<MovePair> moveCandidates(const std::vector<SyncItem> &items)
{
  using Key = std::tuple<bool,std::string,std::int64_t,std::int64_t>;
  auto key=[](const SyncItem &item) {
    return Key{item.action==Action::DeleteRight || item.action==Action::CopyRight,
               std::filesystem::path(item.name).filename().string(),item.size,item.modified};
  };
  std::multimap<Key,size_t> old;
  for (size_t i=0;i<items.size();++i) {
    const auto &x=items[i];
    if ((x.action==Action::DeleteLeft || x.action==Action::DeleteRight) &&
        !x.isDir && x.modified>0 && x.size>=0 && x.checklistIndex>=0) old.emplace(key(x),i);
  }
  std::vector<MovePair> pairs;
  for (size_t i=0;i<items.size();++i) {
    const auto &x=items[i];
    if ((x.action!=Action::CopyLeft && x.action!=Action::CopyRight) || x.isDir || x.newFileIndex<0) continue;
    auto range=old.equal_range(key(x));
    for (auto it=range.first;it!=range.second;++it)
      if (items[it->second].name!=x.name) {
        // Never present an incomplete selection for a large ambiguous group.
        if (pairs.size()>=4096) return {};
        pairs.emplace_back(it->second,i);
      }
  }
  return pairs;
}
} // namespace directorySync
