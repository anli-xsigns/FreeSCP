#pragma once
#include <QString>
#include <filesystem>
#include <functional>
#include <map>

namespace syncHistory {
namespace fs = std::filesystem;
struct File {
  bool dir = false, link = false;
  qint64 size = 0, time = 0;
};
using Listing = std::map<fs::path, File>;

// All paths are relative to one fixed sync root. Listing failures must throw.
struct Tree {
  std::function<Listing(const fs::path &)> list;
  std::function<QString(const fs::path &)> digest;
  std::function<void(const fs::path &, bool)> remove;
  // Local volumes may resolve an absent spelling to a case alias.
  std::function<bool(const fs::path &)> confirmMissing;
  // Avoid reading every remote file during snapshot creation. Deletions
  // always require a fresh digest, including on the remote side.
  bool verifySnapshotContent = true;
};
} // namespace syncHistory
