#include "syncsession.h"
#include "localsync.h"
#include "historyadapters.h"
#include "synchistory.h"
#include "syncbackend.h"
#include "syncbaseline.h"
#include "syncplanner.h"
#include <stdexcept>
#include <utility>
#include <algorithm>

namespace directorySync {
namespace {

// Convert copies of unchanged one-sided entries into verified deletions.
// Keep preview rows in sync with the executable local plan or remote checklist.
void mergeHistory(std::vector<SyncItem> & items, localSync::Plan & localPlan,
                  syncHistory::History & history, RemoteBackend * remote, bool allowFolders)
{
  const auto decisions = planHistory(items, allowFolders, [&](const SyncItem & item, int side) {
    return history.propose({item.name, side, item.newFileIndex, item.isDir});
  });
  std::vector<SyncItem> preview;
  std::vector<localSync::Change> remaining;
  for (size_t i = 0; i < items.size(); ++i) {
    auto & item = items[i];
    const auto decision = decisions[i];
    if (decision == Decision::CoveredByFolder) continue;
    if (decision != Decision::Keep) {
      const bool right = decision == Decision::DeleteRight;
      if (remote) remote->markDeletion(item.newFileIndex, right);
      if (item.isDir) continue; // Only show entries the verified folder plan will remove.
      if (!remote) {
        localPlan.changes[i].remove = true;
        localPlan.changes[i].target = right;
      }
      item.action = right ? Action::DeleteRight : Action::DeleteLeft;
    }
    if (!remote) remaining.push_back(localPlan.changes[i]);
    preview.push_back(std::move(item));
  }
  if (!remote) localPlan.changes = std::move(remaining);
  for (const auto & entry : history.folderEntries())
    preview.push_back({entry.side ? Action::DeleteRight : Action::DeleteLeft,
                       entry.name.string(), -1, entry.directory});
  items = std::move(preview);
}
} // namespace

struct Session::Pending {
  PreviewSnapshot preview;
  bool limited=false;
  localSync::Plan localPlan;
  std::unique_ptr<syncHistory::History> history;
  QByteArray baseline;
  RemoteBackend * checklist = nullptr;

  ~Pending()
  {
    if (checklist) checklist->release();
  }
};

Session::Session(QString leftPath, QString rightPath, RemoteBackend * remote,
                 BaselineStore * store, Runner runner)
  : left(leftPath.toStdString()), right(rightPath.toStdString()), remote(remote),
    store(store), run(std::move(runner))
{}

Session::~Session() = default;

void Session::discard()
{
  pending.reset();
}

PreviewSnapshot Session::compare(const Options & options)
{
  discard();
  auto next = std::make_unique<Pending>();
  Preview result;
  if (options.selection) {
    if (options.selection->isEmpty()) throw std::runtime_error("Select files first.");
    for (const auto &name:*options.selection)
      if (name.isEmpty() || name=="." || name==".." || name.contains('/') || name.contains(QChar::Null))
        throw std::runtime_error("Invalid selection.");
    next->limited=true;
    next->localPlan.selected=*options.selection;
  }
  result.mirrorDeletes = options.mirrorDeletes();
  result.tracking = options.useHistory() && store;

  if (!remote) {
    run("Comparing directories…", [&] {
      next->localPlan.compare(left, right, options.direction, result.mirrorDeletes, options.exclusions);
    });
    for (const auto & c : next->localPlan.changes) {
      const auto action = c.remove ? (c.target ? Action::DeleteRight : Action::DeleteLeft)
                                   : (c.target ? Action::CopyRight : Action::CopyLeft);
      const bool oneSided = result.tracking && !next->localPlan.snapshot.files[c.target].count(c.name);
      result.items.push_back({action, c.name.string(), static_cast<std::int64_t>(c.entry.size), c.entry.dir,
                              oneSided ? static_cast<int>(result.items.size()) : -1});
    }
  } else {
    next->checklist = remote;
    result.items = remote->collect(left, right, options);
  }

  if (result.tracking) {
    next->baseline = store->read();
    run("Checking sync history…", [&] {
      auto masks = options.exclusions;
      bool allowFolders = true;
      if (remote) {
        const auto policy = remote->policy();
        allowFolders = policy.allowFolders;
        if (policy.excludeHidden) masks << ".*";
      }
      const auto & data = next->baseline;
      QByteArray decoded;
      if (!data.isNull()) {
        decoded = qUncompress(data);
        if (decoded.isEmpty())
          throw std::runtime_error("Cannot decompress saved sync history. Reset sync history before comparing again.");
      }
      next->history = std::make_unique<syncHistory::History>(
        syncHistory::localTree(left),
        remote ? syncHistory::remoteTree(right, *remote) : syncHistory::localTree(right),
        masks, decoded);
      mergeHistory(result.items, next->localPlan, *next->history, remote, allowFolders);
      result.historyDeletions = next->history->deletionCount();
    });
  }
  if (next->limited && result.items.empty()) result.tracking=false;
  next->preview = std::make_shared<const Preview>(std::move(result));
  pending = std::move(next);
  return pending->preview;
}

PreviewSnapshot Session::confirmMove(const PreviewSnapshot &displayed,size_t previous,size_t next)
{
  if (!remote || !pending || pending->preview!=displayed || !displayed->mirrorDeletes)
    throw std::logic_error("Compare again.");
  const auto pairs=moveCandidates(displayed->items);
  if (std::find(pairs.begin(),pairs.end(),MovePair{previous,next})==pairs.end())
    throw std::logic_error("Move no longer available.");
  auto revised=std::make_shared<Preview>(*displayed);
  auto &item=revised->items[next];
  item.action=item.action==Action::CopyRight?Action::MoveRight:Action::MoveLeft;
  item.previous=revised->items[previous].name;
  item.previousIndex=revised->items[previous].checklistIndex;
  revised->items.erase(revised->items.begin()+previous);
  return pending->preview=revised;
}

void Session::apply(const PreviewSnapshot & displayed)
{
  if (!pending || pending->preview != displayed)
    throw std::logic_error("Preview changed. Compare again.");
  if (!displayed->canApply()) throw std::logic_error("Nothing to synchronize.");
  auto work = std::move(pending);
  auto & history = work->history;
  if (remote && !displayed->items.empty()) {
    if (auto verify = remote->retryCheck())
      run("Checking interrupted transfer…", std::move(verify));
  }
  if (history) {
    if (work->baseline != store->read())
      throw std::runtime_error("History changed. Compare again.");
    run("Verifying deletions…", [&] { history->verify(); });
  }
  // Invalidate the previous baseline before the first possible mutation.
  // A partial transfer or process exit must not leave it usable for deletions.
  // The verified plan remains in memory for this one application.
  auto beforeChanges = [&] {
    if (!store || displayed->items.empty()) return;
    if (history && work->baseline != store->read())
      throw std::runtime_error("History changed. Compare again.");
    if (store->contains()) store->clear();
  };
  if (!remote) {
    run("Synchronizing directories…", [&] { work->localPlan.apply(beforeChanges,cancelled); });
  } else if (!displayed->items.empty()) {
    beforeChanges();
    for (const auto &item:displayed->items) {
      if (item.previousIndex<0) continue;
      if (cancelled && cancelled()) throw std::runtime_error("Cancelled");
      remote->moveFile(item);
    }
    remote->apply();
  }
  if (history && history->hasFolders()) {
    run("Checking and removing unchanged folders…", [&] {
      history->applyFolders();
    });
  }

  // A history-only refresh makes no file changes. Keep its last good
  // snapshot until the replacement is ready.
  // Never certify unselected entries as synchronized. Only an existing
  // full baseline may authorize history deletions in this partial plan.
  if (!history || work->limited) return;
  try {
    QByteArray next;
    run("Saving sync history…", [&] { next = qCompress(history->snapshot()); });
    if (next.isEmpty()) throw std::runtime_error("Could not compress sync history.");
    store->save(next);
  } catch (const std::exception & error) {
    throw HistoryUpdateError(error.what());
  }
}

} // namespace directorySync
