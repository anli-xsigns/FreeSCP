#pragma once
#include "transferjob.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <QRegularExpression>

namespace transfer {
template<class Endpoint>
QString endpointId(const Endpoint & e)
{
  const QJsonArray fields{QString::fromStdString(e.host), QString::fromStdString(e.user),
                          e.port, int(e.protocol), e.tls, e.explicitTls};
  return QCryptographicHash::hash(QJsonDocument(fields).toJson(QJsonDocument::Compact),
                                  QCryptographicHash::Sha256).toHex();
}

// Serialize only explicit job fields. No session options, URLs, errors or credentials.
inline QJsonArray encode(const Job & j)
{
  const auto & s = j.settings;
  QJsonArray row{j.source, j.destination, j.download, j.upload, j.move, j.confirm,
          j.size, j.modified, j.priority, j.retries, j.pause->individual,
          j.site, j.endpoint, j.interrupted, j.folder,
          s.mode, QString::fromStdString(s.textMask), s.preserveTime, s.setRights,
          QString::fromStdString(s.rightsOctal), s.fileNameCase, s.resume,
          qint64(s.resumeThresholdKB), s.speedLimitKB, QString::fromStdString(s.fileMask),
          s.newerOnly, s.excludeHidden};
  if (s.namePolicy && s.nameReplacement>=2 && !s.targetName.empty()) {
    row.append(QJsonObject{{"literal",QString::fromStdString(s.targetName)},{"policy",s.namePolicy},{"mapping",s.nameReplacement}});
    row.append(s.verifyContent);
  } else {
    if (!s.targetName.empty() || s.verifyContent) row.append(QString::fromStdString(s.targetName));
    if (s.verifyContent) row.append(true);
  }
  if (j.deferred) row.append(QJsonObject{{"offline",j.earliest},{"sha256",QString::fromLatin1(j.sourceHash)}});
  if (j.startAt) row.append(QJsonArray{j.startAt,j.scheduleId,j.backgroundStart,j.scheduledHold});
  if (!j.reportOrigin.isEmpty()) row.append(QJsonObject{{"report",j.reportOrigin},{"change",j.sourceChange}});
  return row;
}

inline bool decode(const QJsonArray & original, Job & j)
{
  auto a=original;
  if (a.size()>27 && a.last().toObject().contains("report")) {
    const auto info=a.takeAt(a.size()-1).toObject();
    j.reportOrigin=info["report"].toString();
    if (!QRegularExpression("^[0-9]{10,16}-[a-f0-9-]{36}$").match(j.reportOrigin).hasMatch()) return false;
    j.sourceChange=info["change"].toInteger();
    j.manualRetry=true;
  }
  if (a.size()>27 && a.last().isArray()) {
    const auto when=a.takeAt(a.size()-1).toArray();
    if (when.size()!=4) return false;
    j.startAt=when[0].toInteger();
    j.scheduleId=when[1].toString();
    j.backgroundStart=when[2].toBool();
    j.scheduledHold=when[3].toBool();
    if (j.startAt<=0 || QUuid(j.scheduleId).isNull() ||
        QUuid(j.scheduleId).toString(QUuid::WithoutBraces)!=j.scheduleId) return false;
  }
  if (a.size()>27 && a.last().isObject()) {
    auto data=a.takeAt(a.size()-1).toObject();
    j.deferred=true;
    j.earliest=data["offline"].toInteger();
    j.sourceHash=data["sha256"].toString().toLatin1();
    if (j.earliest<1 || j.backgroundStart || (j.startAt && j.startAt!=j.earliest)) return false;
  }
  if (a.size() != 27 && a.size() != 28 && a.size()!=29) return false;
  j.source = a[0].toString();
  j.destination = a[1].toString();
  j.download = a[2].toBool();
  j.upload = a[3].toBool();
  j.move = a[4].toBool();
  j.confirm = a[5].toBool();
  j.size = a[6].toInteger();
  j.modified = a[7].toInteger();
  j.priority = a[8].toInt();
  j.retries = a[9].toInt();
  j.pause->individual = a[10].toBool();
  j.site = a[11].toString();
  j.endpoint = a[12].toString();
  j.interrupted = a[13].toBool();
  j.folder = a[14].toBool();
  auto & s = j.settings;
  s.mode = a[15].toInt();
  s.textMask = a[16].toString().toStdString();
  s.preserveTime = a[17].toBool();
  s.setRights = a[18].toBool();
  s.rightsOctal = a[19].toString().toStdString();
  s.fileNameCase = a[20].toInt();
  s.resume = a[21].toInt();
  s.resumeThresholdKB = a[22].toInteger();
  s.speedLimitKB = a[23].toInt();
  s.fileMask = a[24].toString().toStdString();
  s.newerOnly = a[25].toBool();
  s.excludeHidden = a[26].toBool();
  j.operation = j.move ? "Move" : j.download ? "Download" : j.upload ? "Upload" : "Copy";
  j.restored = true;
  if (j.deferred && (j.upload==j.download || j.move || j.folder || j.site.isEmpty() || j.endpoint.isEmpty() ||
      (j.upload && j.sourceHash.size()!=64) || (j.download && !j.sourceHash.isEmpty()) ||
      j.source!=QDir::cleanPath(j.source) || j.destination!=QDir::cleanPath(j.destination))) return false;
  auto name = QFileInfo(j.source).fileName();
  if (j.download || j.upload) {
    if (s.fileNameCase == 1) name = name.toUpper();
    if (s.fileNameCase == 2) name = name.toLower();
  }
  if (a.size()==29 && a[27].isObject()) {
    const auto literal=a[27].toObject();
    s.namePolicy=literal.value("policy").toInt();
    s.nameReplacement=literal.value("mapping").toInt();
    name=literal.value("literal").toString();
    if (s.namePolicy<1 || s.namePolicy>2 || s.nameReplacement<2 || s.nameReplacement>3 ||
        name.isEmpty() || name=="." || name==".." || name.contains('/') || name.contains('\\') ||
        name.contains('\0') || name.contains('\r') || name.contains('\n') || name.toUtf8().size()>255) return false;
    s.targetName=name.toStdString();
    s.verifyContent=a[28].toBool();
  } else {
    if (a.size()==29 && !a[28].toBool()) return false;
    s.verifyContent=a.size()==29;
    if (a.size() == 28 || (s.verifyContent && !a[27].toString().isEmpty())) {
      name = a[27].toString();
      if (!validTargetName(name)) return false;
      s.targetName = name.toStdString();
    }
  }
  return encode(j) == original && !(j.download && j.upload) && j.priority >= 0 && j.priority <= 2 &&
         j.retries >= 0 && j.retries <= 3 && j.size >= -1 &&
         s.mode >= 0 && s.mode <= 2 && s.resume >= 0 && s.resume <= 2 &&
         s.fileNameCase >= 0 && s.fileNameCase <= 2 && s.speedLimitKB >= 0 &&
         s.resumeThresholdKB >= 0 && s.resumeThresholdKB <= INT_MAX &&
         j.source.startsWith('/') && j.destination.startsWith('/') &&
         !j.source.contains(QChar::Null) && !j.destination.contains(QChar::Null) &&
         name != "." && name != ".." && !name.isEmpty() && QFileInfo(j.destination).fileName() == name;
}

class QueueStore {
  static QByteArray pack(const QJsonArray & jobs) {
    const auto data = QJsonDocument(jobs).toJson(QJsonDocument::Compact);
    const QString sum = QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
    return QJsonDocument(QJsonArray{sum, jobs}).toJson(QJsonDocument::Compact);
  }
  QString path;
  std::unique_ptr<QLockFile> lock;
  QByteArray last;
public:
  QString load(const QString & dir, QList<Job> & jobs) {
    if (dir.isEmpty()) return {};
    if (!QDir().mkpath(dir)) return "Cannot create queue directory.";
    const auto file = dir + "/queue-v1.json";
    lock = std::make_unique<QLockFile>(file + ".lock");
    lock->setStaleLockTime(0);
    if (!lock->tryLock()) return "Queue recovery unavailable. Another instance may be running.";
    QFile f(file);
    if (f.exists()) {
      const QString error = "Invalid queue file. No jobs loaded. Check " + file;
      if (!f.open(QIODevice::ReadOnly) || f.size() > 32 * 1024 * 1024) return error;
      last = f.readAll();
      const auto doc = QJsonDocument::fromJson(last);
      if (!doc.isArray() || doc.array().size() != 2 || pack(doc.array().at(1).toArray()) != last) return error;
      QList<Job> checked;
      for (const auto & value : doc.array().at(1).toArray()) {
        Job j;
        if (!decode(value.toArray(), j)) return error;
        checked.append(j);
      }
      jobs = checked;
    }
    path = file;
    return {};
  }

  bool save(const QJsonArray & jobs, bool verify = false) {
    if (path.isEmpty()) return !verify;
    if (verify) {
      for (const auto & item : jobs) {
        Job job;
        if (!decode(item.toArray(), job)) return false;
      }
    }
    const auto bytes = pack(jobs);
    if (!verify && (bytes == last || (last.isEmpty() && jobs.isEmpty()))) return true;
    QSaveFile f(path);
    if (bytes.size() > 32 * 1024 * 1024 || !f.open(QIODevice::WriteOnly) ||
        !f.setPermissions(QFile::ReadOwner | QFile::WriteOwner) ||
        f.write(bytes) != bytes.size() || !f.commit()) return false;
    if (verify) {
      QFile saved(path);
      if (!saved.open(QIODevice::ReadOnly) || saved.read(bytes.size() + 1) != bytes) {
        last.clear();
        return false;
      }
    }
    last = bytes;
    return true;
  }
};
}
