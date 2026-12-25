#include "../syncsettings.h"
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>

using namespace directorySync;

#define CHECK(expr) do { if (!(expr)) { qCritical("Line %d: %s", __LINE__, #expr); return 1; } } while (false)

int main(int argc, char **argv)
{
  QCoreApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());
  app.setOrganizationName("FreeSCPTests");
  app.setApplicationName("syncoptions");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());

  // Fixed keys from the pre-extraction format. Changing field order loses history.
  engine::ConnectOptions connection;
  connection.host = "Test.Example";
  connection.user = "user";
  CHECK(Profile::remote(connection, "SCP").key ==
        "sync/connections/b655cb73c1df2f1406b1f46b096e6ef6ceb82b5b32fb39cc4100ccff7dd79bd0");
  connection.siteId = "sample";
  const auto profile = Profile::remote(connection, "SCP");
  CHECK(profile.key == "sync/sites/sample");
  const QString history = "sync/sites/sample/sync/history/845e748b7cf8c38e366d30ab1498de1e93c9af2a0a8e83c7e4171cbdd991985a";
  CHECK(profile.historyKey("/left/.", "/right") == history);
  const auto local = Profile::local("/left", "/right/");
  CHECK(local.key == "sync/local/41430c627783bd10496883e98f5a0d47ce4d0df335d67fb0f9a73cb41bcfa926");

  QSettings prefs;
  prefs.setValue(history, "baseline");
  prefs.setValue(local.historyKey("/left", "/right"), "other");
  prefs.setValue("sync/sites/sample/direction", 2);
  prefs.setValue("sync/sites/sample/deleteMissing", true);
  prefs.setValue("sync/sites/sample/trackDeletes", true);
  prefs.sync();
  CHECK(Profile::hasHistory(profile.key));
  auto options = loadOptions(profile.key);
  CHECK(options.direction == Direction::Both && options.useHistory() && !options.mirrorDeletes());
  CHECK(options.setExclusions(".DS_Store; *.tmp; cache/"));
  for (const auto *bad : {"partial; invalid/path", "./../bad", "./a//file", "/absolute", "./*/x", "./.", "./a/../b"})
    CHECK(!options.setExclusions(bad));
  CHECK(options.remoteMasks() == ".DS_Store; .DS_Store/; *.tmp; *.tmp/; cache/");
  options.direction = Direction::Download;
  saveOptions(profile.key, options);
  CHECK(Profile::clearHistory(profile.key));
  CHECK(!Profile::hasHistory(profile.key) && Profile::hasHistory(local.key));
  const auto saved = loadOptions(profile.key);
  CHECK(saved.direction == Direction::Download && saved.mirrorDeletes() && !saved.useHistory());
  CHECK(saved.trackDeletes && saved.exclusions == options.exclusions);
  return 0;
}
