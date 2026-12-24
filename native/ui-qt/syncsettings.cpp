#include "syncsettings.h"
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <stdexcept>
#include <utility>

namespace directorySync {
namespace {
class SettingsStore final : public BaselineStore {
  const QString key;
public:
  explicit SettingsStore(QString key) : key(std::move(key)) {}
  bool contains() const override { return QSettings().contains(key); }

  QByteArray read() const override
  {
    QSettings prefs;
    prefs.sync();
    if (prefs.status() != QSettings::NoError) throw std::runtime_error("Could not read sync history.");
    if (!prefs.contains(key)) return {};
    const auto bytes = prefs.value(key).toByteArray();
    if (bytes.isEmpty())
      throw std::runtime_error("Saved sync history is empty. Reset sync history before comparing again.");
    return bytes;
  }

  void clear() override
  {
    QSettings prefs;
    prefs.remove(key);
    prefs.sync();
    if (prefs.status() != QSettings::NoError) throw std::runtime_error("Could not clear sync history.");
  }

  void save(const QByteArray & snapshot) override
  {
    QSettings prefs;
    prefs.setValue(key, snapshot);
    prefs.sync();
    if (prefs.status() != QSettings::NoError) throw std::runtime_error("Could not save sync history.");
  }
};

QString syncKey(const QString & kind, const QJsonArray & identity)
{
  // Existing installations use the compact JSON representation, including field order.
  const auto bytes = QJsonDocument(identity).toJson(QJsonDocument::Compact);
  return "sync/" + kind + "/" + QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}
}

Profile Profile::remote(const engine::ConnectOptions & o, const QString & protocol)
{
  const auto endpoint = syncKey("connections", {protocol, QString::fromStdString(o.host).toLower(),
                                               o.port, QString::fromStdString(o.user), o.tls});
  return {o.siteId.empty() ? endpoint : "sync/sites/" + QString::fromStdString(o.siteId), endpoint};
}

Profile Profile::local(const QString & left, const QString & right)
{
  return {syncKey("local", {QDir::cleanPath(left), QDir::cleanPath(right)}), "local"};
}

QString Profile::historyKey(const QString & left, const QString & right) const
{
  return key + "/" + syncKey("history", {endpoint, QDir::cleanPath(left), QDir::cleanPath(right)});
}

bool Profile::hasHistory(const QString & key)
{
  if (key.isEmpty()) return false;
  QSettings settings;
  settings.beginGroup(key + "/sync/history");
  return !settings.childKeys().isEmpty();
}

bool Profile::clearHistory(const QString & key)
{
  if (key.isEmpty()) return false;
  QSettings settings;
  settings.remove(key + "/sync/history");
  settings.sync();
  return settings.status() == QSettings::NoError && !hasHistory(key);
}

Options loadOptions(const QString & key)
{
  QSettings prefs;
  const auto fallback = prefs.value("sync/exclude", ".DS_Store");
  prefs.beginGroup(key);
  Options options;
  options.direction = Direction(qBound(0, prefs.value("direction", 0).toInt(), 2));
  options.deleteOneWay = prefs.value("deleteMissing", false).toBool();
  options.trackDeletes = prefs.value("trackDeletes", false).toBool();
  options.exclusions = prefs.value("exclude", fallback).toString().split(';', Qt::SkipEmptyParts);
  for (auto & mask : options.exclusions) mask = mask.trimmed();
  return options;
}

void saveOptions(const QString & key, const Options & options)
{
  if (key.isEmpty()) return;
  QSettings prefs;
  prefs.beginGroup(key);
  prefs.setValue("direction", int(options.direction));
  prefs.setValue("exclude", options.exclusions.join("; "));
  prefs.setValue("deleteMissing", options.deleteOneWay);
  prefs.setValue("trackDeletes", options.trackDeletes);
  prefs.sync();
}

std::unique_ptr<BaselineStore> settingsStore(const QString & key)
{
  if (key.isEmpty()) return {};
  return std::make_unique<SettingsStore>(key);
}
} // namespace directorySync
