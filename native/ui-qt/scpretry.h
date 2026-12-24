#pragma once
#include "enginebridge.h"
#include "prefixcomparison.h"
#include <QString>
#include <filesystem>
#include <optional>

namespace directorySync {
// Paths are kept in memory for one comparison, never persisted in the retry record.
struct ScpPartial {
  std::filesystem::path local, remote;
  std::int64_t localSize, remoteSize;
  void verify(const RemoteRead & readRemote) const;
};

// SCP transfers one file at a time, directly to the destination name.
class ScpRetryStore final : public engine::ScpRetry {
public:
  explicit ScpRetryStore(const QString & pairKey);
  void reload();
  bool pending() const override { return size > 0; }
  int direction(const std::string & local, const std::string & remote,
                std::int64_t localSize, std::int64_t remoteSize) override;
  const std::optional<ScpPartial> & partial() const { return match; }
  void started(bool download, const std::string & path, std::int64_t size) override;
  void completed();

private:
  std::optional<ScpPartial> match;
  QString key;
  QByteArray source;
  std::int64_t size = 0;
  bool download = false;
  std::string active;
};
}
