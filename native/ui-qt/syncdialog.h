#pragma once
#include "syncsettings.h"

class QWidget;

namespace directorySync {
bool confirmReset(QWidget * parent, const QString & key, const QString & scope);
void showDialog(QWidget * parent, const QString & leftPath, const QString & rightPath,
                bool local, const Profile & profile, const QString & label,
                const QString &bookmarks = {});
}
