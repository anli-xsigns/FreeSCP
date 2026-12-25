#pragma once
#include "enginebridge.h"
#include <QFileInfo>
#include <QDir>
#include <QDateTime>
#include <QTimeZone>
#include <QString>
#include <atomic>
#include <memory>
#include <condition_variable>
#include "../filezilla/compat/transferpause.h"
#include <mutex>
#include <thread>
#include <chrono>
#include <QSaveFile>
#include <QTemporaryDir>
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

inline bool transient(const QString & reason)
{
  const auto text = reason.toLower();
  for (const auto * permanent : {"permission", "denied", "authentication", "login", "host key",
       "identity", "certificate", "disk full", "no space", "quota", "not found", "no such file",
       "cancelled", "source unavailable", "session unavailable", "password", "access denied"})
    if (text.contains(permanent)) return false;
  for (const auto * temporary : {"connection reset", "connection lost", "connection closed",
       "connection timed out", "connection refused", "network is unreachable", "network error",
       "no route to host", "connection aborted", "broken pipe", "unexpectedly closed",
       "lost connection", "server closed", "disconnected", "not connected", "connection was lost"})
    if (text.contains(temporary)) return true;
  return false;
}

enum class Decision { Ask, Overwrite, Skip, Cancel, Rename, Newer, Resume };
struct ConflictRules { Decision files = Decision::Ask, folders = Decision::Ask; };

inline bool validTargetName(const QString & name) {
  if (name.trimmed().isEmpty() || name == "." || name.endsWith('.') || name.trimmed() != name) return false;
  for (auto c : name)
    if (c.unicode() < 32 || QString("/\\*?").contains(c)) return false;
  return true;
}

struct ServerCopy {
  int from = 0, to = 0;
  QString connections, source, destination, server, site, endpoint;
  bool ftp = false, sftp = false, move = false;
  QString origin, journal;
  engine::TransferSettings settings;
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
  int retries = 0;
  qint64 retryAt = 0, firstFailure = 0, modified = 0;
  bool sftp = false;
  QString site, endpoint, server;
  bool restored = false, interrupted = false, folder = false;
  bool promised = false, pasted = false;
  ServerCopy relay;
  std::shared_ptr<QTemporaryDir> staging;
  qint64 started = 0;
  int historyAttempts = 0;
  bool manualRetry = false;
  QString deliveryTarget;
  std::shared_ptr<std::atomic<qint64>> historyBytes = std::make_shared<std::atomic<qint64>>(0);
  std::shared_ptr<ConflictRules> rules = std::make_shared<ConflictRules>();
  quint64 batch = 0;
  int conflictNumber = 0;
  quint64 localTab = 0; // process-local, never restored from disk
  QByteArray editorExpected;
  bool conflicts(const Job & other) const {
    auto overlaps = [](const QString & path, const QString & otherPath) {
      const auto a = QDir::cleanPath(path).toCaseFolded(), b = QDir::cleanPath(otherPath).toCaseFolded();
      return a == b || a == b + ".filepart" || b == a + ".filepart" ||
             a.startsWith(b + "/") || b.startsWith(a + "/");
    };
    const bool sameServer = session == other.session || endpoint.isEmpty() ||
                            other.endpoint.isEmpty() || endpoint == other.endpoint;
    auto sameSide = [&](bool remote, bool secondRemote) {
      return remote == secondRemote && (!remote || sameServer);
    };
    return (sameSide(upload, other.upload) && overlaps(destination, other.destination)) ||
           (sameSide(upload, other.download) && overlaps(destination, other.source)) ||
           (sameSide(download, other.upload) && overlaps(source, other.destination)) ||
           ((move || other.move) && sameSide(download, other.download) && overlaps(source, other.source));
  }

  QString reason;
  QString retryLabel() const {
    return QString("Retry %1/3 at %2 · %3 · %4").arg(retries)
        .arg(QDateTime::fromMSecsSinceEpoch(retryAt).toString("hh:mm:ss"),
             sftp && settings.mode == 0 && settings.resume != 2 ? "resume if possible" : "restart", reason);
  }

  std::shared_ptr<std::atomic<unsigned long>> rate = std::make_shared<std::atomic<unsigned long>>(0);
  std::shared_ptr<Pause> pause = std::make_shared<Pause>();

  bool included(const QString & path, bool directory, qint64 bytes, qint64 stamp, std::string & error) const {
    const auto name = QFileInfo(path).fileName();
    if (settings.excludeHidden && name.startsWith('.')) return false;
    if (settings.fileMask.empty()) return true;
    engine::DirEntry entry;
    entry.name = name.toStdString();
    entry.isDir = directory;
    entry.size = bytes;
    if (download) entry.mtimeSecs = stamp;
    else if (stamp) {
      auto t = QDateTime::fromMSecsSinceEpoch(stamp).toLocalTime();
      entry.mtimeSecs = QDateTime(t.date(), t.time(), QTimeZone::utc()).toSecsSinceEpoch() + 25569LL * 86400LL;
    }
    std::vector<bool> matches;
    return engine::matchFileMask(settings.fileMask, {entry}, matches, &error) && matches.front();
  }

  bool copyLocal(const std::function<bool()> & checkpoint, std::string & error) const {
    namespace fs = std::filesystem;
    const fs::path from(source.toStdString()), to(destination.toStdString());
    using Clock = std::chrono::steady_clock;
    auto tick = Clock::now();
    double credit = 0;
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
        qint64 amount = block.size();
        while (const auto bps = rate->load()) {
          const auto now = Clock::now();
          credit = std::min(credit + std::chrono::duration<double>(now - tick).count() * bps, double(bps));
          tick = now;
          if (credit >= 1) {
            amount = std::min(amount, qint64(credit));
            credit -= amount;
            break;
          }
          std::this_thread::sleep_for(std::chrono::milliseconds(20));
          if (checkpoint()) return false;
        }
        const auto n = input.read(block.data(), amount);
        if (n < 0 || output.write(block.constData(), n) != n) return false;
        if (!n) return !checkpoint() && output.commit();
        *historyBytes += n;
      }
    };
    try {
      if (!copy(from, to)) return false;
      if (fs::is_directory(from) && !fs::is_symlink(from))
        for (auto it = fs::recursive_directory_iterator(from); it != fs::recursive_directory_iterator(); ++it) {
          const auto & path = it->path();
          if (!settings.fileMask.empty() || settings.excludeHidden) {
            const QFileInfo info(QString::fromStdString(path.string()));
            if (!included(info.filePath(), info.isDir(), info.size(), info.lastModified().toMSecsSinceEpoch(), error)) {
              if (!error.empty()) return false;
              if (info.isDir()) it.disable_recursion_pending();
              continue;
            }
          }
          if (!copy(path, to / path.lexically_relative(from))) return false;
        }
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
    if ((download || upload || folder) && (settings.newerOnly || settings.excludeHidden || !settings.fileMask.empty()))
      return "partial: filtered copy, source retained";
    const QFileInfo file(source);
    if (checkpoint()) return "cancelled";
    ok = download ? engine::remoteDelete(src, &error, true)
                  : engine::localDelete(file.path().toStdString(), file.fileName().toStdString(), &error);
    return ok ? QString("done") : "partial: copied, source removal failed: " + QString::fromStdString(error);
  }
};
}
