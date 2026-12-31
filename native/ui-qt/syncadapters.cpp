#include "historyadapters.h"
#include "syncadapters.h"
#include "enginebridge.h"
#include <QTemporaryDir>
#include <QCryptographicHash>
#include "scpretry.h"
#include <stdexcept>

namespace directorySync {
namespace {
namespace fs = std::filesystem;

static fs::path readForVerification(const fs::path & path, const QTemporaryDir & tmp,
                                    const VerificationSink & sink = {})
{
  std::string error;
  if (!tmp.isValid() || !engine::syncReadRemoteFile(path.string(), tmp.path().toStdString(), error, sink))
    throw std::runtime_error("Could not verify " + path.string() + ": " + error);
  return fs::path(tmp.path().toStdString()) / path.filename();
}

static void streamForVerification(const fs::path & path, const VerificationSink & sink)
{
  QTemporaryDir tmp;
  readForVerification(path, tmp, sink);
  // SCP creates an empty placeholder. SFTP streams directly to OnTransferOut.
  for (const auto & entry : fs::directory_iterator(tmp.path().toStdString())) {
    if (!fs::is_regular_file(entry.symlink_status()) || entry.file_size() != 0)
      throw std::runtime_error("Verification unexpectedly wrote file data.");
  }
}

class EngineBackend final : public RemoteBackend {
  ScpRetryStore retry;
public:
  explicit EngineBackend(const QString & pairKey) : retry(pairKey) {}

  std::vector<SyncItem> collect(const std::string & left, const std::string & right,
                                        const Options & options) override
  {
    std::string error;
    retry.reload();
    std::vector<std::string> selected;
    if (options.selection) for (const auto &name:*options.selection) selected.push_back(name.toStdString());
    auto items = engine::synchronizeCollect(left, right, int(options.direction), options.mirrorDeletes(),
                                             &error, true, options.remoteMasks().toStdString(), &retry,
                                             options.selection?&selected:nullptr);
    if (!error.empty()) throw std::runtime_error(error);
    return items;
  }

  void markDeletion(int index, bool remote) override
  {
    if (!engine::syncMarkDeletion(index, remote))
      throw std::runtime_error("Checklist changed. Compare again.");
  }

  std::function<void()> retryCheck() const override
  {
    if (!retry.partial()) return {};
    return [match = *retry.partial()] {
      match.verify([&](const VerificationSink & sink) {
        streamForVerification(match.remote, sink);
      });
    };
  }

  void moveFile(const SyncItem &item) override
  {
    std::string error;
    if (!engine::syncMoveFile(item,error))
      throw std::runtime_error(error.empty()?"Move failed. Compare again.":error);
  }

  void apply() override
  {
    std::string error;
    if (!engine::synchronizeApply(&error, &retry)) throw std::runtime_error(error);
    retry.completed();
  }

  void release() noexcept override { engine::synchronizeRelease(); }

  Policy policy() const override
  {
    const auto settings = engine::transferSettings();
    return {engine::syncCanRemoveFolders() && settings.fileMask.empty(), settings.excludeHidden};
  }

  syncHistory::Listing list(const fs::path & path) override
  {
    std::string error;
    syncHistory::Listing result;
    for (const auto & f : engine::listRemoteDir(path.string(), &error, true)) {
      if (!f.isParent) result.emplace(f.name, syncHistory::File{f.isDir, f.isLink, f.size, f.mtimeSecs});
    }
    if (!error.empty()) throw std::runtime_error(error);
    return result;
  }

  QString digest(const fs::path & path) override
  {
    if (engine::syncCanStreamVerification()) {
      QCryptographicHash hash(QCryptographicHash::Sha256);
      streamForVerification(path, [&](const char *data, std::size_t size) {
        hash.addData(QByteArray::fromRawData(data, static_cast<qsizetype>(size)));
      });
      return QString::fromLatin1(hash.result().toHex());
    }
    QTemporaryDir tmp;
    return syncHistory::digest(readForVerification(path, tmp));
  }

  void remove(const fs::path & path, bool directory) override
  {
    std::string error;
    if (!engine::syncRemoveEntry(path.string(), directory, error))
      throw std::runtime_error("Could not remove " + path.string() + ": " + error);
  }
};
} // namespace

std::unique_ptr<RemoteBackend> engineBackend(const QString & pairKey) { return std::make_unique<EngineBackend>(pairKey); }
} // namespace directorySync
