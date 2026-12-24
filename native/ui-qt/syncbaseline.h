#pragma once
#include <QByteArray>

namespace directorySync {

// The store is scoped to one ordered directory pair. A null array means no baseline.
// The stored bytes are the compressed snapshot used for stale-preview checks.
class BaselineStore {
public:
  virtual ~BaselineStore() = default;
  virtual bool contains() const = 0;
  virtual QByteArray read() const = 0;
  virtual void clear() = 0;
  virtual void save(const QByteArray & snapshot) = 0;
};

} // namespace directorySync
