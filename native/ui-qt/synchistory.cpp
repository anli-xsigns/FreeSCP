#include "synchistory.h"
#include <QCryptographicHash>
#include <QJsonDocument>
#include <algorithm>
#include <utility>
#include <stdexcept>

namespace syncHistory {

History::History(Tree left, Tree right, const QStringList & masks, const QByteArray & data)
  : trees{std::move(left), std::move(right)}, exclusions(masks)
{
  if (data.isEmpty()) return;
  const auto document = QJsonDocument::fromJson(data);
  if (!document.isObject())
    throw std::runtime_error("Invalid sync history. Reset sync history before comparing again.");
  previous = document.object();
  // A folder is stored as true. A file requires both stamps and a digest.
  for (auto it = previous.constBegin(); it != previous.constEnd(); ++it) {
    if (it.value().toBool()) continue;
    const auto file = it.value().toObject();
    if (file.value("left").toString().isEmpty() || file.value("right").toString().isEmpty() ||
        file.value("hash").toString().isEmpty())
      throw std::runtime_error("Incomplete sync history. Reset sync history before comparing again.");
  }
}

const Listing & History::list(int side, const fs::path & parent)
{
  auto & dirs = cache[side];
  auto found = dirs.find(parent);
  if (found != dirs.end()) return found->second;
  return dirs.emplace(parent, trees[side].list(parent)).first->second;
}

QString History::id(const fs::path & name)
{
  return QString::fromLatin1(QCryptographicHash::hash(QByteArray::fromStdString(name.string()), QCryptographicHash::Sha256).toHex());
}

QString History::stamp(const File & f)
{
  return QString::number(f.size) + "/" + QString::number(f.time);
}

void History::collect(const fs::path & parent, QJsonObject & result)
{
  const auto & right = list(1, parent);
  for (const auto & [base, a] : list(0, parent)) {
    auto it = right.find(base);
    if (it == right.end() || a.link || it->second.link || a.dir != it->second.dir ||
        exclusions.matches(parent / base, a.dir)) continue;
    const auto name = parent / base;
    if (a.dir) {
      result.insert(id(name), true);
      collect(name, result);
      continue;
    }
    const auto & b = it->second;
    if (a.size != b.size) continue;
    const auto hash = trees[0].digest(name);
    if (trees[1].verifySnapshotContent && trees[1].digest(name) != hash) continue;
    result.insert(id(name), QJsonObject{{"left", stamp(a)}, {"right", stamp(b)}, {"hash", hash}});
  }
}

bool History::matchesFile(const Removal & r, const File & file)
{
  const auto last = previous.value(id(r.name)).toObject();
  if (file.dir || file.link || stamp(file) != last.value(r.side ? "right" : "left").toString()) return false;
  // SCP timestamps may have only minute precision. Verify bytes before deleting.
  const auto hash = trees[r.side].digest(r.name);
  return !hash.isEmpty() && hash == last.value("hash").toString();
}

bool History::unchanged(const Removal & r)
{
  if ((r.side != 0 && r.side != 1) || r.name.is_absolute() || r.name.empty() ||
      !previous.contains(id(r.name))) return false;
  fs::path parent;
  for (const auto & part : r.name.parent_path()) {
    if (part == "." || part == ".." || exclusions.matches(parent / part, true)) return false;
    for (int side : {0,1}) {
      const auto & entries = list(side, parent);
      auto i = entries.find(part);
      if (i == entries.end() || i->second.link || !i->second.dir) return false;
    }
    parent /= part;
  }
  const auto base = r.name.filename();
  if (base == "." || base == ".." || exclusions.matches(r.name, r.directory) || list(1-r.side, parent).count(base)) return false;
  const auto & missing = trees[1-r.side].confirmMissing;
  if (missing && !missing(r.name)) return false;
  const auto & entries = list(r.side, parent);
  const auto i = entries.find(base);
  if (i == entries.end() || i->second.link || i->second.dir != r.directory) return false;
  return r.directory ? previous.value(id(r.name)).toBool() : matchesFile(r, i->second);
}

bool History::inspect(const Removal & dir, FolderPlan & plan)
{
  if (!previous.value(id(dir.name)).toBool()) return false;
  bool keep = false;
  for (const auto & [base, file] : list(dir.side, dir.name)) {
    if (base.empty() || base == "." || base == ".." || base.has_parent_path()) return false;
    if (file.link || exclusions.matches(dir.name / base, file.dir)) { keep = true; continue; }
    Removal child{dir.name / base, dir.side, dir.index, file.dir};
    if (file.dir) {
      if (!inspect(child, plan)) return false;
      if (plan.retained.contains(id(child.name))) keep = true;
    } else {
      if (!matchesFile(child, file)) return false;
      plan.entries.push_back(child);
    }
  }
  if (keep) plan.retained.insert(id(dir.name), true);
  else plan.entries.push_back(dir); // children first, only remove empty directories
  return true;
}

bool History::propose(const Removal & r)
{
  if (!unchanged(r)) return false;
  if (r.directory) {
    FolderPlan plan{r, {}, {}};
    if (!inspect(r, plan)) return false;
    folders.push_back(std::move(plan));
    return true;
  }
  removals.push_back(r);
  return true;
}

void History::verifyFolders()
{
  for (auto & dirs : cache) dirs.clear();
  for (const auto & p : folders) {
    FolderPlan fresh{p.root, {}, {}};
    if (!unchanged(p.root) || !inspect(p.root, fresh) || fresh.retained != p.retained ||
        !std::equal(p.entries.begin(), p.entries.end(), fresh.entries.begin(), fresh.entries.end(),
          [](const Removal & a, const Removal & b) { return a.name == b.name && a.directory == b.directory; }))
      throw std::runtime_error("Folder changed. Compare again: " + p.root.name.string());
  }
}

void History::applyFolders()
{
  verifyFolders();
  for (const auto & p : folders)
    for (const auto & r : p.entries) trees[r.side].remove(r.name, r.directory);
}

void History::verify()
{
  for (auto & dirs : cache) dirs.clear();
  for (const auto & r : removals)
    if (!unchanged(r)) throw std::runtime_error("File changed. Compare again: " + r.name.string());
  verifyFolders();
}

QByteArray History::snapshot()
{
  for (auto & dirs : cache) dirs.clear();
  QJsonObject result;
  // Do not recreate folders kept solely to contain excluded entries on the next run.
  for (const auto & p : folders)
    for (auto it = p.retained.begin(); it != p.retained.end(); ++it) result.insert(it.key(), true);
  collect({}, result);
  return QJsonDocument(result).toJson(QJsonDocument::Compact);
}

size_t History::deletionCount() const
{
  size_t count = removals.size();
  for (const auto & folder : folders) count += folder.entries.size();
  return count;
}
} // namespace syncHistory
