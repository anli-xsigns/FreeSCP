#include "../localplanner.h"
#include <chrono>
#include <cstdio>
#include <stdexcept>

using namespace localSync;
using directorySync::Direction;

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

static bool conflict(const Snapshot & snapshot, Direction direction)
{
  try { planChanges(snapshot, direction, false); }
  catch (const std::runtime_error &) { return true; }
  return false;
}

int main()
{
  const Entry file{false, 8, {}};
  const Entry newer{false, 8, file.time + std::chrono::seconds(1)};
  const Entry folder{true, 0, {}};

  Snapshot pair;
  pair.files[0] = {{"a", file}, {"b", newer}, {"same", file}};
  pair.files[1] = {{"a", newer}, {"b", file}, {"same", file}};
  auto plan = planChanges(pair, Direction::Both, true);
  CHECK(plan.size() == 2);
  CHECK(plan[0].name == "a" && plan[0].target == 0 && plan[0].entry == newer);
  CHECK(plan[1].name == "b" && plan[1].target == 1 && plan[1].entry == newer);
  CHECK(!plan[0].remove && !plan[1].remove);

  pair.files[1].at("a") = {false, 12, file.time};
  CHECK(conflict(pair, Direction::Both));
  plan = planChanges(pair, Direction::Upload, false);
  CHECK(plan.size() == 2 && plan[0].entry == file && plan[0].target == 1);
  pair.files[1].at("a") = folder;
  for (auto direction : {Direction::Upload, Direction::Download, Direction::Both})
    CHECK(conflict(pair, direction));

  for (int target : {0, 1}) {
    const auto direction = target ? Direction::Upload : Direction::Download;
    Snapshot tree;
    tree.files[target] = {{"dir", folder}, {"dir/sub", folder}, {"dir/sub/file", file}};
    CHECK(planChanges(tree, direction, false).empty());
    plan = planChanges(tree, direction, true);
    CHECK(plan.size() == 3 && plan[0].name == "dir/sub/file" && plan[1].name == "dir/sub" && plan[2].name == "dir");
    for (const auto & change : plan) CHECK(change.remove && change.target == target);

    // Both directions must restore missing entries until history verifies a deletion.
    plan = planChanges(tree, Direction::Both, true);
    CHECK(plan.size() == 3 && plan[0].name == "dir" && plan[2].name == "dir/sub/file");
    for (const auto & change : plan) CHECK(!change.remove && change.target == 1 - target);

    // A skipped path protects ancestors, but not a sibling with the same prefix.
    tree.skipped.insert("dir/sub");
    tree.files[target].emplace("dir/sub-other", file);
    filterSkipped(tree);
    plan = planChanges(tree, direction, true);
    CHECK(plan.size() == 1 && plan[0].remove && plan[0].name == "dir/sub-other");
    Snapshot nested;
    nested.files[target] = {{"dir", folder}, {"dir/sub", folder}};
    nested.skipped.insert("dir/sub/.DS_Store");
    filterSkipped(nested);
    CHECK(planChanges(nested, direction, true).empty());
  }
  return 0;
}
