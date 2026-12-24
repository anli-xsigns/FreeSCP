#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>

namespace directorySync {
using VerificationSink = std::function<void(const char *, std::size_t)>;

// A single synchronous read. Keep accepting callbacks after a failure so
// the transport can drain the response without invoking the sink again.
class VerificationStream final {
public:
  VerificationStream(std::int64_t expected, VerificationSink sink)
    : remaining(expected), consume(std::move(sink)) {}

  void operator()(const char *data, std::size_t size) noexcept
  {
    if (remaining < 0 || size == 0) return;
    if (!data || size > static_cast<std::uint64_t>(remaining)) {
      remaining = -1;
      return;
    }
    remaining -= static_cast<std::int64_t>(size);
    try { consume(data, size); }
    catch (...) { remaining = -1; }
  }

  // Check only after the reader has finished successfully.
  bool complete() const noexcept { return remaining == 0 && bool(consume); }

private:
  std::int64_t remaining; // Negative values indicate a permanent failure.
  VerificationSink consume;
};
}
