#include "../historyadapters.h"
#include "../localsync.h"
#include "../synchistory.h"
#include <QTemporaryDir>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
static void check(bool ok)
{
  if (!ok) throw std::runtime_error("unexpected local sync result");
}
template<typename F> void rejected(F f)
{
  try { f(); } catch (const std::exception &) { return; }
  throw std::runtime_error("unsafe operation was accepted");
}

int main()
{
  QTemporaryDir tmp;
  check(tmp.isValid());
  const fs::path root(tmp.path().toStdString()), l = root/"left", r = root/"right";
  fs::create_directories(l/"one"/"empty");
  fs::create_directories(l/"two");
  fs::create_directories(r/"extra");
  std::ofstream(l/"one"/"a") << "first";
  std::ofstream(l/"two"/"b") << "second";
  std::ofstream(r/"extra"/"c") << "third";
  localSync::Plan plan;
  using directorySync::Direction;
  auto compare = [&](Direction mode, bool del = false) { plan.compare(l.string(), r.string(), mode, del); };
  compare(Direction::Upload);
  check(plan.changes.size() == 5 && !fs::exists(r/"one"));
  plan.apply();
  check(fs::is_directory(r/"one"/"empty") && fs::file_size(r/"two"/"b") == 6 && fs::exists(r/"extra"/"c"));
  compare(Direction::Upload);
  check(plan.changes.empty());
  compare(Direction::Download);
  plan.apply();
  check(fs::exists(l/"extra"/"c"));
  std::ofstream(l/"leftOnly") << "L";
  std::ofstream(r/"rightOnly") << "R";
  std::ofstream(r/"one"/"a") << "updated";
  fs::last_write_time(r/"one"/"a", fs::last_write_time(l/"one"/"a") + std::chrono::seconds(5));
  compare(Direction::Both);
  plan.apply();
  check(fs::exists(l/"rightOnly") && fs::exists(r/"leftOnly") && fs::file_size(l/"one"/"a") == 7);
  compare(Direction::Both);
  check(plan.changes.empty());
  fs::create_directory(r/"obsolete");
  std::ofstream(r/"obsolete"/"file") << "old";
  compare(Direction::Upload, true);
  std::ofstream(r/"obsolete"/"file") << "new data";
  rejected([&]{ plan.apply(); });
  check(fs::exists(r/"obsolete"/"file"));
  compare(Direction::Upload, true);
  plan.apply();
  check(!fs::exists(r/"obsolete"));
  rejected([&]{ plan.compare(l.string(), l.string(), Direction::Upload, false); });
  rejected([&]{ plan.compare(l.string(), (l/"one").string(), Direction::Download, false); });
  fs::create_directory_symlink(l, r/"link");
  fs::create_directories(l/"link"/"sub");
  std::ofstream(l/"link"/"sub"/"ignored") << "ignore";
  fs::create_symlink("missing", l/"broken");
  std::ofstream(r/"broken") << "keep";
  fs::create_directories(r/"protected"/"nested");
  fs::create_symlink(l/"leftOnly", r/"protected"/"nested"/"file");
  std::ofstream(r/"protected"/"obsolete") << "delete";
  std::ofstream(l/"link-neighbor") << "copy";
  compare(Direction::Upload, true);
  check(plan.changes.size() == 2);
  plan.apply();
  check(fs::is_symlink(r/"link") && fs::is_symlink(l/"broken"));
  check(fs::file_size(r/"broken") == 4 && fs::file_size(r/"link-neighbor") == 4);
  check(fs::is_symlink(r/"protected"/"nested"/"file") && !fs::exists(r/"protected"/"obsolete"));
  check(!fs::exists(l/"sub"));
  compare(Direction::Download, true);
  plan.apply();
  check(fs::exists(l/"link"/"sub"/"ignored") && fs::is_symlink(l/"broken"));
  std::ofstream(r/"ordinary") << "normal";
  compare(Direction::Both);
  check(plan.changes.size() == 1);
  plan.apply();
  check(fs::exists(l/"ordinary") && !fs::exists(l/"protected"/"nested"/"file"));
  std::ofstream(l/"pending") << "later";
  compare(Direction::Upload);
  fs::create_symlink("missing", r/"pending");
  rejected([&]{ plan.apply(); });
  check(fs::is_symlink(r/"pending"));
  const QStringList masks{".DS_Store", "*.tmp", "cache/"};
  fs::create_directories(l/"one"/"cache");
  fs::create_directories(r/"keep"/"cache");
  std::ofstream(l/"one"/"cache"/"ignored") << "ignored";
  std::ofstream(l/"one"/".DS_Store") << "metadata";
  std::ofstream(l/"normal") << "sync";
  std::ofstream(r/"keep"/"cache"/"data") << "protected";
  std::ofstream(r/"keep"/"old.tmp") << "keep";
  std::ofstream(r/"keep"/"old") << "remove";
  std::ofstream(r/".DS_Store") << "keep";
  plan.compare(l.string(), r.string(), Direction::Upload, true, masks);
  plan.apply();
  check(fs::exists(r/"normal") && !fs::exists(r/"one"/"cache") && !fs::exists(r/"one"/".DS_Store"));
  check(fs::exists(r/"keep"/"cache"/"data") && fs::exists(r/"keep"/"old.tmp"));
  check(!fs::exists(r/"keep"/"old") && fs::exists(r/".DS_Store"));
  plan.compare(l.string(), r.string(), Direction::Both, false, masks);
  plan.apply();
  check(!fs::exists(l/".DS_Store") && !fs::exists(l/"keep"/"old.tmp") && !fs::exists(l/"keep"/"cache"));
  compare(Direction::Upload);
  plan.apply();
  check(fs::exists(r/"one"/".DS_Store") && fs::exists(r/"one"/"cache"/"ignored"));

  // A baseline contains only common, non-excluded regular files.
  const auto a = root/"a", b = root/"b";
  for (auto p : {a,b}) {
    fs::create_directories(p/"sub");
    std::ofstream(p/"sub"/"same") << "base";
    std::ofstream(p/"edit") << "base";
    std::ofstream(p/"skip.tmp") << "base";
  }
  const auto leftTree = syncHistory::localTree(a), rightTree = syncHistory::localTree(b);
  syncHistory::History first(leftTree,rightTree,masks,{});
  std::ofstream(a/"new") << "new";
  check(!first.propose({"new",0,-1}));
  auto data = first.snapshot();
  fs::remove(a/"sub"/"same");
  fs::remove(b/"edit");
  fs::remove(b/"skip.tmp");
  const auto stamp = fs::last_write_time(a/"edit");
  std::ofstream(a/"edit") << "diff";
  fs::last_write_time(a/"edit", stamp);
  syncHistory::History next(leftTree,rightTree,{},data);
  check(!next.propose({"edit",0,-1}) && !next.propose({"skip.tmp",0,-1}));
  check(!next.propose({"new",0,-1}) && next.propose({"sub/same",1,-1}));
  next.verify();
  std::ofstream(a/"sub"/"same") << "reappeared";
  rejected([&]{ next.verify(); });

  for (auto p : {a,b}) {
    for (const auto & name : {"clean","protected","changed","added","late","empty"}) {
      fs::create_directories(p/name/"sub");
      if (std::string(name) != "empty") std::ofstream(p/name/"sub"/"file") << "base";
    }
    fs::create_directories(p/"protected"/"cache");
    std::ofstream(p/"protected"/"cache"/"keep") << "excluded";
    std::ofstream(p/"protected"/".DS_Store") << "metadata";
  }
  auto common = syncHistory::History(leftTree,rightTree,masks,{}).snapshot();
  for (const auto & name : {"clean","protected","changed","added","late","empty"})
    fs::rename(a/name, root/name);
  std::ofstream(b/"added"/"sub"/"new") << "new";
  const auto before = fs::last_write_time(b/"changed"/"sub"/"file");
  std::ofstream(b/"changed"/"sub"/"file") << "diff";
  fs::last_write_time(b/"changed"/"sub"/"file",before);
  syncHistory::History folders(leftTree,rightTree,masks,common);
  check(!folders.propose({"changed",1,-1,true}));
  check(!folders.propose({"added",1,-1,true}));
  for (const auto & name : {"clean","protected","empty"})
    check(folders.propose({name,1,-1,true}));
  folders.verify();
  folders.applyFolders();
  check(!fs::exists(b/"clean") && !fs::exists(b/"empty") && !fs::exists(b/"protected"/"sub"));
  check(fs::exists(b/"protected"/"cache"/"keep") && fs::exists(b/"protected"/".DS_Store"));
  check(fs::exists(b/"changed"/"sub"/"file") && fs::exists(b/"added"/"sub"/"file"));
  syncHistory::History again(leftTree,rightTree,masks,folders.snapshot());
  check(again.propose({"protected",1,-1,true}) && again.folderEntries().empty());
  syncHistory::History late(leftTree,rightTree,masks,common);
  check(late.propose({"late",1,-1,true}));
  std::ofstream(b/"late"/"new") << "new";
  rejected([&]{ late.applyFolders(); });
  check(fs::exists(b/"late"/"sub"/"file") && fs::exists(b/"late"/"new"));
}
