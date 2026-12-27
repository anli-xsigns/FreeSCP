#pragma once
#include "portable.h"
#include "protectedpaths.h"
#include "production.h"
#include "buildinfo.h"
#include "webhooks.h"
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QUuid>
#include <cstdio>

namespace commandLine {
inline void settingsScope()
{
  QCoreApplication::setOrganizationName(!qEnvironmentVariableIsEmpty("WINSCP_SETTINGS_ORG")
    ? qEnvironmentVariable("WINSCP_SETTINGS_ORG")
    : qgetenv("QT_QPA_PLATFORM")=="offscreen" ? QString("WinSCP-native-port-test") : QString("WinSCP-native-port"));
  QCoreApplication::setApplicationName("WinSCP");
  portable::scope();
  writeGuard::production=production::authorize;
  writeGuard::revoke=production::revoke;
  writeGuard::sessionAllowed=engine::sessionWriteAllowed;
  writeGuard::check=protectedPaths::check;
  writeGuard::safeDestination=protectedPaths::safeDestination;
}

inline bool requested(int argc,char **argv)
{
  // LaunchServices may supply a process serial number or restoration flags.
  for (int i=1;i<argc;++i) {
    const QByteArray arg(argv[i]);
    if (arg.startsWith("-psn_")) continue;
    if (arg=="-NSDocumentRevisionsDebugMode" || arg=="-ApplePersistenceIgnoreState") { ++i; continue; }
    if (arg.startsWith('-')) return true;
  }
  return false;
}

enum Exit { Ok=0, Usage=2, Missing=3, Ambiguous=4, Locked=5, Invalid=6, Connection=7, Conflict=8, Failed=9, Cancelled=10, Partial=11, Stale=12 };
struct Profile {
  Exit code;
  QString status;
  QString name;
};

inline Profile lookup(QString ref)
{
  const bool byId=ref.startsWith("id:");
  if (byId || ref.startsWith("name:")) ref.remove(0,byId?3:5);
  const QUuid id(ref);
  if (ref.trimmed().isEmpty() || (byId && id.isNull())) return {Usage,"usage",{}};
  QSettings db;
  if (db.status()!=QSettings::NoError) return {Invalid,"invalid",{}};
  if (db.value("security/locked").toBool() || !db.value("security/masterVerifier").toString().isEmpty())
    return {Locked,"locked",{}};
  db.beginGroup("sites");
  QStringList matches;
  for (const auto &site:db.childGroups()) {
    if (byId ? QUuid(db.value(site+"/siteId").toString())==id
             : site.normalized(QString::NormalizationForm_C).compare(ref.normalized(QString::NormalizationForm_C),Qt::CaseInsensitive)==0) matches.append(site);
  }
  if (matches.isEmpty()) return {Missing,"missing",{}};
  if (matches.size()!=1) return {Ambiguous,"ambiguous",{}};
  db.beginGroup(matches.first());
  for (auto key:{"pass","proxyPass","tunnelPass"}) {
    const auto stored=db.value(key).toString();
    if (stored.startsWith("enc:") || stored.startsWith("keychain:")) return {Locked,"locked",{}};
  }
  const auto port=db.value("port",22).toInt();
  bool valid=false;
  const auto protocol=db.value("protocol",0).toInt(&valid);
  if (!valid || protocol<0 || protocol>4 || port<1 || port>65535 ||
      db.value("host").toString().trimmed().isEmpty()) return {Invalid,"invalid",{}};
  return {Ok,"ready",matches.first()};
}

struct Result {
  Exit code;
  QString status;
  QJsonObject info;
};
Result tickSchedules();
Result syncProfile(const QStringList &args);
Result transferFiles(const QStringList &args);

inline int run(int argc,char **argv)
{
  // Validate original arguments before Qt can consume framework switches.
  QStringList args;
  for (int i=1;i<argc;++i) args.append(QString::fromLocal8Bit(argv[i]));
  int count=1;
  QCoreApplication core(count,argv);
  settingsScope();
#ifdef FREESCP_SYNC_TEST
  const auto root=qEnvironmentVariable("SYNC_ROOT");
  if (!QDir::isAbsolutePath(root) || !QFileInfo(root+"/.sync-test").isFile()
      || qgetenv("FREESCP_KEYCHAIN")!="off") return Usage;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,root);
  portable::scope();
  writeGuard::production=production::authorize;
  writeGuard::revoke=production::revoke;
  writeGuard::sessionAllowed=engine::sessionWriteAllowed;
  writeGuard::check=protectedPaths::check;
  writeGuard::safeDestination=protectedPaths::safeDestination;
#endif
  webhooks::initialize(true);
  const bool json=args.contains("--json") || args.value(0)=="--sync";
  if (!args.isEmpty() && args.last()=="--json") args.removeLast();
  auto report=[&](Exit code,QString status,QString message={},QJsonObject info={}) {
    info.insert("schema",1);
    info.insert("code",int(code));
    info.insert("status",status);
    const auto line=json ? QJsonDocument(info).toJson(QJsonDocument::Compact)
                         : (message.isEmpty()?status:message).toUtf8();
    std::fprintf(json || code==Ok ? stdout:stderr,"%s\n",line.constData());
    return int(code);
  };
  if (args==QStringList{"--help"} || args==QStringList{"-h"}) {
    const QString usage="FreeSCP --help | --version | --check-profile NAME|name:NAME|id:UUID [--json]\n"
                        "FreeSCP --upload|--download PROFILE SOURCE TARGET [--overwrite] [--execute] [--json]\n"
                        "FreeSCP --sync PROFILE [--execute PLAN [--allow-delete]] [--json]";
    return report(Ok,"help",usage,{{"usage",usage}});
  }
  if (args==QStringList{"--version"})
    return report(Ok,"version","FreeSCP " FREESCP_VERSION " (" FSC_BUILD ", " FSC_REVISION ")",
                  {{"version",FREESCP_VERSION},{"build",FSC_BUILD},{"revision",FSC_REVISION},{"channel",FSC_CHANNEL}});
  if (args.size()==2 && args.first()=="--check-profile" && !args.last().startsWith('-')) {
    const auto match=lookup(args.last());
    return report(match.code,match.status);
  }
  if (args==QStringList{"--schedule-tick"}) {
    if (portable::active()) return Usage;
    const auto result=tickSchedules();
    return report(result.code,result.status,{},result.info);
  }
  if (args.value(0)=="--sync") {
    const auto result=syncProfile(args);
    const auto data=QJsonDocument(result.info).toJson(QJsonDocument::Compact);
    return report(result.code,result.status,result.status+" "+QString::fromUtf8(data),result.info);
  }
  if (args.value(0)=="--upload" || args.value(0)=="--download") {
    const auto result=transferFiles(args);
    const auto &data=result.info;
    QString text=result.status;
    if (!data.isEmpty())
      text+=QString(" %1 %2 %3 -> %4 (%5), %6 bytes")
        .arg(data["direction"].toString(),data["profile"].toString(),data["source"].toString(),
             data["target"].toString(),data["conflict"].toString(),QString::number(data["bytes"].toInteger()));
    return report(result.code,result.status,text,data);
  }
  return report(Usage,"usage","Invalid arguments. Run FreeSCP --help.");
}
}
