#pragma once
#include "enginebridge.h"
#include <QSettings>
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
