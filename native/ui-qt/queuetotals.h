#pragma once
#include <QHash>

namespace transfer {
// Replace the last sample per job. Progress callbacks are absolute, not deltas.
class Totals {
  struct Sample { qint64 size, bytes, speed; };
  QHash<quint64, Sample> samples;
  long double knownSize=0;
  void account(const Sample & s, int sign) {
    if (s.size < 0) unknown += sign;
    else {
      remaining += sign * qMax<qint64>(0, s.size - s.bytes);
      knownSize += sign * static_cast<long double>(s.size);
    }
    rate += sign * s.speed;
  }
public:
  qint64 remaining = 0, rate = 0;
  int unknown = 0;
  int openCount() const { return samples.size(); }
  bool empty() const { return samples.isEmpty(); }
  int percent() const {
    if (unknown || knownSize<=0) return -1;
    return qBound(0,int(100*(knownSize-remaining)/knownSize),100);
  }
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
  qint64 bytesLeft(quint64 id) const {
    const auto it=samples.constFind(id);
    if (it==samples.cend() || it->size<0) return -1;
    return qMax<qint64>(0,it->size-it->bytes);
  }
  qint64 secondsLeft() const {
    if (unknown || !rate) return -1;
    return remaining / rate + (remaining % rate != 0);
  }
};
}

#include <algorithm>
#include <cmath>
#include <limits>
#include <QString>

namespace transfer {
class QueueEstimate {
  struct Meter {
    qint64 at=0,bytes=0;
    QList<double> rates;
  };
  QHash<quint64,Meter> meters;
public:
  enum State { Running, Ready, Paused, Approval, Scheduled };
  struct Task {
    quint64 id;
    QString server;
    qint64 remaining;
    State state;
    int cap;
    qint64 maxBytes=0;
  };
  struct Result {
    qint64 seconds=-1;
    int paused=0,approval=0,scheduled=0,unknown=0;
  };
  void reset(quint64 id) { meters.remove(id); }
  void sample(quint64 id,qint64 bytes,qint64 now) {
    auto it=meters.find(id);
    if (it==meters.end() || bytes<it->bytes || now-it->at>3000) {
      meters.insert(id,Meter{now,bytes,{}});
      return;
    }
    if (now-it->at<500) return;
    it->rates.append(1000.*(bytes-it->bytes)/(now-it->at));
    if (it->rates.size()>5) it->rates.removeFirst();
    it->at=now;
    it->bytes=bytes;
  }
  double rate(quint64 id) const {
    auto it=meters.constFind(id);
    if (it==meters.cend() || it->rates.size()<3) return 0;
    auto values=it->rates;
    std::sort(values.begin(),values.end());
    return values[values.size()/2];
  }
  Result calculate(const QList<Task> &tasks,int parallel) const {
    Result result;
    struct Group { double rate=0; int active=0; QList<double> ends; };
    QHash<QString,Group> groups;
    QList<double> ends;
    double duration=0;
    // Already running jobs retain their slots even after a limit reduction.
    // Each new job waits for both a global and a server slot to become free.
    auto schedule=[&](const Task &job,double speed) {
      if (job.maxBytes>0) speed=qMin(speed,double(job.maxBytes));
      if (speed<=0 || job.remaining<=0) {++result.unknown;return;}
      auto &group=groups[job.server];
      auto reserve=[](QList<double> &queue,int limit) {
        double start=0;
        while (queue.size()>=qMax(limit,1)) {
          auto next=std::min_element(queue.begin(),queue.end());
          start=*next;
          queue.erase(next);
        }
        return start;
      };
      double start=0;
      if (job.state==Ready) start=qMax(reserve(ends,parallel),reserve(group.ends,job.cap));
      const auto finish=start+job.remaining/speed;
      ends.append(finish);
      group.ends.append(finish);
      duration=qMax(duration,finish);
    };
    for (const auto &job:tasks) {
      if (job.state==Paused) ++result.paused;
      else if (job.state==Approval) ++result.approval;
      else if (job.state==Scheduled) ++result.scheduled;
      else if (job.state==Running) {
        const auto speed=rate(job.id);
        if (speed>0) {
          auto &group=groups[job.server];
          group.rate+=speed;
          ++group.active;
        }
        schedule(job,speed);
      }
    }
    for (const auto &job:tasks) if (job.state==Ready) {
      const auto &group=groups[job.server];
      schedule(job,group.active?group.rate/group.active:0);
    }
    if (duration>0 && duration<double(std::numeric_limits<qint64>::max()))
      result.seconds=qint64(std::ceil(duration));
    return result;
  }
};
}
