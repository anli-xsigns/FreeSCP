#pragma once
#include "transferjob.h"
#include "transferlimits.h"
#include "bandwidthschedule.h"
#include <algorithm>
#include <climits>

namespace transfer {
struct Bandwidth {
  RateSchedule schedule;
  int global = 0;
  QVariantMap profiles;
  QHash<int, int> direct;

  static int valid(int kb) { return kb >= 0 && kb <= 10000000 ? kb : 0; }

  void load(QSettings & s) {
    schedule.load(s);
    global = valid(s.value("prefs/bandwidthKB").toInt());
    profiles = s.value("prefs/profileBandwidthKB").toMap();
  }
  int connection(const QString & site, int session) const {
    return site.isEmpty() ? direct.value(session) : valid(profiles.value(Limits::key(site)).toInt());
  }
  void save(int total, const QString & site, int session, int profile) {
    global = valid(total);
    if (!site.isEmpty()) {
      if (profile) profiles.insert(Limits::key(site), valid(profile));
      else profiles.remove(Limits::key(site));
    } else if (session) {
      if (profile) direct.insert(session, valid(profile));
      else direct.remove(session);
    }
    QSettings settings;
    settings.setValue("prefs/bandwidthKB", global);
    settings.setValue("prefs/profileBandwidthKB", profiles);
  }

  // Share a byte budget equally, redistributing the unused share of capped jobs.
  // Apply each profile budget before the global budget. Zero means unlimited.
  using Rates = QHash<quint64, unsigned long>;
  static void divide(Rates & rates, QList<quint64> ids, int kb) {
    if (!kb || ids.isEmpty()) return;
    auto cap = [&](quint64 id) { return rates.value(id) ? rates.value(id) : ULONG_MAX; };
    std::sort(ids.begin(), ids.end(), [&](auto a, auto b) { return cap(a) < cap(b); });
    unsigned long left = static_cast<unsigned long>(kb) * 1024;
    auto count = static_cast<unsigned long>(ids.size());
    for (const auto id : ids) {
      const auto rate = std::min(cap(id), left / count--);
      rates[id] = rate;
      left -= rate;
    }
  }
  void distribute(const QHash<quint64, Job> & jobs, const QSet<quint64> & running,
                  const QSet<quint64> & parked) const {
    Rates rates;
    QHash<QString, QList<quint64>> groups;
    for (auto id : running) {
      if (parked.contains(id)) continue;
      const auto & job = jobs.constFind(id).value();
      rates[id] = static_cast<unsigned long>(valid(job.settings.speedLimitKB)) * 1024;
      if (job.session) groups[job.site.isEmpty() ? "#" + QString::number(job.session) : "@" + job.site].append(id);
    }
    for (const auto & ids : groups) {
      const auto & job = jobs.constFind(ids.first()).value();
      const int timed=job.site.isEmpty()?0:schedule.caps.value(job.site);
      divide(rates, ids, RateSchedule::tighter(connection(job.site,job.session),timed));
    }
    divide(rates, rates.keys(), RateSchedule::tighter(global,schedule.caps.value(QString())));
    for (auto it = rates.cbegin(); it != rates.cend(); ++it)
      jobs.constFind(it.key()).value().rate->store(it.value());
  }

  static QSpinBox * field(int kb, const QString & id) {
    auto * spin = new QSpinBox;
    spin->setObjectName(id);
    spin->setRange(0, 10000000);
    spin->setSuffix(" KB/s");
    spin->setSpecialValueText(FscText::tr("Unlimited"));
    spin->setValue(kb);
    return spin;
  }
};
}
