#pragma once
#include <string>

// Installed once by the GUI and command-line entry point before workers run.
// No dependency on Qt in the short-wchar engine boundary.
namespace writeGuard {
using Check=bool(*)(bool,const std::string &);
inline Check check=nullptr;
// Invoked with the immutable active session id, never a display label.
inline bool (*production)(const std::string &,int,bool)=nullptr;
inline void (*revoke)(int)=nullptr;
inline bool (*sessionAllowed)()=nullptr;
inline Check safeDestination=nullptr;
inline constexpr auto denied="Write blocked by directory protection";
inline bool allow(bool remote,const std::string &path,std::string *error=nullptr) {
  if (remote && sessionAllowed && !sessionAllowed()) {
    if (error) *error="Production: write access locked";
    return false;
  }
  if (!check || check(remote,path)) return true;
  if (error) *error=denied;
  return false;
}
inline bool destination(bool remote,const std::string &path,std::string *error) {
  if (!allow(remote,path,error)) return false;
  if (!safeDestination || safeDestination(remote,path)) return true;
  if (error) *error=denied;
  return false;
}
}
