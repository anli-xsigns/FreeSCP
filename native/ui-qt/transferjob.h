#pragma once
#include "enginebridge.h"
#include <QFileInfo>
#include <QString>
#include <atomic>
#include <memory>
#include <condition_variable>
#include "../filezilla/compat/transferpause.h"
#include <mutex>
#include <QSaveFile>
#include <filesystem>

namespace transfer {
// A parked worker keeps its open file, protocol state and directory traversal.
// Locking and wake-up never need the engine mutex on the GUI thread.
class Pause {
  std::mutex mutex;
  std::condition_variable changed;
  std::atomic<bool> requested{false};
public:
  bool ftp = false;
  bool individual = false; // GUI only
  void set(bool stop) {
    {
      std::lock_guard<std::mutex> lock(mutex);
      requested = stop;
    }
    changed.notify_all();
  }
  bool pending() const { return requested.load(); }
  void wait(const std::function<void()> & parked) {
    if (!requested) return;
    std::unique_lock<std::mutex> lock(mutex);
    if (!requested) return;
    std::unique_lock<std::mutex> socket(ftpTransfer::io, std::defer_lock);
    if (ftp) socket.lock();
    parked();
    changed.wait(lock, [&] { return !requested; });
  }
};

struct Job {
  quint64 id = 0;
  int session = 0;
  QString source, destination, operation;
  bool download = false, upload = false, move = false, editor = false;
  bool confirm = true;
  engine::TransferSettings settings;
  std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
  qint64 size = -1;
  int priority = 1;

  std::shared_ptr<Pause> pause = std::make_shared<Pause>();

  bool copyLocal(const std::function<bool()> & checkpoint, std::string & error) const {
    namespace fs = std::filesystem;
    const fs::path from(source.toStdString()), to(destination.toStdString());
    auto copy = [&](const fs::path & src, const fs::path & dst) {
      if (checkpoint()) return false;
      if (fs::is_symlink(src)) {
        fs::copy_symlink(src, dst);
        return true;
      }
      if (fs::is_directory(src)) {
        fs::create_directory(dst, src);
        return true;
      }
      if (!fs::is_regular_file(src)) return false;
      QFile input(QString::fromStdString(src.string()));
      QSaveFile output(QString::fromStdString(dst.string()));
      if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) return false;
      if (!output.setPermissions(input.permissions())) return false;
      QByteArray block(256 * 1024, 0);
      for (;;) {
        if (checkpoint()) return false;
        const auto n = input.read(block.data(), block.size());
        if (n < 0 || output.write(block.constData(), n) != n) return false;
        if (!n) return !checkpoint() && output.commit();
      }
    };
    try {
      if (!copy(from, to)) return false;
      if (fs::is_directory(from) && !fs::is_symlink(from))
        for (const auto & entry : fs::recursive_directory_iterator(from))
          if (!copy(entry.path(), to / entry.path().lexically_relative(from))) return false;
      return true;
    } catch (const fs::filesystem_error & e) {
      error = e.code().message();
      return false;
    }
  }

  QString execute(int handle, const std::function<bool()> & checkpoint) const {
    const auto & cancel = *cancelled;
    if (checkpoint()) return "cancelled";
    const auto src = source.toStdString();
    const auto dir = QFileInfo(destination).path().toStdString();
    std::string error;
    bool ok;
    if (download)
      ok = handle ? engine::downloadVia(handle, src, dir, &error, &settings)
                  : engine::downloadFromRemote(src, dir, &error, false, &settings);
    else if (upload)
      ok = handle ? engine::uploadVia(handle, src, dir, &error, &settings)
                  : engine::uploadToRemote(src, dir, &error, editor, &settings);
    else ok = copyLocal(checkpoint, error);
    if (cancel.load()) return "cancelled";
    if (!ok) return "failed: " + QString::fromStdString(error.empty() ? "copy unsuccessful" : error);
    if (!move) return "done";
    // The engine can report success after filtering out files. Do not remove
    // the original when the operation could have skipped part of the tree.
    if ((download || upload) && (settings.newerOnly || settings.excludeHidden || !settings.fileMask.empty()))
      return "partial: filtered copy, source retained";
    const QFileInfo file(source);
    if (checkpoint()) return "cancelled";
    ok = download ? engine::remoteDelete(src, &error, true)
                  : engine::localDelete(file.path().toStdString(), file.fileName().toStdString(), &error);
    return ok ? QString("done") : "partial: copied, source removal failed: " + QString::fromStdString(error);
  }
};
}
