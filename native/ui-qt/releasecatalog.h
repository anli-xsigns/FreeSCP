#pragma once
#include "buildinfo.h"
#include "versioncmp.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSettings>

namespace releases {
inline const QStringList channels{"Stable","Beta","Dev"};
inline int channel() {
  return qMax(0,int(channels.indexOf(QSettings().value("updates/channel").toString())));
}
struct Entry {
  QString version;
  qint64 build=0;
  int tier=0;
  QJsonObject source;
  bool valid() const {return !version.isEmpty();}
  QString label() const {
    return build?QString("%1 (%2, #%3)").arg(version,channels.at(tier)).arg(build):version;
  }
  bool newerThan(const Entry &other) const {
    if (!valid()) return false;
    if (!other.valid()) return true;
    if (version!=other.version) return versionIsNewer(version.toStdString(),other.version.toStdString());
    return build>other.build;
  }
};
inline Entry installed() {
  return {FREESCP_VERSION,QStringLiteral(FSC_BUILD).toLongLong(),int(channels.indexOf(FSC_CHANNEL)),{}};
}
inline Entry parse(QJsonObject obj) {
  static const QRegularExpression format(R"(\Av?((?:0|[1-9][0-9]{0,5})(?:\.(?:0|[1-9][0-9]{0,5})){2})(?:-(build|beta|dev)\.([1-9][0-9]{0,17}))?\z)");
  const auto m=format.match(obj["tag_name"].toString());
  if (!m.hasMatch() || obj["draft"].toBool()) return {};
  const int tier=m.captured(2)=="dev"?2:m.captured(2)=="beta"?1:0;
  if (obj["prerelease"].toBool()!=(tier>0)) return {};
  return {m.captured(1),m.captured(3).toLongLong(),tier,obj};
}
inline Entry latest(QJsonArray list,int allowed) {
  Entry best;
  for (const auto &obj:list) {
    const auto row=parse(obj.toObject());
    if (row.tier<=allowed && row.newerThan(best)) best=row;
  }
  return best;
}
inline bool eligible(const Entry &row,int allowed) {
  return row.tier<=allowed && row.newerThan(installed());
}
}
