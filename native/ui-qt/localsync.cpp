#include "writeguard.h"
#include "localsync.h"
#include <QSaveFile>

namespace localSync {
using directorySync::Exclusions;
namespace {
void checkRoots(const fs::path & a, const fs::path & b)
{
  if (!fs::is_directory(a) || !fs::is_directory(b))
    throw std::runtime_error("Both directories must exist.");
  for (auto p = a; ; p = p.parent_path()) {
    if (fs::equivalent(p, b)) throw std::runtime_error("Choose separate directories that do not contain one another.");
    if (p == p.root_path()) break;
  }
}

Snapshot scan(const fs::path (&roots)[2], const Exclusions & exclude, const QStringList &selected)
{
  Snapshot snapshot;
  for (int i : {0,1}) {
    // The default iterator never descends into directory symlinks.
    for (fs::recursive_directory_iterator it(roots[i]), end; it != end; ++it) {
      const auto & e = *it;
      if (!it.depth() && !selected.isEmpty() && !selected.contains(QString::fromStdString(e.path().filename().string()))) {
        it.disable_recursion_pending();
        continue;
      }
      const auto status = e.symlink_status();
      auto name = e.path().lexically_relative(roots[i]);
#ifdef Q_OS_MACOS
      // Qt may create decomposed names. Only unify spellings that the volume
      // actually resolves to the same entry, never aliases on another volume.
      const auto normalized=QString::fromStdString(name.string()).normalized(QString::NormalizationForm_C).toStdString();
      if (normalized!=name.string()) {
        std::error_code ec;
        if (fs::is_symlink(status) || !fs::equivalent(e.path(),roots[i]/normalized,ec) || ec)
          throw std::runtime_error("Ambiguous Unicode path");
        name=normalized;
      }
#endif
      if (fs::is_symlink(status) || exclude.matches(name, fs::is_directory(status))) {
        it.disable_recursion_pending();
        snapshot.skipped.insert(name);
        continue;
      }
      if (!fs::is_directory(status) && !fs::is_regular_file(status))
        throw std::runtime_error("Cannot safely synchronize a special file: " + e.path().string());
      const bool dir = fs::is_directory(status);
      if (!snapshot.files[i].emplace(name, Entry{dir, dir ? 0 : e.file_size(), e.last_write_time()}).second)
        throw std::runtime_error("Duplicate synchronization path");
    }
  }
  filterSkipped(snapshot);
  return snapshot;
}
} // namespace

void Plan::compare(const std::string & left, const std::string & right, directorySync::Direction direction,
                   bool mirrorDeletes, const QStringList & masks)
{
  changes.clear();
  roots[0] = fs::canonical(left);
  roots[1] = fs::canonical(right);
  checkRoots(roots[0], roots[1]);
  checkRoots(roots[1], roots[0]);
  exclude = Exclusions(masks);
  snapshot = scan(roots, exclude, selected);
  changes = planChanges(snapshot, direction, mirrorDeletes);
}

void Plan::apply(const std::function<void()> & beforeChanges, const std::function<bool()> &cancelled) const
{
  for (int i : {0,1})
    if (fs::canonical(roots[i]) != roots[i])
      throw std::runtime_error("Directories changed. Compare again.");
  const auto & trees = snapshot.files;
  const auto current = scan(roots, exclude, selected);
  if (current.skipped != snapshot.skipped || current.files[0] != trees[0] || current.files[1] != trees[1])
    throw std::runtime_error("Directories changed. Compare again.");
  if (beforeChanges) beforeChanges();
  for (const Change & c : changes) {
    if (cancelled && cancelled()) throw std::runtime_error("Cancelled");
    const auto dst = roots[c.target] / c.name;
    if (!writeGuard::allow(false,dst.string())) throw std::runtime_error(writeGuard::denied);
    const auto src = roots[1-c.target] / c.name;
    if (fs::canonical(dst.parent_path()) != dst.parent_path() || fs::is_symlink(dst))
      throw std::runtime_error("Target path changed: " + dst.string());
    if (c.remove) {
      if (!c.entry.dir && (fs::file_size(dst) != c.entry.size || fs::last_write_time(dst) != c.entry.time))
        throw std::runtime_error("Target changed: " + dst.string());
      fs::remove(dst);
      continue;
    }
    if (!trees[c.target].count(c.name) && fs::exists(dst))
      throw std::runtime_error("Unexpected existing target: " + dst.string());
    if (c.entry.dir) { fs::create_directory(dst); continue; }
    if (fs::canonical(src) != src) throw std::runtime_error("Source path changed: " + src.string());
    QFile in(QFile::decodeName(src.c_str()));
    QSaveFile out(QFile::decodeName(dst.c_str()));
    if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly))
      throw std::runtime_error("Cannot open source or destination: " + c.name.string());
    QByteArray buf(1024*1024, Qt::Uninitialized);
    for (;;) {
      if (cancelled && cancelled()) throw std::runtime_error("Cancelled");
      const auto n = in.read(buf.data(), buf.size());
      if (!n) break;
      if (n < 0 || out.write(buf.constData(), n) != n)
        throw std::runtime_error("Copy failed: " + c.name.string());
    }
    if (fs::file_size(src) != c.entry.size || fs::last_write_time(src) != c.entry.time)
      throw std::runtime_error("Source changed: " + c.name.string());
    if (!out.setPermissions(in.permissions()) || !out.commit())
      throw std::runtime_error("Cannot save: " + dst.string());
    fs::last_write_time(dst, c.entry.time);
  }
}
} // namespace localSync
