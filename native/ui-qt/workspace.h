#pragma once
#include "tabcolor.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QRect>

// Workspace records contain UI state and stable profile references only.
namespace workspace {
struct Frame {
  int number=-1;
  QRect bounds;
  int split=50;
  int dockHeight=0;
  bool focused=false, explorer=false, right=false, leftTree=false, rightTree=false;
};
struct Tab {
  QString profile, title, color, left, right;
  bool local, pinned, active;
  Frame frame;
};
using Layout = QList<Tab>;

inline QByteArray encode(const Layout & layout)
{
  QJsonArray rows;
  for (const auto & t : layout) {
    QJsonObject row{{"profile", t.profile}, {"title", t.title}, {"color", t.color},
                            {"left", t.left}, {"right", t.right}, {"local", t.local},
                            {"pinned", t.pinned}, {"active", t.active}};
    const auto &f=t.frame;
    if (f.number>=0) {
      row["frame"]=QJsonObject{{"id",f.number},{"x",f.bounds.x()},{"y",f.bounds.y()},
          {"editorHeight",f.dockHeight},{"width",f.bounds.width()},{"height",f.bounds.height()},{"split",f.split},
          {"focus",f.focused},{"explorer",f.explorer},{"right",f.right},
          {"leftTree",f.leftTree},{"rightTree",f.rightTree}};
    }
    rows.append(row);
  }
  return QJsonDocument(rows).toJson(QJsonDocument::Compact);
}

inline Layout decode(const QByteArray & data)
{
  Layout layout;
  const auto rows = QJsonDocument::fromJson(data).array();
  for (const auto & row : rows) {
    const auto t = row.toObject();
    if (!t["local"].isBool() || (!t["local"].toBool() && t["profile"].toString().isEmpty())) return {};
    Frame frame;
    if (t.contains("frame")) {
      auto f=t["frame"].toObject();
      frame.number=f["id"].toInt(-1);
      int x=f["x"].toInt(),y=f["y"].toInt(),w=f["width"].toInt(),h=f["height"].toInt();
      if (frame.number<0 || frame.number>255 || x< -100000 || x>100000 || y< -100000 || y>100000 ||
          w<1 || w>32768 || h<1 || h>32768) return {};
      frame.bounds=QRect(x,y,w,h);
      frame.split=qBound(1,f["split"].toInt(50),99);
      frame.dockHeight=qBound(0,f["editorHeight"].toInt(),32768);
      frame.focused=f["focus"].toBool();
      frame.explorer=f["explorer"].toBool();
      frame.right=f["right"].toBool();
      frame.leftTree=f["leftTree"].toBool();
      frame.rightTree=f["rightTree"].toBool();
    }
    layout.append(Tab{t["profile"].toString(), t["title"].toString(), tabColor::valid(t["color"].toString()),
                      t["left"].toString(), t["right"].toString(), t["local"].toBool(),
                      t["pinned"].toBool(), t["active"].toBool(),frame});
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
