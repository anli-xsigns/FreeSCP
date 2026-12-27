#pragma once
#include "writeguard.h"
#include "editguard.h"
#include "transferjob.h"

namespace transfer {
inline QString appendFile(const Job &job,const std::function<bool()> &stop) {
  const auto failed=QString("failed: append not verified, inspect target before retry");
  if (!writeGuard::allow(job.upload,job.destination.toStdString())) return failed;
  if (job.appendExpected.size()!=64 || job.move || job.folder || job.settings.mode!=0 ||
      ((job.upload || job.download) && job.session!=engine::activeSessionId())) return failed;
  QTemporaryDir stage;
  if (!stage.isValid()) return failed;
  const auto path=job.upload ? stage.filePath("combined") : job.destination;
  QSaveFile out(path);
  if (!out.open(QIODevice::WriteOnly)) return failed;
  QCryptographicHash hash(QCryptographicHash::Sha256);
  auto write=[&](const QByteArray &block) {
    hash.addData(block);
    return out.write(block)==block.size();
  };
  auto cancel=[&](qint64){return stop();};
  if (!content::read(job.destination,job.upload,job.appendSize,cancel,write) ||
      hash.result().toHex()!=job.appendExpected ||
      !content::read(job.source,job.download,job.size,cancel,write) || stop())
    return stop()?QString("cancelled"):failed;
  const auto expected=hash.result().toHex();
  if (!job.upload && editguard::version(job.destination,false)!=job.appendExpected) return failed;
  if (stop() || !out.commit()) return failed;
  if (job.upload) {
    std::string error;
    if (!engine::editorSftp() || !editguard::upload(path,job.destination,job.appendExpected,error,stop)) return failed;
  }
  return editguard::version(job.destination,job.upload)==expected ? QString("done") : failed;
}
}
