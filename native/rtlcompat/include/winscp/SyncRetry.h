#pragma once
#include <functional>

// Scoped to the thread running a native synchronization comparison.
// Positive selects the local source, negative the remote source, zero
// leaves the normal file time comparison in effect.
class TCopyParamType;
namespace winscp {
// Only divert the specific verification transfer, even during reentrant UI calls.
struct ScpVerification {
  const TCopyParamType *params;
  const std::function<void(const char *, std::size_t)> &consume;
};
inline thread_local const ScpVerification *scpVerification = nullptr;

using SyncRetry = std::function<int(const UnicodeString &, const UnicodeString &, long long, long long)>;
inline thread_local SyncRetry retryDirection;
}
