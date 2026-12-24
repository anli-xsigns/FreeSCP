#include "../verificationstream.h"
#include <iostream>
#include <stdexcept>
#include <string>

using directorySync::VerificationStream;
#define CHECK(expr) do { if (!(expr)) { std::cerr << "Failed at line " << __LINE__ << ": " #expr << '\n'; return 1; } } while (false)

int main()
{
  std::string bytes;
  auto append = [&](const char *data, std::size_t size) { bytes.append(data, size); };
  VerificationStream empty(0, append);
  empty(nullptr, 0);
  CHECK(empty.complete());
  CHECK(!VerificationStream(-1, append).complete());
  CHECK(!VerificationStream(0, {}).complete());

  VerificationStream fragmented(4, append);
  fragmented("a\0", 2);
  fragmented(nullptr, 0);
  CHECK(!fragmented.complete());
  fragmented("bc", 2);
  CHECK(fragmented.complete() && bytes == std::string("a\0bc", 4));
  fragmented("x", 1);
  CHECK(!fragmented.complete() && bytes.size() == 4);

  bytes.clear();
  VerificationStream oversized(1, append);
  oversized("ab", 2);
  oversized("c", 1);
  CHECK(!oversized.complete() && bytes.empty());
  VerificationStream missing(1, append);
  missing(nullptr, 1);
  CHECK(!missing.complete() && bytes.empty());

  VerificationStream large((1LL << 32) + 1, append);
  large("x", 1);
  CHECK(!large.complete() && bytes == "x");

  int calls = 0;
  VerificationStream failing(2, [&](const char *, std::size_t) {
    ++calls;
    throw std::runtime_error("consumer failed");
  });
  failing("a", 1);
  failing("b", 1);
  CHECK(!failing.complete() && calls == 1);
  return 0;
}
