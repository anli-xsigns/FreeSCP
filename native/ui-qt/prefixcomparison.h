#pragma once
#include "verificationstream.h"

namespace directorySync {
enum class PrefixResult { Match, Conflict, Incomplete };
using LocalRead = std::function<std::int64_t(char *, std::size_t)>;
using RemoteRead = std::function<void(const VerificationSink &)>;

// Both readers are synchronous. The remote reader must report transport
// failures by throwing, even if all expected bytes have already arrived.
PrefixResult comparePrefix(std::int64_t localSize, std::int64_t remoteSize,
                           const LocalRead & local, const RemoteRead & remote);
}
