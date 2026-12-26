#pragma once
#include "buildinfo.h"
#include "sessionlogs.h"
#include <QUuid>
#include <openssl/opensslv.h>
#include <QCheckBox>
#include <QLabel>
#include <QOperatingSystemVersion>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QSet>
#include <QVBoxLayout>

namespace diagnostics {
constexpr qint64 limit=16384;
inline QString excerpt(const QString &path) {
  const auto missing=FscText::tr("Session log unavailable.");
  // Accept complete records from our own format. Never export an arbitrary
  // message, path, server response, or even a timestamp from disk.
  const int fd=::open(QFile::encodeName(path),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
  if (fd<0) return missing;
  auto close=qScopeGuard([&]{::close(fd);});
  struct stat info{};
  QFile file;
  if (::fstat(fd,&info) || !S_ISREG(info.st_mode) || info.st_uid!=getuid() || info.st_nlink!=1 ||
      !file.open(fd,QIODevice::ReadOnly) || file.readLine(64)!="FreeSCP session log v1\n") return missing;
  const auto offset=std::max<qint64>(file.pos(),info.st_size-limit);
  const bool truncated=offset>file.pos();
  if (truncated && !file.seek(offset-1)) return missing;
  const auto data=file.read(limit+1);
  if (file.error()!=QFileDevice::NoError) return missing;
  static const QSet<QByteArray> allowed{
    "logging enabled","application started","shutdown","connection started","connected",
    "connection failed or cancelled","reconnect","connection lost","engine error",
    "authentication prompt","server question","question handled","connection progress",
    "upload started","download started","delete started","interface event","engine event",
    "upload completed","upload failed","upload progress","download completed","download failed",
    "download progress","delete completed","delete failed","delete progress"};
  QStringList events;
  const auto lines=data.split('\n');
  for (int i=truncated?1:0;i+1<lines.size();++i) {
    const auto &line=lines.at(i);
    if (line.size()<26 || line[24]!=' ' || !allowed.contains(line.mid(25))) continue;
    const auto date=QDateTime::fromString(QString::fromLatin1(line.left(24)),Qt::ISODateWithMs);
    if (date.isValid()) events.append(QString::fromLatin1(line.mid(25)));
  }
  if (events.isEmpty()) events.append(missing);
  if (truncated) events.prepend(FscText::tr("Log shortened to the last 16 KiB."));
  return events.join('\n');
}
inline QString summary() {
  return QStringLiteral("FreeSCP " FREESCP_VERSION "\nBuild: " FSC_BUILD " (" FSC_CHANNEL ")\n")
    +QOperatingSystemVersion::current().name()+" "+QSysInfo::kernelVersion()+" "+QSysInfo::buildCpuArchitecture();
}
inline QString save(const QString &folder,const QString &preview,bool crash=false) {
  if (folder.isEmpty() || !QDir::isAbsolutePath(folder) || !QFileInfo(folder).isDir()) return {};
  const auto path=QDir(folder).filePath((crash?"FreeSCP-crash-":"FreeSCP-diagnostics-")+QUuid::createUuid().toString(QUuid::WithoutBraces)+".txt");
  QSaveFile file(path);
  file.setDirectWriteFallback(false);
  // Buffered Qt writes can report full success on a short final flush.
  if (!file.open(QIODevice::WriteOnly|QIODevice::Unbuffered) || !file.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner)) return {};
  const auto bytes=preview.toUtf8();
  if (file.write(bytes)!=bytes.size() || !file.flush() || file.size()!=bytes.size() ||
      ::fsync(file.handle())!=0) {
    file.cancelWriting();
    return {};
  }
  if (!file.commit()) return {};
  return path;
}
inline void show(QWidget *parent) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Diagnostic package"));
  dialog.resize(600,500);
  QVBoxLayout layout(&dialog);
  QLabel info(FscText::tr("Only the preview is saved as a local text file. Nothing is sent."));
  info.setWordWrap(true);
  layout.addWidget(&info);
  QCheckBox runtime(FscText::tr("Runtime details")),logging(FscText::tr("Logging status")),
            events(FscText::tr("Include sanitized session events"));
  runtime.setChecked(true);
  QPlainTextEdit preview;
  preview.setReadOnly(true);
  auto refresh=[&] {
    QStringList text{summary()};
    if (runtime.isChecked()) text<<QString("Qt %1\n%2").arg(qVersion(),OPENSSL_VERSION_TEXT);
    if (logging.isChecked()) text<<FscText::tr("Logging level: %1").arg(sessionLogs::writer().level());
    if (events.isChecked()) text<<excerpt(sessionLogs::writer().path());
    preview.setPlainText(text.join("\n\n"));
  };
  for (auto *check:{&runtime,&logging,&events}) {
    layout.addWidget(check);
    QObject::connect(check,&QCheckBox::toggled,&dialog,refresh);
  }
  refresh();
  layout.addWidget(&preview);
  QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  layout.addWidget(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,[&]{
    const auto folder=QFileDialog::getExistingDirectory(&dialog,FscText::tr("Choose output folder"));
    if (folder.isEmpty()) return;
    const auto path=save(folder,preview.toPlainText());
    if (path.isEmpty()) QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Could not save the diagnostic package."));
    else {
      QMessageBox::information(&dialog,dialog.windowTitle(),QFileInfo(path).fileName());
      dialog.accept();
    }
  });
  dialog.exec();
}
}
