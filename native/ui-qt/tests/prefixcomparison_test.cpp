#include "../prefixcomparison.h"
#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace directorySync;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed at line " << __LINE__ << ": " #expr << '\n'; return 1; } } while (false)

int main()
{
  constexpr std::size_t block = 256 * 1024;
  std::string data(block + 1, 'a');
  data[1] = '\0';
  std::size_t offset = 0, largest = 0;
  auto local = [&](char *out, std::size_t length) {
    largest = std::max(largest, length);
    const auto count = data.copy(out, length, offset);
    offset += count;
    return count;
  };
  auto remote = [&](const VerificationSink & sink) { sink(data.data(), data.size()); };
  const std::int64_t size = data.size();
  CHECK(comparePrefix(size + 7, size, local, remote) == PrefixResult::Match);
  CHECK(offset == data.size() && largest == block);
  offset = 0;
  CHECK(comparePrefix(2, size, local, remote) == PrefixResult::Match);
  CHECK(offset == 2);
  CHECK(comparePrefix(0, size, local, remote) == PrefixResult::Match);
  CHECK(offset == 2);

  bool drained = false;
  auto fragmented = [&](const VerificationSink & sink) {
    sink(data.data(), 2);
    sink("b", 1);
    sink(data.data() + 3, data.size() - 3);
    drained = true;
  };
  offset = 0;
  CHECK(comparePrefix(size, size, local, fragmented) == PrefixResult::Conflict);
  CHECK(drained && offset == 3);
  offset = 0;
  CHECK(comparePrefix(size, size + 1, local, fragmented) == PrefixResult::Incomplete);
  int reads = 0;
  drained = false;
  auto shortRead = [&](char *, std::size_t n) { ++reads; return n - 1; };
  CHECK(comparePrefix(size, size, shortRead, fragmented) == PrefixResult::Incomplete);
  CHECK(drained && reads == 1);
  auto failed = [](char *, std::size_t) -> int { throw std::runtime_error("read failed"); };
  CHECK(comparePrefix(size, size, failed, remote) == PrefixResult::Incomplete);
  CHECK(comparePrefix(-1, size, local, remote) == PrefixResult::Incomplete);
  CHECK(comparePrefix(size, size - 1, local, remote) == PrefixResult::Incomplete);
  bool propagated = false;
  try {
    comparePrefix(0, size, local, [&](const VerificationSink & sink) {
      remote(sink);
      throw std::runtime_error("transport failed after final block");
    });
  } catch (const std::runtime_error &) { propagated = true; }
  CHECK(propagated);
  return 0;
}
