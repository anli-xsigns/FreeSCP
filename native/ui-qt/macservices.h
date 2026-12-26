#pragma once
#include <QObject>
#include <QStringList>
#include <functional>

namespace macServices {
using Receive=std::function<void(QStringList)>;
void install(QObject *owner,Receive upload);
}
