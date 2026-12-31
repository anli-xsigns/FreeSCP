#pragma once
#include "syncoptions.h"
#include "syncitem.h"
#include <vector>
#include <functional>
#include <memory>
#include <stdexcept>

namespace directorySync {

class RemoteBackend;
class BaselineStore;

// File operations have finished. The caller must not retry the transfer.
class HistoryUpdateError : public std::runtime_error {
public:
  using std::runtime_error::runtime_error;
};

struct Preview {
  std::vector<SyncItem> items;
  size_t historyDeletions = 0;
  bool mirrorDeletes = false;
  bool tracking = false;
  bool canApply() const { return tracking || !items.empty(); }
};

using PreviewSnapshot = std::shared_ptr<const Preview>;

// One dialog owns one session. A preview can be applied at most once.
// The runner must finish the work (or propagate its exception) before returning.
class Session {
public:
  using Task = std::function<void()>;
  using Runner = std::function<void(const QString &, Task)>;

  // Borrowed dependencies must outlive the session. Null selects local sync or disables history.
  Session(QString left, QString right, RemoteBackend * remote, BaselineStore * store, Runner runner);
  ~Session();
  PreviewSnapshot compare(const Options & options);
  PreviewSnapshot confirmMove(const PreviewSnapshot &, size_t previous, size_t next);
  void discard();
  std::function<bool()> cancelled;
  void apply(const PreviewSnapshot & displayed);

private:
  struct Pending;
  std::unique_ptr<Pending> pending;
  const std::string left, right;
  RemoteBackend * const remote;
  BaselineStore * const store;
  const Runner run;
};

} // namespace directorySync
