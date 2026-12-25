#pragma once
#include "tabcolor.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

// Workspace records contain UI state and stable profile references only.
namespace workspace {
struct Tab {
  QString profile, title, color, left, right;
  bool local, pinned, active;
};
using Layout = QList<Tab>;

inline QByteArray encode(const Layout & layout)
{
  QJsonArray rows;
  for (const auto & t : layout)
    rows.append(QJsonObject{{"profile", t.profile}, {"title", t.title}, {"color", t.color},
                            {"left", t.left}, {"right", t.right}, {"local", t.local},
                            {"pinned", t.pinned}, {"active", t.active}});
  return QJsonDocument(rows).toJson(QJsonDocument::Compact);
}

inline Layout decode(const QByteArray & data)
{
  Layout layout;
  const auto rows = QJsonDocument::fromJson(data).array();
  for (const auto & row : rows) {
    const auto t = row.toObject();
    if (!t["local"].isBool() || (!t["local"].toBool() && t["profile"].toString().isEmpty())) return {};
    layout.append(Tab{t["profile"].toString(), t["title"].toString(), tabColor::valid(t["color"].toString()),
                      t["left"].toString(), t["right"].toString(), t["local"].toBool(),
                      t["pinned"].toBool(), t["active"].toBool()});
  }
  return layout;
}

inline bool restoreEnabled()
{
  return QSettings().value("prefs/restoreSession", false).toBool();
}

inline void setRestoreEnabled(bool enabled)
{
  QSettings s;
  s.setValue("prefs/restoreSession", enabled);
  if (!enabled) s.remove("lastSession");
}

inline QStringList names()
{
  QSettings s;
  s.beginGroup("workspaces");
  return s.childKeys();
}

inline QString profileName(const QString & id)
{
  if (id.isEmpty()) return {};
  QSettings s;
  s.beginGroup("sites");
  for (const auto & name : s.childGroups())
    if (s.value(name + "/siteId").toString() == id) return name;
  return {};
}

inline bool validName(const QString & name)
{
  return !name.isEmpty() && !name.contains('/') && !name.contains('\\') && name != "." && name != "..";
}
}
