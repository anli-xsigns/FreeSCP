#pragma once
#include "enginebridge.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <functional>
#include <memory>

namespace content {
using Stop = std::function<bool(qint64)>;
using Block = std::function<bool(const QByteArray &)>;

// The caller owns the foreground transfer slot until this worker returns.
// No queue records, editor watchers, resume files or automatic retries.
inline bool read(QString path, bool remote, qint64 size, const Stop &stop, const Block &consume) {
  if (stop(0)) return false;
  std::unique_ptr<QTemporaryDir> temp;
  if (remote) {
    const auto name = QFileInfo(path).fileName();
    if (name.isEmpty() || name=="." || name=="..") return false;
    temp = std::make_unique<QTemporaryDir>(QDir::tempPath()+"/freescp-read-XXXXXX");
    if (!temp->isValid()) return false;
    engine::TransferSettings binary;
    binary.resume = 2;
    binary.mode = 0;
    std::string error;
    engine::setProgressSink([&](const engine::TransferProgress &p) {
      return stop(p.transferred) || (size>=0 && (p.total>size || p.transferred>size));
    });
    auto cleanup = qScopeGuard([]{engine::setProgressSink({});});
    // Use the actual private directory for write checks (macOS /var is a link).
    const auto target=QFileInfo(temp->path()).canonicalFilePath();
    if (target.isEmpty() || !engine::downloadFromRemote(path.toStdString(),target.toStdString(),&error,false,&binary)) return false;
    path = temp->filePath(name);
  }
  QFileInfo meta(path);
  QFile file(path);
  if (meta.isSymLink() || !meta.isFile() || (size>=0 && meta.size()!=size) || !file.open(QIODevice::ReadOnly)) return false;
  qint64 done = 0;
  while (!file.atEnd()) {
    if (stop(remote ? size : done)) return false;
    auto block = file.read(128*1024);
    done += block.size();
    if (block.isEmpty() || (size>=0 && done>size) || !consume(block)) return false;
  }
  return (size<0 || done==size) && file.error()==QFileDevice::NoError && !stop(done);
}
}
