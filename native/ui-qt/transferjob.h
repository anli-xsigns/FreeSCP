#pragma once
#include "writeguard.h"
#include "enginebridge.h"
#include "transfermetadata.h"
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
#include <QTemporaryFile>
#include <QCryptographicHash>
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
  std::shared_ptr<std::mutex> pump=ftpTransfer::primary;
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
    std::unique_lock<std::mutex> socket(*pump, std::defer_lock);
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

enum class Decision { Ask, Overwrite, Skip, Cancel, Rename, Newer, Resume, Append };
struct ReviewedConflict {
  Metadata source,target,shown;
  Decision action=Decision::Ask;
  QString path;
};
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

struct FileReport {
  struct Entry {
    QString target;
    Metadata from;
    qint64 bytes=0,stamp=0;
    int attempts=0;
    QString outcome="Pending";
  };
  QMap<QString,Entry> entries;
  bool incomplete=false;
  void event(QString path,qint64 bytes) {
    auto it=entries.find(QDir::cleanPath(path));
    if (it==entries.end() || it->outcome=="Skipped") return;
    if (bytes<0) {
      ++it->attempts;
      it->outcome="Failed";
      it->bytes=0;
    } else {
      it->outcome="Success";
      it->bytes=bytes;
    }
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
  int retries = 0;
  qint64 retryAt = 0, firstFailure = 0, modified = 0;
  bool sftp = false;
  qint64 ftpOffset=0,verifiedOffset=0;
  QByteArray appendExpected;
  qint64 appendSize=0;
  QString site, endpoint, server;
  bool restored = false, interrupted = false, folder = false;
  bool deferred=false;
  QByteArray sourceHash;
  qint64 earliest=0;
  bool promised = false, pasted = false;
  ServerCopy relay;
  std::shared_ptr<QTemporaryDir> staging;
  qint64 started = 0;
  int historyAttempts = 0;
  bool manualRetry = false;
  qint64 startAt=0;
  QString scheduleId;
  bool backgroundStart=false,scheduledHold=false;
  QString verification;
  QString deliveryTarget;
  std::shared_ptr<std::atomic<qint64>> historyBytes = std::make_shared<std::atomic<qint64>>(0);
  std::shared_ptr<ConflictRules> rules = std::make_shared<ConflictRules>();
  quint64 batch = 0;
  int conflictNumber = 0;
  std::shared_ptr<FileReport> report;
  QString reportOrigin;
  qint64 sourceChange=0;
  Metadata approvedTarget;
  std::shared_ptr<const ReviewedConflict> reviewed; // a single run, never persisted
  quint64 localTab = 0; // process-local, never restored from disk
  QByteArray editorExpected;
  bool replaceLocal = false; // only after resolving a conflict for this destination
  bool conflicts(const Job & other) const {
    auto overlaps = [](const QString & path, const QString & otherPath) {
      const auto a = QDir::cleanPath(path).normalized(QString::NormalizationForm_D).toCaseFolded(),
                 b = QDir::cleanPath(otherPath).normalized(QString::NormalizationForm_D).toCaseFolded();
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
    if (engine::insideSource(from.string(), to.parent_path().string())) return false;
    auto copy = [&](const fs::path & src, const fs::path & dst) {
      const bool replace = replaceLocal && (dst == to || folder);
      const auto status = fs::symlink_status(dst);
      if (fs::is_symlink(status) || (!replace && fs::exists(status))) return false;
      if (checkpoint() || !writeGuard::allow(false,dst.string(),&error)) return false;
      if (fs::is_symlink(src)) {
        fs::copy_symlink(src, dst);
        return true;
      }
      if (fs::is_directory(src)) {
        return fs::create_directory(dst, src) || (replace && fs::is_directory(fs::symlink_status(dst)));
      }
      if (!fs::is_regular_file(src)) return false;
      QFile input(QString::fromStdString(src.string()));
      const auto name = QString::fromStdString(dst.string());
      QSaveFile existing(name);
      QTemporaryFile fresh(QFileInfo(name).path()+"/.freescp-XXXXXX");
      QFileDevice &output = replace ? static_cast<QFileDevice &>(existing) : static_cast<QFileDevice &>(fresh);
      if (!input.open(QIODevice::ReadOnly) || !(replace ? existing.open(QIODevice::WriteOnly) : fresh.open())) return false;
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
        if (!n) {
          if (checkpoint()) return false;
          if (replace) return existing.commit();
          // Publish only if the name is still free, even after a long copy.
          if (!fresh.flush()) return false;
          const auto temp = fresh.fileName();
          fresh.close();
          if (fresh.error()!=QFileDevice::NoError) return false;
          const int result = engine::renameToNew(temp.toStdString(), dst.string());
          if (result) { error=std::error_code(result,std::generic_category()).message(); return false; }
          fresh.setAutoRemove(false);
          return true;
        }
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
          const auto name=QString::fromStdString(path.string());
          const auto start=historyBytes->load();
          if (report) report->event(name,-1);
          const auto ok=copy(path, to / path.lexically_relative(from));
          if (report && report->entries.contains(name)) {
            report->entries[name].bytes=historyBytes->load()-start;
            if (ok) report->event(name,historyBytes->load()-start);
          }
          if (!ok) return false;
        }
      return true;
    } catch (const fs::filesystem_error & e) {
      error = e.code().message();
      return false;
    }
  }

  bool ftpCandidate(qint64 length,qint64 total) const {
    return pause->ftp && !folder && !move && !editor && !relay.to && (upload!=download) &&
      settings.mode==0 && !settings.fileNameCase && settings.targetName.empty() &&
      QFileInfo(source).fileName()==QFileInfo(destination).fileName() &&
      length>0 && length<total;
  }
  QString resumeVerified(const std::function<bool()> &checkpoint) const {
    if (!ftpCandidate(ftpOffset,size) || session!=engine::activeSessionId()) return "failed: FTP target changed";
    const auto local=upload?source:destination;
    const auto remote=upload?destination:source;
    auto digest=[&](const QString &path,qint64 length) {
      QFile f(path);
      if (QFileInfo(path).isSymLink() || !QFileInfo(path).isFile() || !f.open(QIODevice::ReadOnly)) return QByteArray();
      QCryptographicHash hash(QCryptographicHash::Sha256);
      while (length>0) {
        if (checkpoint()) return QByteArray();
        const auto block=f.read(qMin<qint64>(length,256*1024));
        if (block.isEmpty()) return QByteArray();
        hash.addData(block);
        length-=block.size();
      }
      return hash.result();
    };
    auto remoteCopy=[&](QTemporaryDir &dir) {
      engine::TransferSettings binary;
      binary.resume=2;
      std::string error;
      if (!dir.isValid() || !engine::downloadFromRemote(remote.toStdString(),dir.path().toStdString(),&error,false,&binary))
        return QString();
      return dir.filePath(QFileInfo(remote).fileName());
    };
    auto unchanged=[&] {
      if (!modified) return false;
      if (upload) return QFileInfo(source).lastModified().toMSecsSinceEpoch()==modified;
      std::string error;
      const QFileInfo info(source);
      for (const auto &e:engine::listRemoteDir(info.path().toStdString(),&error,true))
        if (QString::fromStdString(e.name)==info.fileName())
          return error.empty() && !e.isLink && !e.isDir && e.mtimeSecs==modified && e.size==size;
      return false;
    };
    if (!unchanged()) return "failed: FTP source changed";
    QTemporaryDir before;
    const auto copy=remoteCopy(before);
    const auto original=upload?local:copy;
    const auto part=upload?copy:local;
    const auto expected=digest(original,size);
    const auto prefix=digest(part,ftpOffset);
    if (copy.isEmpty() || prefix.isEmpty() || expected.isEmpty() || QFileInfo(original).size()!=size ||
        QFileInfo(part).size()!=ftpOffset || prefix!=digest(original,ftpOffset) || !unchanged() ||
        checkpoint()) return "failed: FTP partial file or source changed";
    std::string error;
    if (!engine::resumeFtp(session,upload,source.toStdString(),QFileInfo(destination).path().toStdString(),
                           settings,ftpOffset,error))
      return "failed: "+QString::fromStdString(error.empty()?"FTP restart incomplete":error);
    QTemporaryDir after;
    const auto final=upload?remoteCopy(after):local;
    if (final.isEmpty() || QFileInfo(final).size()!=size || digest(final,size)!=expected ||
        (upload && digest(local,size)!=expected)) return "failed: FTP content verification failed";
    return "done";
  }

  QString execute(int handle, const std::function<bool()> & checkpoint) const {
    const auto & cancel = *cancelled;
    if (checkpoint()) return "cancelled";
    if (!writeGuard::allow(upload,destination.toStdString()) ||
        (move && !writeGuard::allow(download,source.toStdString()))) return QString("failed: ")+writeGuard::denied;
    if (ftpOffset>0) {
      const auto result=resumeVerified(checkpoint);
      return cancel.load()?QString("cancelled"):result;
    }
    const auto src = source.toStdString();
    const auto dir = QFileInfo(destination).path().toStdString();
    std::string error;
    auto options=settings;
    if (report) options.reportFile=[log=report](const std::string &path,std::int64_t bytes) {
      log->event(QString::fromStdString(path),bytes);
    };
    bool ok;
    if (download)
      ok = handle ? engine::downloadVia(handle, src, dir, &error, &options)
                  : engine::downloadFromRemote(src, dir, &error, false, &options);
    else if (upload)
      ok = handle ? engine::uploadVia(handle, src, dir, &error, &options)
                  : engine::uploadToRemote(src, dir, &error, editor, &options);
    else ok = copyLocal(checkpoint, error);
    if (cancel.load()) return "cancelled";
    if (!ok) return "failed: " + QString::fromStdString(error.empty() ? "copy unsuccessful" : error);
    if (!move || settings.verifyContent) return "done";
    return removeOriginal(checkpoint);
  }
  QString removeOriginal(const std::function<bool()> &checkpoint) const {
    std::string error;
    const auto src=source.toStdString();
    bool ok;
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
