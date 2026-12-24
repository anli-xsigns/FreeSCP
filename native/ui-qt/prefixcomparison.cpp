#include "prefixcomparison.h"
#include <algorithm>
#include <cstring>
#include <vector>

namespace directorySync {
PrefixResult comparePrefix(std::int64_t localSize, std::int64_t remoteSize,
                           const LocalRead & local, const RemoteRead & remote)
{
  if (localSize < 0 || remoteSize < 0) return PrefixResult::Incomplete;

  auto remaining = std::min(localSize, remoteSize);
  std::vector<char> buffer(std::min<std::int64_t>(remaining, 256 * 1024));
  auto result = PrefixResult::Match;
  VerificationStream stream(remoteSize, [&](const char *data, std::size_t size) {
    // After a mismatch or read error, drain the remote response without
    // reading any more local data. The suffix has no counterpart to compare.
    while (result == PrefixResult::Match && remaining > 0 && size > 0) {
      const auto length = std::min<std::int64_t>(remaining, std::min(buffer.size(), size));
      if (local(buffer.data(), length) != length)
        result = PrefixResult::Incomplete;
      else if (std::memcmp(buffer.data(), data, length) != 0)
        result = PrefixResult::Conflict;
      data += length;
      size -= length;
      remaining -= length;
    }
  });
  remote(std::ref(stream));
  return stream.complete() ? result : PrefixResult::Incomplete;
}
}
