#pragma once
#include <mutex>

// FTP uses one serial transfer and a separate FileZilla socket pump. Its
// progress callback alone cannot fence the pump. Take this lock only across
// a nonblocking data syscall or while the transfer worker is parked.
namespace ftpTransfer {
inline std::mutex io;
}
