#pragma once
#include <QString>
#include <functional>

// Called by AppIntents on the main actor, only while the Qt window exists.
extern "C" void freeScpSetShortcutHandler(int (*)(int,const char *,const char *));
namespace shortcuts {
enum Result { Inactive=-5, Invalid=-4, Busy=-3, Locked=-2, Missing=-1, Cancelled=0, Delivered=1 };
inline std::function<Result(int,QString,QString)> handle;
inline int invoke(int kind,const char *reference,const char *path) {
  return handle ? handle(kind,QString::fromUtf8(reference),QString::fromUtf8(path)) : Busy;
}
}
