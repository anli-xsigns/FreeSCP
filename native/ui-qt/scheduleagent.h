#pragma once
#include "portable.h"
#include "translations.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <unistd.h>

namespace scheduleAgent {
inline QString key(QString id) { return "backgroundSchedules/"+id; }
inline bool allowed(QString id,QByteArray binding) {
  if (portable::active()) return false;
  return binding.size()==64 && QSettings().value(key(id)).toByteArray()==binding;
}
inline QStringList paths() {
#ifdef Q_OS_MACOS
  return {QDir::homePath()+"/Library/LaunchAgents/org.freescp.schedule.plist"};
#else
  const auto base=QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)+"/systemd/user/freescp-schedule.";
  return {base+"service",base+"timer"};
#endif
}
inline QList<QByteArray> definitions() {
  QString binary=QCoreApplication::applicationFilePath();
#ifdef Q_OS_MACOS
  return {QString("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<plist version=\"1.0\"><dict><key>Label</key><string>org.freescp.schedule</string>"
    "<key>ProgramArguments</key><array><string>%1</string><string>--schedule-tick</string></array>"
    "<key>LimitLoadToSessionType</key><string>Aqua</string>"
    "<key>StartInterval</key><integer>30</integer><key>RunAtLoad</key><true/>"
    "</dict></plist>\n").arg(binary.toHtmlEscaped()).toUtf8()};
#else
  if (!qEnvironmentVariableIsEmpty("APPIMAGE")) binary=qEnvironmentVariable("APPIMAGE");
  if (!QDir::isAbsolutePath(binary) || binary.contains('\n') || binary.contains('\r')) return {};
  binary.replace("\\","\\\\").replace("\"","\\\"").replace("%","%%").replace("$","$$");
  return {QString("[Unit]\nDescription=FreeSCP scheduled sync\nPartOf=graphical-session.target\n"
    "[Service]\nType=oneshot\nExecStart=\"%1\" --schedule-tick\n").arg(binary).toUtf8(),
    QByteArray("[Unit]\nDescription=FreeSCP schedule timer\nPartOf=graphical-session.target\n"
    "[Timer]\nOnActiveSec=2s\nOnUnitInactiveSec=25s\nAccuracySec=1s\n"
    "[Install]\nWantedBy=graphical-session.target\n")};
#endif
}
inline bool installed() {
  if (portable::active()) return false;
  for (const auto &path:paths()) if (!QFileInfo(path).isFile()) return false;
  return true;
}
inline bool control(bool enable) {
#ifdef FREESCP_SYNC_TEST
  return QDir::homePath()==qEnvironmentVariable("SYNC_ROOT") &&
         QFileInfo(QDir::homePath()+"/.sync-test").isFile();
#else
  QProcess command;
#ifdef Q_OS_MACOS
  const auto domain="gui/"+QString::number(getuid());
  command.start("/bin/launchctl",{enable?"bootstrap":"bootout",domain,paths().first()});
#else
  command.start("/usr/bin/systemctl",{"--user",enable?"enable":"disable","--now","freescp-schedule.timer"});
#endif
  return command.waitForFinished(15000) && command.exitStatus()==QProcess::NormalExit && !command.exitCode();
#endif
}
inline bool configure(bool enable) {
  if (portable::active()) return false;
  const auto files=paths();
  const auto contents=definitions();
  if (contents.size()!=files.size()) return false;
#ifdef FREESCP_SYNC_TEST
  if (!control(false)) return false;
  for (const auto &file:files)
    if (!file.startsWith(QDir::homePath()+"/")) return false;
#endif
  if (!enable || installed()) {
    for (int i=0;i<files.size();++i) {
      QFile f(files[i]);
      if (QFileInfo(f).isSymLink() || !f.open(QIODevice::ReadOnly) || f.readAll()!=contents[i]) return false;
    }
    if (enable) return true;
    QSettings settings;
    settings.remove("backgroundSchedules");
    settings.sync();
    if (settings.status()!=QSettings::NoError || !control(false)) return false;
    for (const auto &file:files) if (!QFile::remove(file)) return false;
    return true;
  }
  QStringList created;
  for (int i=0;i<files.size();++i) {
    QFile f(files[i]);
    if (!QDir().mkpath(QFileInfo(f).absolutePath()) ||
        !f.open(QIODevice::WriteOnly|QIODevice::NewOnly)) break;
    created.append(files[i]);
    if (!f.setPermissions(QFile::ReadOwner|QFile::WriteOwner) ||
        f.write(contents[i])!=contents[i].size() || !f.flush()) {
      for (const auto &path:created) QFile::remove(path);
      return false;
    }
  }
  if (created.size()==files.size() && control(true)) return true;
  for (const auto &path:created) QFile::remove(path);
  return false;
}
}
