// Separate from the engine include paths: libs3 also exports a util.h.
#include <sys/ioctl.h>
#include <unistd.h>
#ifdef __APPLE__
#include <util.h>
#else
#include <pty.h>
#endif
pid_t terminalFork(int *fd,struct winsize *size) {
  return ::forkpty(fd,nullptr,nullptr,size);
}
