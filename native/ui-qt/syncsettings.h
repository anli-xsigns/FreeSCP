#pragma once
#include "syncoptions.h"
#include "syncbaseline.h"
#include <memory>
#include "enginebridge.h"

namespace directorySync {

// Keep profile preferences separate from the baseline for one ordered path pair.
struct Profile {
  QString key;
  QString endpoint;
  static Profile remote(const engine::ConnectOptions & connection, const QString & protocol);
  static Profile local(const QString & left, const QString & right);
  QString historyKey(const QString & left, const QString & right) const;
  static bool hasHistory(const QString & key);
  static bool clearHistory(const QString & key);
};

std::unique_ptr<BaselineStore> settingsStore(const QString & key);
Options loadOptions(const QString & key);
void saveOptions(const QString & key, const Options & options);

} // namespace directorySync
