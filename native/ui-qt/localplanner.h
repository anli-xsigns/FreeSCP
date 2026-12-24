#pragma once
#include "syncdirection.h"
#include <filesystem>
#include <map>
#include <set>
#include <vector>

namespace localSync {
namespace fs = std::filesystem;

struct Entry {
  bool dir;
  std::uintmax_t size;
  fs::file_time_type time;
  bool operator==(const Entry & b) const { return dir == b.dir && size == b.size && time == b.time; }
};
using Tree = std::map<fs::path, Entry>;
struct Change {
  fs::path name;
  int target;
  bool remove;
  Entry entry;
};

struct Snapshot {
  Tree files[2];
  std::set<fs::path> skipped;
  std::set<fs::path> protectedDirs;
};

// Apply exclusions symmetrically before comparing or validating a snapshot.
void filterSkipped(Snapshot & snapshot);
std::vector<Change> planChanges(const Snapshot & snapshot, directorySync::Direction direction,
                                bool mirrorDeletes);
} // namespace localSync
