#pragma once
#include "syncsettings.h"
#include <functional>

class QWidget;

namespace directorySync {
struct NamedPair;
bool confirmReset(QWidget * parent, const QString & key, const QString & scope);
QString showDialog(QWidget * parent, const QString & leftPath, const QString & rightPath,
                bool local, const Profile & profile, const QString & label,
                const QString &bookmarks = {}, const NamedPair *fixed=nullptr,
                const std::function<QStringList(bool)> &selection={});
}
