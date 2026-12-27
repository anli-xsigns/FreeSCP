#pragma once
#include <string>

// Installed once by the GUI and command-line entry point before workers run.
// No dependency on Qt in the short-wchar engine boundary.
namespace writeGuard {
using Check=bool(*)(bool,const std::string &);
inline Check check=nullptr;
inline Check safeDestination=nullptr;
inline constexpr auto denied="Write blocked by directory protection";
inline bool allow(bool remote,const std::string &path,std::string *error=nullptr) {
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
