#pragma once
#include "enginebridge.h"
#include <QFileInfo>
#include <QString>
#include <atomic>
#include <memory>

namespace transfer {
struct Job {
  quint64 id = 0;
  int session = 0;
  QString source, destination, operation;
  bool download = false, upload = false, move = false, editor = false;
  bool confirm = true;
  engine::TransferSettings settings;
  std::shared_ptr<std::atomic<bool>> cancelled = std::make_shared<std::atomic<bool>>(false);
  qint64 size = -1;

  QString execute(int handle, const std::atomic<bool> & cancel) const {
    if (cancel.load()) return "cancelled";
    const auto src = source.toStdString();
    const auto dir = QFileInfo(destination).path().toStdString();
    std::string error;
    bool ok;
    if (download)
      ok = handle ? engine::downloadVia(handle, src, dir, &error, &settings)
                  : engine::downloadFromRemote(src, dir, &error, false, &settings);
    else if (upload)
      ok = handle ? engine::uploadVia(handle, src, dir, &error, &settings)
                  : engine::uploadToRemote(src, dir, &error, editor, &settings);
    else ok = engine::copyFile(src, destination.toStdString());
    if (cancel.load()) return "cancelled";
    if (!ok) return "failed: " + QString::fromStdString(error.empty() ? "copy unsuccessful" : error);
    if (!move) return "done";
    // The engine can report success after filtering out files. Do not remove
    // the original when the operation could have skipped part of the tree.
    if ((download || upload) && (settings.newerOnly || settings.excludeHidden || !settings.fileMask.empty()))
      return "partial: filtered copy, source retained";
    const QFileInfo file(source);
    if (cancel.load()) return "cancelled";
    ok = download ? engine::remoteDelete(src, &error, true)
                  : engine::localDelete(file.path().toStdString(), file.fileName().toStdString(), &error);
    return ok ? QString("done") : "partial: copied, source removal failed: " + QString::fromStdString(error);
  }
};
}
