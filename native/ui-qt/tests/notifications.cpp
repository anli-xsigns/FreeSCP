#include "transfernotifications.h"
#include <QCoreApplication>

int main(int argc, char ** argv) {
  QCoreApplication app(argc, argv);
  notices::Batches groups;
  for (int i = 1; i <= 3; ++i) groups.add(1, i);
  groups.add(4, 4);
  if (groups.finish(1, "done") || groups.finish(1, "done")) return 1;
  auto ok = groups.finish(4, "done");
  if (!ok || !ok->send(false, true, false) || ok->send(true, true, true) ||
      ok->send(false, false, true)) return 2;
  if (groups.finish(3, "failed: /private/username@hostname")) return 3;
  auto mixed = groups.finish(2, "done");
  if (!mixed || !mixed->send(false, false, true) || mixed->send(false, true, false) ||
      mixed->send(true, true, true) || mixed->done != 2 || mixed->failed != 1 ||
      mixed->body().contains("private") || groups.finish(2, "failed")) return 4;
  for (auto status : {"cancelled", "skipped", "partial: incomplete"}) {
    groups.add(5, 5);
    groups.add(5, 6);
    if (groups.finish(6, "done")) return 5;
    auto batch = groups.finish(5, status);
    if (!batch || batch->send(false, true, false) ||
        batch->send(false, false, true) != QString(status).startsWith("partial")) return 6;
  }
  return 0;
}
