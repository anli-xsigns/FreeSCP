#pragma once
#include "syncitem.h"
#include <functional>
#include <vector>

namespace directorySync {

// One decision per input row. Folder contents are verified and applied separately.
enum class Decision { Keep, DeleteLeft, DeleteRight, CoveredByFolder };
using VerifyRemoval = std::function<bool(const SyncItem &, int side)>;
std::vector<Decision> planHistory(const std::vector<SyncItem> & items, bool allowFolders,
                                  const VerifyRemoval & verify);
} // namespace directorySync
