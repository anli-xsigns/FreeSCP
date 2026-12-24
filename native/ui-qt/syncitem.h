#pragma once
#include <cstdint>
#include <string>

namespace directorySync {

// Shared with the engine bridge. Keep this type free of Qt and engine headers.
enum class Action { Unknown, CopyRight, CopyLeft, DeleteRight, DeleteLeft };
struct SyncItem {
  Action action = Action::Unknown;
  std::string name;
  std::int64_t size = 0;
  bool isDir = false;
  int newFileIndex = -1; // Only one-sided entries eligible for history checks.
};

} // namespace directorySync
