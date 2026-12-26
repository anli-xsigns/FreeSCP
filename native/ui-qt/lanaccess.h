#pragma once
#include <QString>
#include <functional>

namespace lanAccess {
enum class State { Unknown, Restricted, Ready, Failed };
enum class Result { Original, Retry, Cancelled, Timeout, Wait };
inline bool candidate(QString error,bool tunnel,int proxy) {
  if (tunnel || proxy) return false;
  const auto text=error.toLower();
  for (auto word:{"certificate","host key","hostkey","authentication","password","login incorrect",
                  "permission denied","access denied","fingerprint","tls","handshake"})
    if (text.contains(word)) return false;
  return text.contains("no route to host") || text.contains("network is unreachable") ||
         text.contains("host is down");
}
inline Result decision(State state,bool restricted,bool cancel,qint64 elapsed) {
  if (cancel) return Result::Cancelled;
  if (restricted && elapsed>=30000) return Result::Timeout;
  if (state==State::Ready) return restricted?Result::Retry:Result::Original;
  if (state==State::Failed || (!restricted && elapsed>=1200)) return Result::Original;
  return Result::Wait;
}
#ifdef Q_OS_MACOS
Result wait(QString host,int port,std::function<bool()> cancelled,std::function<void()> explain);
#endif
}
