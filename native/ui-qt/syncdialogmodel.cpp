#include "syncdialogmodel.h"
#include <utility>

namespace directorySync {
DialogModel::DialogModel(Options initial, bool local, bool historyAvailable)
  : settings(std::move(initial)), local(local), historyAvailable(historyAvailable)
{
  setTrackDeletes(settings.trackDeletes);
  setExclusions(settings.exclusions.join("; "));
}

void DialogModel::setDirection(Direction direction)
{
  settings.direction = direction;
}

void DialogModel::setDeleteOneWay(bool enabled)
{
  if (!both()) settings.deleteOneWay = enabled;
}

void DialogModel::setTrackDeletes(bool enabled)
{
  settings.trackDeletes = historyAvailable && enabled;
}

void DialogModel::setExclusions(const QString & text)
{
  validMasks = settings.setExclusions(text);
}

bool DialogModel::showFolderWarning() const
{
  return !local && settings.mirrorDeletes() && validMasks && !settings.exclusions.isEmpty();
}

DialogModel::Hint DialogModel::hint(bool hasBaseline) const
{
  if (!settings.useHistory()) return Hint::CopyMissing;
  return hasBaseline ? Hint::TrackChanges : Hint::FirstSync;
}

DialogModel::Button DialogModel::button(const Preview & preview)
{
  if (!preview.canApply()) return Button::Disabled;
  return preview.items.empty() ? Button::SaveHistory : Button::Synchronize;
}

DialogModel::Confirmation DialogModel::confirmation(const Preview & preview)
{
  if (!preview.canApply()) return Confirmation::None;
  if (preview.historyDeletions) return Confirmation::History;
  return preview.mirrorDeletes ? Confirmation::Mirror : Confirmation::None;
}
} // namespace directorySync
