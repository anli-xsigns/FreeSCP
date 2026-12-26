#pragma once
#include <QDir>
#include <QCoreApplication>
#include <QSettings>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <cstdio>

namespace portable {
inline QString root;
inline QStringList missing;
inline bool active() { return !root.isEmpty(); }
inline QString state(QStandardPaths::StandardLocation type) {
  return active()?root+"/state":QStandardPaths::writableLocation(type);
}
inline QString resolve(QString path) {
  if (!active() || path.isEmpty() || !QDir::isRelativePath(path)) return path;
  return QDir::cleanPath(QDir(root).absoluteFilePath(path));
}
inline QString store(QString path) {
  if (active() && path.startsWith(root+"/")) return QDir(root).relativeFilePath(path);
  return path;
}
inline bool prepare(int &argc,char **argv) {
  if (argc<2 || QByteArray(argv[1])!="--portable") return true;
  if (argc<3 || !*argv[2]) return false;
  root=QFileInfo(QFile::decodeName(argv[2])).canonicalFilePath();
  if (root.isEmpty() || root=="/") return false;
  for (const auto &dir:{root,root+"/Portable",root+"/state"}) {
    QFileInfo info(dir);
    if (info.isSymLink() || (!info.exists() && !QDir().mkdir(dir))) return false;
    info.refresh();
    if (!info.isDir() || !info.isReadable() || !info.isExecutable()) return false;
    QTemporaryFile probe(dir+"/.check-XXXXXX");
    if (!probe.open() || probe.write("ok")!=2 || !probe.flush()) return false;
  }
  const auto path=root+"/Portable/WinSCP.ini";
  QFileInfo ini(path);
  if (ini.isSymLink() || (ini.exists() && (!ini.isFile() || !ini.isReadable() || !ini.isWritable()))) return false;
  QSettings db(path,QSettings::IniFormat);
  db.allKeys();
  if (db.status()!=QSettings::NoError) return false;
  db.beginGroup("sites");
  for (const auto &site:db.childGroups()) {
    for (const auto &field:{"pass","proxyPass","tunnelPass"}) {
      auto value=db.value(site+"/"+field).toString();
      if (!value.isEmpty() && !value.startsWith("enc:") && value!="keychain:") return false;
    }
    for (const auto &field:{"keyFile","tunnelKeyFile","localDir"}) {
      auto path=resolve(db.value(site+"/"+field).toString());
      if (!path.isEmpty() && !QFileInfo(path).isReadable())
        missing.append(path);
    }
  }
  qputenv("FREESCP_KEYCHAIN","off");
  for (int i=1;i+2<argc;++i) argv[i]=argv[i+2];
  argc-=2;
  argv[argc]=nullptr;
  return true;
}
inline void scope() {
  if (!active()) return;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,root);
  QSettings::setPath(QSettings::IniFormat,QSettings::SystemScope,root);
  QCoreApplication::setOrganizationName("Portable");
}
}
