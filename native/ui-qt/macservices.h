#pragma once
#include <QObject>
#include <QStringList>
#include <functional>

namespace macServices {
enum class LoginStatus { Off, On, Approval, Unavailable };
LoginStatus loginStatus();
bool setLoginEnabled(bool enable);
enum class Action { Upload, OpenFolder };
using Receive=std::function<void(Action,QStringList)>;
void install(QObject *owner,Receive receive);
}
