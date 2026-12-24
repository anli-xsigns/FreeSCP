#include "../historyadapters.h"
#include "../syncbackend.h"
#include "../syncbaseline.h"
#include "../syncsession.h"
#include <QTemporaryDir>

using namespace directorySync;
using Item = SyncItem;
namespace fs = std::filesystem;

#define CHECK(expr) do { if (!(expr)) { qCritical("Line %d: %s", __LINE__, #expr); return 1; } } while (false)

template<class Error, class F> bool throws(F operation)
{
  try { operation(); }
  catch (const Error &) { return true; }
  return false;
}

struct MemoryStore final : BaselineStore {
  QByteArray data;
  bool failSave = false, failClear = false;
  bool contains() const override { return !data.isNull(); }
  QByteArray read() const override { return data; }
  void clear() override {
    if (failClear) throw std::runtime_error("clear failed");
    data = {};
  }
  void save(const QByteArray & snapshot) override {
    if (failSave) throw std::runtime_error("write failed");
    data = snapshot;
  }
};

struct FakeRemote final : RemoteBackend {
  int releases = 0, transfers = 0, marked = -1;
  bool failCompare = false, failTransfer = false;
  QString hash;
  std::vector<Item> items;
  std::vector<Item> collect(const std::string &, const std::string &, const Options &) override {
    if (failCompare) throw std::runtime_error("compare failed");
    return items;
  }
  void markDeletion(int index, bool remote) override {
    if (!remote) throw std::logic_error("unexpected local deletion");
    marked = index;
  }
  void apply() override {
    ++transfers;
    if (failTransfer) throw std::runtime_error("transfer failed");
  }
  void release() noexcept override { ++releases; }
  Policy policy() const override { return {true, false}; }
  syncHistory::Listing list(const fs::path &) override { return {{"file", {false, false, 3, 1}}}; }
  QString digest(const fs::path &) override { return hash; }
  void remove(const fs::path &, bool) override { throw std::logic_error("unexpected removal"); }
};

int main()
{
  QTemporaryDir tmp;
  CHECK(tmp.isValid());
  QFile file(tmp.filePath("file"));
  CHECK(file.open(QIODevice::WriteOnly) && file.write("abc") == 3);
  file.close();
  FakeRemote remote;
  remote.hash = syncHistory::digest(file.fileName().toStdString());
  MemoryStore store;
  Session session(tmp.path(), "/remote", &remote, &store,
                  [](const QString &, Session::Task task) { task(); });
  Options both;
  both.direction = Direction::Both;
  both.trackDeletes = true;
  auto preview = session.compare(both);
  CHECK(preview->items.empty());
  session.apply(preview);
  const auto baseline = store.data;
  CHECK(!baseline.isEmpty() && remote.releases == 1 && remote.transfers == 0);
  const auto originalHash = remote.hash;
  CHECK(throws<std::logic_error>([&] { session.apply(preview); }));

  CHECK(file.remove());
  remote.items = {{Action::CopyLeft, "file", 3, false, 42}};
  preview = session.compare(both);
  CHECK(preview->historyDeletions == 1 && remote.marked == 42);
  CHECK(preview->items.at(0).action == Action::DeleteRight);
  store.clear();
  CHECK(throws<std::runtime_error>([&] { session.apply(preview); }));
  CHECK(remote.transfers == 0 && remote.releases == 2 && !store.contains());

  preview = session.compare(both);
  CHECK(preview->historyDeletions == 0);
  CHECK(preview->items.at(0).action == Action::CopyLeft);
  session.discard();
  CHECK(remote.releases == 3);
  store.data = baseline;
  preview = session.compare(both);
  CHECK(preview->historyDeletions == 1);
  remote.hash = "changed despite same timestamp and size";
  CHECK(throws<std::runtime_error>([&] { session.apply(preview); }));
  CHECK(remote.transfers == 0 && store.data == baseline);

  preview = session.compare(both);
  CHECK(preview->historyDeletions == 0);
  remote.failCompare = true;
  CHECK(throws<std::runtime_error>([&] { session.compare(both); }));
  CHECK(remote.releases == 6 && throws<std::logic_error>([&] { session.apply(preview); }));
  remote.failCompare = false;
  // Identical rows from an earlier comparison must never authorize the new plan.
  const auto stale = preview;
  remote.failTransfer = true;
  preview = session.compare(both);
  CHECK(stale->items.at(0).name == preview->items.at(0).name);
  CHECK(throws<std::logic_error>([&] { session.apply(stale); }));
  CHECK(remote.transfers == 0 && remote.releases == 6);
  CHECK(throws<std::runtime_error>([&] { session.apply(preview); }));
  CHECK(remote.releases == 7 && !store.contains());

  remote.failTransfer = false;
  store.failSave = true;
  // Restore the original fingerprint so a stale baseline would delete this file.
  remote.hash = originalHash;
  preview = session.compare(both);
  CHECK(preview->historyDeletions == 0 && preview->items.at(0).action == Action::CopyLeft);
  CHECK(throws<HistoryUpdateError>([&] { session.apply(preview); }));
  CHECK(remote.transfers == 2 && remote.releases == 8 && !store.contains());
  CHECK(throws<std::logic_error>([&] { session.apply(preview); }));

  // A failed invalidation blocks the transfer before any remote mutation.
  store.data = baseline;
  store.failClear = true;
  preview = session.compare(both);
  CHECK(preview->historyDeletions == 1);
  CHECK(throws<std::runtime_error>([&] { session.apply(preview); }));
  CHECK(remote.transfers == 2 && remote.releases == 9 && store.data == baseline);

  // Refreshing only the history must not clear the previous good snapshot.
  remote.items.clear();
  preview = session.compare(both);
  CHECK(throws<HistoryUpdateError>([&] { session.apply(preview); }));
  CHECK(remote.transfers == 2 && store.data == baseline);
  return 0;
}
