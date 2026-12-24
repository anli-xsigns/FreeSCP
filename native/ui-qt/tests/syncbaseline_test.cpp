#include "../syncsettings.h"
#include "../syncsession.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSettings>
#include <QTemporaryDir>

using namespace directorySync;
#define CHECK(expr) do { if (!(expr)) { qCritical("Line %d: %s", __LINE__, #expr); return 1; } } while (false)

static bool invalidHistory(Session & session, const Options & options)
{
  try { session.compare(options); }
  catch (const std::runtime_error & error) {
    return QString::fromUtf8(error.what()).contains("Reset sync history");
  }
  return false;
}

int main(int argc, char ** argv)
{
  QCoreApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());
  app.setOrganizationName("FreeSCPTests");
  app.setApplicationName("syncbaseline");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());

  const auto left = tmp.filePath("left"), right = tmp.filePath("right");
  CHECK(QDir().mkpath(left) && QDir().mkpath(right));
  QFile source(left + "/file");
  CHECK(source.open(QIODevice::WriteOnly) && source.write("content") == 7);
  source.close();

  Options both;
  both.direction = Direction::Both;
  both.trackDeletes = true;
  const auto profile = Profile::local(left, right);
  const auto key = profile.historyKey(left, right);
  const auto run = [](const QString &, Session::Task task) { task(); };
  CHECK(!settingsStore({}));
  {
    auto store = settingsStore(key);
    CHECK(!store->contains() && store->read().isNull());
    Session first(left, right, nullptr, store.get(), run);
    auto initial = first.compare(both);
    CHECK(initial->items.size() == 1 && initial->historyDeletions == 0);
    first.apply(initial);
    CHECK(store->contains());
  }

  auto store = settingsStore(key);
  const QByteArray original = store->read();
  CHECK(!original.isEmpty());
  CHECK(source.remove());
  const auto remaining = right + "/file";
  Session reopened(left, right, nullptr, store.get(), run);
  const auto deletion = reopened.compare(both);
  CHECK(deletion->historyDeletions == 1);
  auto truncated = original;
  truncated.chop(3);
  for (const auto & bytes : {QByteArray(""), truncated, qCompress("{"), qCompress("[]"),
                             qCompress(R"({"file":{"left":"7/1"}})")}) {
    QSettings prefs;
    prefs.setValue(key, bytes);
    prefs.sync();
    CHECK(invalidHistory(reopened, both));
    bool stale = false;
    try { reopened.apply(deletion); }
    catch (const std::logic_error &) { stale = true; }
    CHECK(stale && QFile::exists(remaining));
    CHECK(prefs.contains(key) && prefs.value(key).toByteArray() == bytes);
  }

  CHECK(Profile::clearHistory(profile.key));
  auto restored = reopened.compare(both);
  CHECK(restored->historyDeletions == 0 && restored->items.size() == 1);
  CHECK(restored->items.front().action == Action::CopyLeft);
  reopened.apply(restored);
  CHECK(source.open(QIODevice::ReadOnly) && source.readAll() == "content");
  CHECK(store->contains() && reopened.compare(both)->items.empty());
  return 0;
}
