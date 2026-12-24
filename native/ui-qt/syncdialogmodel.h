#pragma once
#include "syncsession.h"

namespace directorySync {

// Qt Core only. Keep the saved one-way preference when the checkbox is
// temporarily disabled during a two-way comparison.
class DialogModel {
public:
  enum class Hint { CopyMissing, FirstSync, TrackChanges };
  enum class Confirmation { None, Mirror, History };
  enum class Button { Disabled, SaveHistory, Synchronize };

  DialogModel(Options initial, bool local, bool historyAvailable);
  const Options & options() const { return settings; }
  bool valid() const { return validMasks; }
  bool both() const { return settings.direction == Direction::Both; }
  bool canTrack() const { return historyAvailable; }
  bool showFolderWarning() const;
  Hint hint(bool hasBaseline) const;

  void setDirection(Direction direction);
  void setDeleteOneWay(bool enabled);
  void setTrackDeletes(bool enabled);
  void setExclusions(const QString & text);

  static Button button(const Preview & preview);
  static Confirmation confirmation(const Preview & preview);

private:
  Options settings;
  const bool local;
  const bool historyAvailable;
  bool validMasks = true;
};
} // namespace directorySync
