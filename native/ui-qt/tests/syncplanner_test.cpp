#include "../syncplanner.h"
#include <cstdio>
#include <utility>

using namespace directorySync;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main()
{
  using D = Decision;
  using A = Action;
  std::vector<std::pair<int, int>> checks;
  auto verify = [&](const SyncItem & item, int side) {
    checks.emplace_back(item.newFileIndex, side);
    return item.name != "changed";
  };

  const std::vector<SyncItem> files = {
    {A::CopyRight, "left", 1, false, 17},
    {A::CopyLeft, "right", 2, false, 29},
    {A::CopyRight, "changed", 3, false, 37},
    {A::CopyLeft, "update", 4, false, -1},
    {A::Unknown, "unknown", 5, false, 43},
    {A::DeleteRight, "existing deletion", 6, false, 53}
  };
  const auto actions = planHistory(files, true, verify);
  CHECK((actions == std::vector<D>{D::DeleteLeft, D::DeleteRight, D::Keep, D::Keep, D::Keep, D::Keep}));
  CHECK((checks == std::vector<std::pair<int, int>>{{17, 0}, {29, 1}, {37, 0}}));

  const std::vector<SyncItem> folders = {
    {A::CopyLeft, "dir", 0, true, 10},
    {A::CopyLeft, "dir/sub", 0, true, 11},
    {A::CopyLeft, "dir/sub/file", 1, false, 12},
    {A::CopyRight, "dir-other", 0, true, 13}
  };
  checks.clear();
  const auto tree = planHistory(folders, true, verify);
  CHECK((tree == std::vector<D>{D::DeleteRight, D::CoveredByFolder, D::CoveredByFolder, D::DeleteLeft}));
  CHECK((checks == std::vector<std::pair<int, int>>{{10, 1}, {13, 0}}));

  checks.clear();
  const auto restricted = planHistory(folders, false, verify);
  CHECK((restricted == std::vector<D>{D::Keep, D::Keep, D::DeleteRight, D::Keep}));
  CHECK((checks == std::vector<std::pair<int, int>>{{12, 1}}));

  // A first sync or a reset has no verified matches.
  const auto initial = planHistory(folders, true, [](const SyncItem &, int) { return false; });
  CHECK(initial == std::vector<D>(folders.size(), D::Keep));
  return 0;
}
