#pragma once
#include "translations.h"
#include <QMimeDatabase>
#include <QIcon>
#include <QHash>
#include <QFileIconProvider>

namespace systemType {
struct Info { QString label; QIcon icon; };
#ifdef Q_OS_MACOS
Info apple(const QString &suffix);
#endif
// Cache by extension only, never by row or path. No content probing, even for remote entries.
inline Info lookup(const QString &name,bool remote) {
  const auto dot=name.lastIndexOf('.');
  const auto suffix=dot>0?name.mid(dot+1).toLower():QString();
  if (suffix.isEmpty() || suffix.size()>128 || suffix.contains('/') || suffix.contains('\\'))
    return {FscText::tr("File"),{}};
  static QHash<QString,Info> localCache,remoteCache;
  auto &cache=remote?remoteCache:localCache;
  if (cache.contains(suffix)) return cache.value(suffix);
  Info info;
#ifdef Q_OS_MACOS
  if (!remote) info=apple(suffix);
#endif
  static QMimeDatabase db;
  const auto mime=db.mimeTypeForFile("x."+suffix,QMimeDatabase::MatchExtension);
  if (mime.isValid() && !mime.isDefault()) {
    if (info.label.isEmpty()) info.label=mime.comment();
    if (info.icon.isNull()) info.icon=QIcon::fromTheme(mime.iconName());
    if (info.icon.isNull()) info.icon=QIcon::fromTheme(mime.genericIconName());
  }
  if (info.label.isEmpty() || info.label.contains('/')) info.label=FscText::tr("%1 file").arg(suffix.toUpper());
  else info.label[0]=info.label[0].toUpper();
  if (cache.size()>=512) cache.clear();
  cache.insert(suffix,info);
  return info;
}
}
