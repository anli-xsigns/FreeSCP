#pragma once
#include <QObject>
#include <QPoint>
class QWidget;
#include <QStringList>
#include <functional>

namespace macServices {
bool sidebarCommand(const QString &source,QString key,bool commandOnly,bool repeat);
void watchHistory(QWidget *window,std::function<bool(QPoint,bool)> pointer,
                  std::function<bool(bool,int)> bracket);
void watchSidebar(QObject *owner,std::function<void()> request);
enum class LoginStatus { Off, On, Approval, Unavailable };
LoginStatus loginStatus();
bool setLoginEnabled(bool enable);
enum class Action { Upload, OpenFolder };
using Receive=std::function<void(Action,QStringList)>;
void install(QObject *owner,Receive receive);
}
