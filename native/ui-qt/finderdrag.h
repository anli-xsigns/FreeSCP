#pragma once
#include <QStringList>
#include <QSet>
#include <functional>

class QWidget;
namespace finder {
using Result = std::function<void(bool)>;
using Receive = std::function<void(QString, QString, Result)>;
bool drag(QWidget * view, const QStringList & names, const QSet<QString> & folders,
          Receive receive, std::function<void()> ended, const QString &localDir = {});
}
