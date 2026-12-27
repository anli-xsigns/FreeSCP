#pragma once
#include <QSettings>
#include <QHash>
#include <chrono>
#include <mutex>
#include <atomic>

namespace production {
struct Lease {
  QString site;
  qint64 until;
};
inline std::mutex mutex;
inline std::atomic<unsigned> lockGeneration{0};
inline QHash<int,Lease> leases;
inline qint64 now() {
  using namespace std::chrono;
  return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
inline bool marked(const QString &site) {
  return !site.isEmpty() && QSettings().value("production/"+site).toBool();
}
inline void revoke(int session=0) {
  std::lock_guard<std::mutex> lock(mutex);
  ++lockGeneration;
  if (session) leases.remove(session);
  else leases.clear();
}
inline bool set(const QString &site,bool on) {
  if (site.isEmpty()) return false;
  QSettings db;
  if (on) db.setValue("production/"+site,true);
  else db.remove("production/"+site);
  db.sync();
  std::lock_guard<std::mutex> lock(mutex);
  for (auto it=leases.begin();it!=leases.end();) {
    if (it->site==site) it=leases.erase(it);
    else ++it;
  }
  return db.status()==QSettings::NoError;
}
inline void grant(const QString &site,int session,int minutes,qint64 start=now()) {
  if (!marked(site) || session<=0 || minutes<1 || minutes>60) return;
  std::lock_guard<std::mutex> lock(mutex);
  leases.insert(session,{site,start+minutes*60000LL});
}
inline bool permitted(const QString &site,int session,qint64 stamp=now()) {
  std::lock_guard<std::mutex> lock(mutex);
  const auto it=leases.find(session);
  if (it==leases.end() || it->site!=site) return false;
  if (stamp<it->until) return true;
  leases.erase(it);
  return false;
}
inline bool authorize(const std::string &id,int session,bool automated) {
  auto site=QString::fromStdString(id);
  if (!marked(site)) return true;
  return !automated && permitted(site,session);
}
}
