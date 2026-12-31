#pragma once
#include <QString>
#include <functional>

class QuickLook {
  void *state = nullptr;
public:
  QuickLook() = default;
  QuickLook(const QuickLook &) = delete;
  QuickLook &operator=(const QuickLook &) = delete;
  ~QuickLook() { close(); }
  bool show(const QString &path, std::function<void()> closed, const QString &title={});
  void close();
  int windowNumber() const;
};
#ifdef FREESCP_SYNC_TEST
void activateQuickLookFixture();
void captureQuickLook(int window, std::function<void(int)> result);
#endif
