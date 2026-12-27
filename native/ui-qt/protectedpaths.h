#pragma once
#include "writeguard.h"
#include "transfermetadata.h"
#include <QDir>
#include <QSettings>
#include <sys/stat.h>
#include <cerrno>

namespace protectedPaths {
inline QString key(bool remote) { return remote?"protectedPaths/servers":"protectedPaths/local"; }
inline QString folded(const QString &path) {
  return path.normalized(QString::NormalizationForm_C).toCaseFolded();
}
inline bool absolute(const QString &path) {
  return path.startsWith('/') && !path.contains(QChar::Null) && !path.contains('\\') &&
         !path.contains('\n') && !path.contains('\r') && path==QDir::cleanPath(path);
}
inline bool covers(const QVariantMap &rules,const QString &path,bool ancestors) {
  const auto value=folded(path);
  for (auto it=rules.cbegin();it!=rules.cend();++it) {
    const auto root=folded(it.key());
    if (!absolute(root) || value==root) return true;
    const auto prefix=root=="/"?root:root+"/";
    if (value.startsWith(prefix) && (it.value().toBool() || !value.mid(prefix.size()).contains('/'))) return true;
    if (ancestors && root.startsWith(value=="/"?value:value+"/")) return true;
  }
  return false;
}
// Inspect components without following links. A missing tail is safe only
// after all existing parents have been verified.
inline bool unambiguous(bool remote,const QString &path) {
  if (!absolute(path)) return false;
  QString current;
  for (const auto &part:path.split('/',Qt::SkipEmptyParts)) {
    current+="/"+part;
    if (remote) {
      std::string error;
      const auto meta=transfer::inspectPath(current,true,error);
      if (!error.empty() || meta.link || (meta.exists && !meta.folder && current!=path)) return false;
      if (!meta.exists) break;
    } else {
      struct stat st{};
      if (::lstat(QFile::encodeName(current).constData(),&st)) return errno==ENOENT;
      if (S_ISLNK(st.st_mode) || (!S_ISDIR(st.st_mode) && (current!=path || st.st_nlink>1))) return false;
    }
  }
  return true;
}
inline bool check(bool remote,const std::string &raw) {
  QSettings settings;
  const auto stored=settings.value(key(remote));
  if (settings.status()!=QSettings::NoError || (stored.isValid() && !stored.canConvert<QVariantMap>())) return false;
  const auto rules=stored.toMap();
  if (rules.isEmpty()) return true;
  const auto path=QString::fromStdString(raw);
  return !raw.empty() && path.toStdString()==raw && !covers(rules,path,true) && unambiguous(remote,path);
}
// Recursive engine transfers may merge into an existing tree without
// another callback for nested targets. Require a fresh directory instead.
inline bool safeDestination(bool remote,const std::string &raw) {
  if (QSettings().value(key(remote)).toMap().isEmpty()) return true;
  const auto path=QString::fromStdString(raw);
  if (!remote) return !QFileInfo(path).isDir();
  std::string error;
  const auto meta=transfer::inspectPath(path,true,error);
  return error.empty() && !meta.folder && !meta.link;
}
inline bool save(bool remote,const QString &path,bool recursive,bool remove) {
  QSettings settings;
  auto rules=settings.value(key(remote)).toMap();
  if (remove) rules.remove(path);
  else {
    if (!unambiguous(remote,path)) return false;
    rules.insert(path,recursive);
  }
  settings.setValue(key(remote),rules);
  settings.sync();
  return settings.status()==QSettings::NoError;
}
}
