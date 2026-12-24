#include "../syncdialogmodel.h"
#include <cstdio>

using namespace directorySync;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "Line %d: %s\n", __LINE__, #expr); return 1; } } while (false)

int main()
{
  using Hint = DialogModel::Hint;
  using Button = DialogModel::Button;
  using Confirmation = DialogModel::Confirmation;

  Options saved;
  saved.direction = Direction::Download;
  saved.deleteOneWay = true;
  saved.trackDeletes = true;
  saved.exclusions = {".DS_Store", "cache/"};
  DialogModel remote(saved, false, true);
  CHECK(remote.valid() && remote.showFolderWarning());
  remote.setDirection(Direction::Both);
  remote.setDeleteOneWay(false);
  CHECK(remote.both() && !remote.options().mirrorDeletes() && !remote.showFolderWarning());
  CHECK(remote.hint(false) == Hint::FirstSync && remote.hint(true) == Hint::TrackChanges);
  remote.setTrackDeletes(false);
  CHECK(remote.hint(true) == Hint::CopyMissing);
  remote.setDirection(Direction::Upload);
  CHECK(remote.options().mirrorDeletes() && remote.showFolderWarning());
  remote.setExclusions("bad/path");
  CHECK(!remote.valid() && remote.options().exclusions == saved.exclusions);
  remote.setExclusions("");
  CHECK(remote.valid() && !remote.showFolderWarning() && remote.options().exclusions.isEmpty());
  remote.setDeleteOneWay(false);
  remote.setDirection(Direction::Both);
  remote.setDirection(Direction::Download);
  CHECK(!remote.options().mirrorDeletes());

  DialogModel local(saved, true, true);
  CHECK(!local.showFolderWarning());
  DialogModel unavailable(saved, false, false);
  unavailable.setDirection(Direction::Both);
  unavailable.setTrackDeletes(true);
  CHECK(!unavailable.canTrack() && !unavailable.options().useHistory());
  CHECK(unavailable.hint(false) == Hint::CopyMissing);

  Preview preview;
  CHECK(DialogModel::button(preview) == Button::Disabled);
  preview.tracking = true;
  CHECK(DialogModel::button(preview) == Button::SaveHistory);
  CHECK(DialogModel::confirmation(preview) == Confirmation::None);
  preview.items.push_back({Action::DeleteRight, "sample"});
  preview.historyDeletions = 1;
  CHECK(DialogModel::button(preview) == Button::Synchronize);
  CHECK(DialogModel::confirmation(preview) == Confirmation::History);
  preview.tracking = false;
  preview.historyDeletions = 0;
  preview.mirrorDeletes = true;
  CHECK(DialogModel::confirmation(preview) == Confirmation::Mirror);
  return 0;
}
