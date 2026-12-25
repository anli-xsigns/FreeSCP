#pragma once
#include "enginebridge.h"
#include "panellogic.h"
#include <QDateTime>
#include <QFileInfo>
#include <QTimeZone>

namespace transfer {
// The engine exposes local wall-clock seconds. Never interpret these as
// UTC instants. Reject holes and both occurrences of a repeated DST hour.
struct Metadata {
  bool exists = false, folder = false, link = false, precise = false;
  qint64 size = -1, wall = 0;
  bool partial = false;
  bool comparable() const {
    if (!exists || folder || link || !precise || !wall) return false;
    const auto parts = QDateTime::fromSecsSinceEpoch(wall, QTimeZone::utc());
    const QDateTime local(parts.date(), parts.time());
    if (!local.isValid() || local.date() != parts.date() || local.time() != parts.time()) return false;
    for (int days : {-1, 1}) {
      const int delta = local.offsetFromUtc() - local.addDays(days).offsetFromUtc();
      if (delta && local.addSecs(delta).offsetFromUtc() != local.offsetFromUtc()) return false;
    }
    return true;
  }
};

inline Metadata inspectPath(const QString & path, bool remote, std::string & error) {
  const QFileInfo info(path);
  Metadata result;
  if (!remote) {
    const auto date = info.lastModified().toLocalTime();
    result.exists = info.exists() || info.isSymLink();
    result.folder = info.isDir();
    result.link = info.isSymLink();
    result.precise = date.isValid();
    result.size = info.size();
    if (result.precise) result.wall = QDateTime(date.date(), date.time(), QTimeZone::utc()).toSecsSinceEpoch();
    QFileInfo part(path + ".filepart");
    result.partial = part.exists() || part.isSymLink();
  } else {
    for (const auto & entry : engine::listRemoteDir(info.path().toStdString(), &error, true)) {
      auto name = QString::fromStdString(entry.name);
      if (name == info.fileName() + ".filepart") result.partial = true;
      if (name != info.fileName()) continue;
      result.exists = true;
      result.folder = entry.isDir;
      result.link = entry.isLink;
      result.precise = entry.mtimeHasSeconds && entry.mtimeSecs;
      result.size = entry.size;
      if (entry.mtimeSecs) result.wall = panellogic::wallSecondsSince1970(entry.mtimeSecs);
    }
  }
  return result;
}
}
