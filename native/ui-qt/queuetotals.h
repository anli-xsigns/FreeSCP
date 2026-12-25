#pragma once
#include <QHash>

namespace transfer {
// Replace the last sample per job. Progress callbacks are absolute, not deltas.
class Totals {
  struct Sample { qint64 size, bytes, speed; };
  QHash<quint64, Sample> samples;
  void account(const Sample & s, int sign) {
    if (s.size < 0) unknown += sign;
    else remaining += sign * qMax<qint64>(0, s.size - s.bytes);
    rate += sign * s.speed;
  }
public:
  qint64 remaining = 0, rate = 0;
  int unknown = 0;
  void add(quint64 id, qint64 size) {
    remove(id);
    samples.insert(id, Sample{size, 0, 0});
    account(samples.value(id), 1);
  }
  void update(quint64 id, qint64 bytes, qint64 speed) {
    auto it = samples.find(id);
    if (it == samples.end()) return;
    account(it.value(), -1);
    it->bytes = qMax<qint64>(0, bytes);
    it->speed = qMax<qint64>(0, speed);
    account(it.value(), 1);
  }
  void pause(quint64 id) {
    auto it = samples.find(id);
    if (it != samples.end()) update(id, it->bytes, 0);
  }
  void remove(quint64 id) {
    auto it = samples.find(id);
    if (it == samples.end()) return;
    account(it.value(), -1);
    samples.erase(it);
  }
  qint64 secondsLeft() const {
    if (unknown || !rate) return -1;
    return remaining / rate + (remaining % rate != 0);
  }
};
}
