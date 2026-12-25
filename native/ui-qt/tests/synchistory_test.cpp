#include "../synchistory.h"
#include <cstdio>
#include <stdexcept>

using namespace syncHistory;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

struct MemoryTree {
  std::map<fs::path, Listing> dirs;
  std::vector<fs::path> removed;
  fs::path unreadable, alias;
  QString hash = "original";
  int reads = 0;

  Tree view(bool checkContent = true) {
    return {
      [this](const fs::path & path) {
        if (!unreadable.empty() && path == unreadable) throw std::runtime_error("listing failed");
        return dirs.at(path);
      },
      [this](const fs::path &) { ++reads; return hash; },
      [this](const fs::path & path, bool) { removed.push_back(path); },
      [this](const fs::path & path) { return path != alias; },
      checkContent
    };
  }
};

template<class F> bool rejected(F operation)
{
  try { operation(); } catch (const std::runtime_error &) { return true; }
  return false;
}

int main()
{
  const File dir{true}, file{false, false, 4, 12};
  const QStringList masks{".DS_Store"};
  MemoryTree left;
  left.dirs[{}] = {{"a", dir}, {"b", dir}, {"single", file}};
  left.dirs["a"] = {{"sample", file}};
  left.dirs["b"] = {{"sample", file}, {".DS_Store", file}, {"link", File{false, true}}};
  auto right = left;
  const auto data = History(left.view(), right.view(false), masks, {}).snapshot();
  CHECK(right.reads == 0 && left.reads == 3);
  left.dirs.clear();
  left.dirs[{}] = {};
  const Removal single{"single", 1, 1}, a{"a", 1, 2, true}, b{"b", 1, 3, true};
  auto history = [&] { return History(left.view(), right.view(false), masks, data); };

  auto adjusted=History(left.view(),right.view(false),{"./single", "./a/sample"},data);
  CHECK(!adjusted.propose(single));
  CHECK(adjusted.propose(a) && adjusted.folderEntries().empty());
  left.alias = "single";
  CHECK(!history().propose(single));
  left.alias.clear();
  auto files = history();
  CHECK(files.propose(single) && files.deletionCount() == 1 && right.reads == 1);
  right.hash = "edited";
  CHECK(rejected([&] { files.verify(); }));
  CHECK(!history().propose(a));
  right.hash = "original";

  auto folders = history();
  CHECK(folders.propose(a) && folders.propose(b));
  CHECK(folders.deletionCount() == 3);
  // Verify every tree before executing the first removal.
  right.unreadable = "b";
  CHECK(rejected([&] { folders.applyFolders(); }) && right.removed.empty());
  right.unreadable.clear();
  right.dirs["b"]["late"] = file;
  CHECK(rejected([&] { folders.applyFolders(); }) && right.removed.empty());
  right.dirs["b"].erase("late");
  folders.applyFolders();
  CHECK((right.removed == std::vector<fs::path>{"a/sample", "a", "b/sample"}));

  History reset(left.view(), right.view(false), masks, {});
  CHECK(!reset.propose(single) && !reset.propose(a) && !reset.hasFolders());
  return 0;
}
