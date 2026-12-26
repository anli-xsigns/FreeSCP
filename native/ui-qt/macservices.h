#pragma once
#include <QObject>
#include <QStringList>
#include <functional>

namespace macServices {
enum class Action { Upload, OpenFolder };
using Receive=std::function<void(Action,QStringList)>;
void install(QObject *owner,Receive receive);
}
