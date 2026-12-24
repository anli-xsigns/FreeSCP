#include "scpretry.h"
#include <QCryptographicHash>
#include <QSettings>
#include <QFile>
#include <stdexcept>

namespace directorySync {
void ScpPartial::verify(const RemoteRead & readRemote) const
{
  namespace fs = std::filesystem;
  QFile left(QFile::decodeName(local.c_str()));
  const auto invalid = [&] {
    return std::runtime_error("Cannot verify interrupted SCP transfer: " + local.string() + ". Compare again.");
  };
  if (remoteSize < 0 || localSize < 0 || !fs::is_regular_file(fs::symlink_status(local)) ||
      !left.open(QIODevice::ReadOnly) || left.size() != localSize) throw invalid();

  const auto result = comparePrefix(localSize, remoteSize,
    [&](char *buffer, std::size_t size) { return left.read(buffer, size); }, readRemote);
  if (result == PrefixResult::Incomplete || left.size() != localSize) throw invalid();
  if (result == PrefixResult::Conflict)
    throw std::runtime_error("SCP retry conflict: " + local.string() +
      ". The partial file differs from the source. Both files were kept. "
      "Move the partial file outside the synchronized folders before comparing again.");
}

static QByteArray fingerprint(const QByteArray & path)
{
  return QCryptographicHash::hash(path, QCryptographicHash::Sha256).toHex();
}

ScpRetryStore::ScpRetryStore(const QString & pairKey)
{
  if (!pairKey.isEmpty())
    key = "sync/scpRetry/" + QString::fromLatin1(fingerprint(pairKey.toUtf8()));
}

void ScpRetryStore::reload()
{
  active.clear();
  match.reset();
  if (key.isEmpty()) return;
  const auto saved = QSettings().value(key).toMap();
  source = saved.value("source").toByteArray();
  download = saved.value("download").toBool();
  size = saved.value("size").toLongLong();
}

int ScpRetryStore::direction(const std::string & local, const std::string & remote,
                             std::int64_t localSize, std::int64_t remoteSize)
{
  const auto targetSize = download ? localSize : remoteSize;
  if (!pending() || targetSize < 0 || targetSize >= size || (download ? remoteSize : localSize) != size)
    return 0;
  if (source != fingerprint(QByteArray::fromStdString(download ? remote : local))) return 0;
  match = ScpPartial{local, remote, localSize, remoteSize};
  return download ? -1 : 1;
}

void ScpRetryStore::started(bool fromRemote, const std::string & path, std::int64_t bytes)
{
  if (key.isEmpty() || path.empty() || path == active || bytes <= 0) return;
  active = path;
  QSettings prefs;
  prefs.setValue(key, QVariantMap{{"source", fingerprint(QByteArray::fromStdString(path))},
                                  {"size", qlonglong(bytes)}, {"download", fromRemote}});
  prefs.sync();
}

void ScpRetryStore::completed()
{
  if (active.empty()) return;
  QSettings prefs;
  prefs.remove(key);
  prefs.sync();
  active.clear();
  match.reset();
  size = 0;
}
}
