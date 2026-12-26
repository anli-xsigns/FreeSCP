#pragma once
#include <mutex>
#include <atomic>

// FTP uses one serial transfer and a separate FileZilla socket pump. Its
// progress callback alone cannot fence the pump. Take this lock only across
// a nonblocking data syscall or while the transfer worker is parked.
namespace ftpTransfer {
inline std::mutex io;
// One FTP operation owns the engine lock. Only the socket pump reads the
// requested restart marker and acknowledges a successful REST response.
inline std::atomic<long long> restart{0};
inline std::atomic<bool> accepted{false};
}
