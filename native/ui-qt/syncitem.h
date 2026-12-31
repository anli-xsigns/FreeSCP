#pragma once
#include <cstdint>
#include <string>

namespace directorySync {

// Shared with the engine bridge. Keep this type free of Qt and engine headers.
enum class Action { Unknown, CopyRight, CopyLeft, DeleteRight, DeleteLeft, MoveRight, MoveLeft };
struct SyncItem {
  Action action = Action::Unknown;
  std::string name;
  std::int64_t size = 0;
  bool isDir = false;
  int newFileIndex = -1; // Only one-sided entries eligible for history checks.
  int checklistIndex = -1;
  std::int64_t modified = 0;
  std::string previous;
  int previousIndex = -1;
};

} // namespace directorySync
