#pragma once
#include <mutex>
#include <memory>
#include <atomic>

// Each private FTP connection has a separate FileZilla socket pump. Its
// progress callback alone cannot fence the pump. Take this lock only across
// a nonblocking data syscall or while the transfer worker is parked.
namespace ftpTransfer {
inline auto primary = std::make_shared<std::mutex>();
inline thread_local std::shared_ptr<std::mutex> io=primary;
struct Binding {
  std::shared_ptr<std::mutex> previous=io;
  explicit Binding(std::shared_ptr<std::mutex> socket) { io=socket; }
  ~Binding() { io=previous; }
};
// One FTP operation owns the engine lock. Only the socket pump reads the
// requested restart marker and acknowledges a successful REST response.
inline std::atomic<long long> restart{0};
inline std::atomic<bool> accepted{false};
}
