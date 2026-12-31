#pragma once
#include "historytree.h"
#include "syncoptions.h"
#include "syncitem.h"
#include <vector>
#include <stdexcept>

namespace directorySync {

// One backend per dialog. A collection owns the engine checklist until release,
// including when the comparison returns an error.
class RemoteBackend {
public:
  virtual ~RemoteBackend() = default;
  virtual std::vector<SyncItem> collect(const std::string & left, const std::string & right,
                                                 const Options & options) = 0;
  virtual void markDeletion(int index, bool remote) = 0;
  // Optional preflight for interrupted transfers. Run before invalidating history.
  virtual std::function<void()> retryCheck() const { return {}; }
  virtual void moveFile(const SyncItem &) { throw std::runtime_error("Moves unavailable"); }
  virtual void apply() = 0;
  virtual void release() noexcept = 0;

  struct Policy { bool allowFolders, excludeHidden; };
  virtual Policy policy() const = 0;
  virtual syncHistory::Listing list(const std::filesystem::path & path) = 0;
  virtual QString digest(const std::filesystem::path & path) = 0;
  virtual void remove(const std::filesystem::path & path, bool directory) = 0;
};

} // namespace directorySync
