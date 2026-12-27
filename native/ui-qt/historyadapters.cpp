#include "writeguard.h"
#include "historyadapters.h"
#include "syncbackend.h"
#include <QCryptographicHash>
#include <QFile>
#include <stdexcept>

namespace syncHistory {
QString digest(const fs::path & path)
{
  QFile f(QFile::decodeName(path.c_str()));
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!fs::is_regular_file(fs::symlink_status(path)) || !f.open(QIODevice::ReadOnly) || !hash.addData(&f))
    throw std::runtime_error("Cannot verify file: " + path.string());
  return QString::fromLatin1(hash.result().toHex());
}

Tree localTree(const fs::path & directory)
{
  const auto root = fs::canonical(directory);
  return {
    [root](const fs::path & parent) {
      const auto path = parent.empty() ? root : root / parent;
      Listing entries;
      if (fs::canonical(path) != path) throw std::runtime_error("Directory changed. Compare again.");
      for (const auto & e : fs::directory_iterator(path)) {
        const auto status = e.symlink_status();
        File f;
        f.dir = fs::is_directory(status);
        f.link = !f.dir && !fs::is_regular_file(status);
        if (!f.dir && !f.link) {
          f.size = e.file_size();
          f.time = e.last_write_time().time_since_epoch().count();
        }
        entries.emplace(e.path().filename(), f);
      }
      return entries;
    },
    [root](const fs::path & name) { return digest(root / name); },
    [root](const fs::path & name, bool directory) {
      const auto path = root / name;
      if (fs::canonical(path) != path || fs::is_directory(path) != directory)
        throw std::runtime_error("Path changed. Compare again: " + name.string());
      if (!writeGuard::allow(false,path.string())) throw std::runtime_error(writeGuard::denied);
      fs::remove(path);
    },
    [root](const fs::path & name) {
      return fs::symlink_status(root / name).type() == fs::file_type::not_found;
    }
  };
}

Tree remoteTree(const fs::path & root, directorySync::RemoteBackend & backend)
{
  return {
    [root, &backend](const fs::path & parent) {
      return backend.list(parent.empty() ? root : root / parent);
    },
    [root, &backend](const fs::path & name) { return backend.digest(root / name); },
    [root, &backend](const fs::path & name, bool dir) { backend.remove(root / name, dir); },
    {}, false
  };
}
} // namespace syncHistory
