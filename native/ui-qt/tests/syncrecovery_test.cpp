#include "../syncsession.h"
#include "../syncsettings.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdlib>

using namespace directorySync;
#define CHECK(expr) do { if (!(expr)) { qCritical("Line %d: %s", __LINE__, #expr); return 1; } } while (false)

static void isolateSettings(const QString & root)
{
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root);
}

static bool put(const QString & path)
{
  QFile file(path);
  return file.open(QIODevice::WriteOnly | QIODevice::NewOnly) && file.write("content") == 7;
}

constexpr int interrupted = 42;

static int interruptUpload(const QString & root)
{
  isolateSettings(root);
  const auto left = root + "/left", right = root + "/right";
  auto store = settingsStore(Profile::local(left, right).historyKey(left, right));
  CHECK(store->contains() && !QFile::exists(right + "/new"));
  Session upload(left, right, nullptr, store.get(), [&](const QString &, Session::Task task) {
    task();
    // Stop inside the runner, before Session can finish or destructors can flush settings.
    if (QFile::exists(right + "/new")) std::_Exit(interrupted);
  });
  const auto preview = upload.compare(Options{});
  CHECK(preview->items.size() == 1 && preview->items.front().name == "new");
  upload.apply(preview);
  return 1;
}

int main(int argc, char ** argv)
{
  QCoreApplication app(argc, argv);
  app.setOrganizationName("FreeSCPTests");
  app.setApplicationName("syncrecovery");
  if (argc == 3 && app.arguments().at(1) == "--interrupt")
    return interruptUpload(app.arguments().at(2));

  QTemporaryDir tmp;
  CHECK(tmp.isValid());
  isolateSettings(tmp.path());
  const auto left = tmp.filePath("left"), right = tmp.filePath("right");
  CHECK(QDir().mkpath(left) && QDir().mkpath(right) && put(left + "/old"));
  const auto profile = Profile::local(left, right);
  const auto key = profile.historyKey(left, right);
  auto store = settingsStore(key);
  auto other = settingsStore(profile.historyKey(left, tmp.filePath("other")));
  other->save(qCompress("{}"));
  const auto run = [](const QString &, Session::Task task) { task(); };
  Options both;
  both.direction = Direction::Both;
  both.trackDeletes = true;
  {
    Session first(left, right, nullptr, store.get(), run);
    first.apply(first.compare(both));
    const auto original = store->read();
    CHECK(!original.isEmpty() && QFile::remove(left + "/old"));
    auto deletion = first.compare(both);
    CHECK(deletion->historyDeletions == 1);
    CHECK(put(left + "/new"));
    bool rejected = false;
    try { first.apply(deletion); }
    catch (const std::runtime_error &) { rejected = true; }
    CHECK(rejected && store->read() == original && QFile::exists(right + "/old"));
  }

  QProcess child;
  child.setProcessChannelMode(QProcess::ForwardedChannels);
  child.start(app.applicationFilePath(), {"--interrupt", tmp.path()});
  CHECK(child.waitForFinished(15000));
  CHECK(child.exitStatus() == QProcess::NormalExit && child.exitCode() == interrupted);
  CHECK(QFile::exists(right + "/new") && QFile::exists(right + "/old"));
  CHECK(store->read().isNull() && other->read() == qCompress("{}"));

  Session recovery(left, right, nullptr, store.get(), run);
  const auto preview = recovery.compare(both);
  CHECK(preview->historyDeletions == 0 && preview->items.size() == 1);
  CHECK(preview->items.front().action == Action::CopyLeft && preview->items.front().name == "old");
  recovery.apply(preview);
  QFile restored(left + "/old");
  CHECK(restored.open(QIODevice::ReadOnly) && restored.readAll() == "content");
  CHECK(store->contains() && recovery.compare(both)->items.empty());
  return 0;
}
