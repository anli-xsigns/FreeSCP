#include "../scpretry.h"
#include <QCoreApplication>
#include <QSettings>
#include <QTemporaryDir>
#include <QFile>
#include <stdexcept>

using directorySync::ScpRetryStore;
#define CHECK(expr) do { if (!(expr)) { qCritical("Line %d: %s", __LINE__, #expr); return 1; } } while (false)

int main(int argc, char ** argv)
{
  QCoreApplication app(argc, argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid());
  app.setOrganizationName("FreeSCPTests");
  app.setApplicationName("scpretry");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());

  const std::string local = "/left/sub/data", remote = "/right/sub/data";
  const std::int64_t total = 5LL * 1024 * 1024 * 1024;
  ScpRetryStore writer("pair"), retry("pair"), other("another");
  writer.started(false, local, total);
  retry.reload();
  other.reload();
  CHECK(retry.pending() && !other.pending());
  CHECK(retry.direction(local, remote, total, 3) == 1);
  CHECK(retry.direction(local, remote, total, total) == 0);
  CHECK(retry.direction(local, remote, total, total + 1) == 0);
  CHECK(retry.direction(local, remote, total - 1, 3) == 0);
  CHECK(retry.direction("/left/other/data", remote, total, 3) == 0);
  retry.completed(); // merely opening the preview must preserve the record
  retry.reload();
  CHECK(retry.pending());
  writer.started(true, remote, total);
  retry.reload();
  CHECK(retry.direction(local, remote, 0, total) == -1);
  CHECK(retry.direction(local, remote, total, 3) == 0);
  CHECK(retry.direction(local, "/right/other/data", 0, total) == 0);
  writer.completed();
  retry.reload();
  CHECK(!retry.pending());

  const auto a = tmp.filePath("local");
  auto write = [](const QString & name, const QByteArray & data) {
    QFile file(name);
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size();
  };
  const QByteArray prefix(256 * 1024 + 1, 'a');
  const auto full = prefix + "suffix";
  directorySync::ScpPartial match{a.toStdString(), "/remote", full.size(), prefix.size()};
  bool drained = false;
  auto verify = [&](const QByteArray & data, int split = 0) {
    drained = false;
    try {
      match.verify([&](const directorySync::VerificationSink & sink) {
        sink(data.constData(), split);
        sink(data.constData() + split, data.size() - split);
        drained = true;
      });
    } catch (const std::runtime_error &) { return false; }
    return true;
  };
  CHECK(write(a, full) && verify(prefix));
  CHECK(!verify(prefix.chopped(1) + "b", 17) && drained);
  CHECK(!verify(prefix.chopped(1)));
  CHECK(!verify(prefix + "x"));
  CHECK(write(a, full + "x") && !verify(prefix));
  std::swap(match.localSize, match.remoteSize);
  CHECK(write(a, prefix) && verify(full, 123));
  CHECK(verify(prefix + "change", prefix.size()));
  CHECK(!verify(full.chopped(1)));
  CHECK(!verify("b" + full.mid(1), 1) && drained);
  CHECK(QFile::remove(a) && !verify(full));
  return 0;
}
