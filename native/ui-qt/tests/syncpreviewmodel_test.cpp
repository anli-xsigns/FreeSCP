#include "../syncpreviewmodel.h"
#include <cstdio>

using namespace directorySync;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main()
{
  int calls = 0;
  auto format = [&](std::int64_t bytes) {
    ++calls;
    return QString::number(bytes) + " B";
  };
  PreviewModel remote(false, format), local(true, format);
  CHECK(remote.rowCount() == 0 && remote.columnCount() == 3);
  CHECK(remote.headerData(0, Qt::Horizontal) == "Action");
  CHECK(remote.headerData(1, Qt::Horizontal) == "File");
  CHECK(remote.headerData(2, Qt::Horizontal) == "Size");

  Preview rows;
  rows.items.resize(100000, {Action::CopyRight, "sample", 42});
  rows.items[1] = {Action::DeleteRight, "folder", -1, true};
  rows.items[2] = {Action::DeleteLeft, "unknown", -1};
  rows.items.back() = {Action::CopyLeft, "Unterordner/Grüße.txt", 123};
  auto snapshot = std::make_shared<const Preview>(std::move(rows));
  remote.setPreview(snapshot);
  local.setPreview(snapshot);
  CHECK(remote.rowCount() == 100000 && calls == 0);
  CHECK(remote.index(0, 0).data() == "Upload");
  CHECK(local.index(0, 0).data() == "Left → Right");
  CHECK(remote.index(1, 0).data() == "Delete remote");
  CHECK(local.index(1, 0).data() == "Delete right");
  CHECK(remote.index(2, 0).data() == "Delete local");
  CHECK(local.index(2, 0).data() == "Delete left");
  CHECK(remote.index(1, 2).data() == "Folder");
  CHECK(remote.index(2, 2).data().toString().isEmpty());
  CHECK(remote.index(99999, 0).data() == "Download");
  CHECK(local.index(99999, 0).data() == "Right → Left");
  CHECK(remote.index(99999, 1).data().toString() == QStringLiteral("Unterordner/Grüße.txt"));
  CHECK(!remote.index(99999, 2).data(Qt::EditRole).isValid() && calls == 0);
  CHECK(remote.index(99999, 2).data() == "123 B" && calls == 1);
  CHECK(!remote.index(100000, 0).isValid() && !remote.data(local.index(0, 0)).isValid());

  QPersistentModelIndex previous(remote.index(1, 0));
  remote.setPreview(snapshot);
  CHECK(previous.isValid());
  remote.setPreview({});
  CHECK(!previous.isValid() && !remote.preview() && remote.rowCount() == 0);
  CHECK(local.rowCount() == 100000);
  Preview empty;
  empty.tracking = true;
  remote.setPreview(std::make_shared<const Preview>(std::move(empty)));
  CHECK(remote.rowCount() == 0 && remote.preview()->canApply());
  return 0;
}
