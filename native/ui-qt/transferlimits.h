#pragma once
#include "enginebridge.h"
#include <QSettings>
#include <QElapsedTimer>
#include <QHash>
#include <QLabel>
#include <QCryptographicHash>
#include <QSpinBox>
#include <QFormLayout>
#include "translations.h"

namespace transfer {
template<class Endpoint>
QString serverKey(const Endpoint & e)
{
  int port = e.port;
  if (port <= 0) {
    if (e.protocol == engine::Protocol::Ftp) port = e.tls && !e.explicitTls ? 990 : 21;
    else if (e.protocol == engine::Protocol::WebDav || e.protocol == engine::Protocol::S3)
      port = e.tls ? 443 : 80;
    else port = 22;
  }
  auto host = QString::fromStdString(e.host).trimmed().toCaseFolded();
  if (host.endsWith('.')) host.chop(1);
  if (host.isEmpty()) return {};
  return QString("%1:%2:%3").arg(int(e.protocol)).arg(port).arg(host);
}

// Per-server controller. Samples are deltas measured on the monotonic clock.
// A single trial slot is retained only after three saturated intervals.
struct Adaptive {
  enum Reason { Baseline, Trial, Gain, Flat, Busy };
  struct State {
    int limit=1, samples=0;
    qint64 last=-1, cooldown=0, pressure=-1;
    double baseline=0, sum=0;
    Reason reason=Baseline;
  };
  bool enabled=QSettings().value("prefs/adaptiveSlots",false).toBool();
  QHash<QString,State> states;
  void enable(bool on) {
    if (enabled!=on) states.clear();
    enabled=on;
    QSettings().setValue("prefs/adaptiveSlots",on);
  }
  int effective(const QString &key,int manual) const {
    return enabled && !key.isEmpty()?qMin(manual,states.value(key).limit):manual;
  }
  void overload(const QString &key,const QString &error,qint64 now) {
    if (!enabled || key.isEmpty()) return;
    const auto msg=error.toLower();
    if (!msg.contains("too many connections") && !msg.contains("too many requests") &&
        !msg.contains("server busy") && !msg.contains("server overloaded") &&
        !msg.contains("421 ") && !msg.contains("429 ") && !msg.contains("503 ")) return;
    auto &s=states[key];
    if (s.pressure<0 || now-s.pressure>30000) { s.pressure=now; return; }
    s.pressure=-1;
    s.limit=qMax(1,s.limit-1);
    s.reason=Busy;
    s.cooldown=now+30000;
    s.sum=s.samples=0;
    s.last=now;
  }
  void sample(const QString &key,int manual,int count,bool waiting,qint64 bytes,qint64 now) {
    if (!enabled || key.isEmpty()) return;
    auto &s=states[key];
    const auto interval=now-s.last;
    const bool start=s.last<0;
    s.last=now;
    if (s.limit> manual) { s.limit=manual; s.reason=Baseline; s.sum=s.samples=0; }
    if (start || now<s.cooldown || interval<1000 || interval>5000 || count!=s.limit ||
        bytes<=0 || (s.reason!=Trial && (!waiting || s.limit>=manual))) {
      s.sum=s.samples=0;
      return;
    }
    s.sum+=double(bytes)/interval;
    if (++s.samples<3) return;
    const auto rate=s.sum/s.samples;
    s.sum=s.samples=0;
    if (s.reason==Trial) {
      if (rate>=s.baseline*1.15) s.reason=Gain;
      else { --s.limit; s.reason=Flat; }
      s.cooldown=now+(s.reason==Flat?30000:8000);
    } else {
      s.baseline=rate;
      ++s.limit;
      s.reason=Trial;
    }
  }
  QString reason(const QString &key) const {
    switch (states.value(key).reason) {
      case Trial: return FscText::tr("Testing one more slot");
      case Gain: return FscText::tr("Throughput increased");
      case Flat: return FscText::tr("No sustained gain");
      case Busy: return FscText::tr("Server overloaded");
      default: return FscText::tr("Measuring throughput");
    }
  }
};

struct Limits {
  int global = 2;
  QVariantMap servers;

  static QString key(const QString & server) {
    return QCryptographicHash::hash(server.toUtf8(), QCryptographicHash::Sha256).toHex();
  }
  static bool valid(int value) { return value >= 1 && value <= 9; }
  void load(QSettings & settings) {
    const int count = settings.value("prefs/parallelMax", 2).toInt();
    global = valid(count) ? count : 2;
    servers = settings.value("prefs/serverLimits").toMap();
  }
  int perServer(const QString & server) const {
    if (server.isEmpty()) return 0;
    const int n = servers.value(key(server)).toInt();
    return valid(n) ? n : 0;
  }
  bool save(int count, const QString & server, int value) {
    if (!valid(count) || (value && (!valid(value) || server.isEmpty()))) return false;
    global = count;
    if (value) servers.insert(key(server), value);
    else if (!server.isEmpty()) servers.remove(key(server));
    QSettings settings;
    settings.setValue("prefs/parallelMax", global);
    settings.setValue("prefs/serverLimits", servers);
    return true;
  }

  QSpinBox * addServerField(QFormLayout * form, const QString & server, const QString & label) const {
    auto * spin = new QSpinBox;
    spin->setObjectName("serverLimit");
    spin->setRange(0, 9);
    spin->setSpecialValueText(FscText::tr("Use global limit"));
    spin->setValue(perServer(server));
    spin->setEnabled(!server.isEmpty());
    auto * caption = new QLabel(server.isEmpty() ? FscText::tr("No server selected") :
                              FscText::tr("Transfers to %1:").arg(label));
    caption->setTextFormat(Qt::PlainText);
    caption->setWordWrap(true);
    form->addRow(caption, spin);
    return spin;
  }
};
}
