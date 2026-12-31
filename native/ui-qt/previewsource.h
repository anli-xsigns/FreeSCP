#pragma once
#include "preview.h"
#include "enginebridge.h"
#include "translations.h"
#include <QApplication>
#include <QFileInfo>
#include <QDir>
#include <memory>
#include <QProgressDialog>
#include <QScopeGuard>
#include <QTemporaryDir>

struct PreviewSource {
  QString path;
  std::unique_ptr<QTemporaryDir> temp;
  bool load(QWidget *parent, QString source, bool remote, std::function<bool()> current, QString &error, bool limited=true, bool inlineView=false) {
    if (!remote) {
      path = source;
      return current();
    }
    temp = std::make_unique<QTemporaryDir>(QDir::tempPath()+"/freescp-preview-XXXXXX");
    const auto name = QFileInfo(source).fileName();
    error = FscText::tr("Could not download preview.");
    if (!temp->isValid() || name.isEmpty() || name=="." || name=="..") return false;
    QProgressDialog progress(name,FscText::tr("Stop"),0,100,parent);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    progress.setMinimumDuration(inlineView ? INT_MAX : 0);
    progress.setValue(0);
    if (!inlineView) progress.show();
    bool cancelled = false, tooLarge = false;
    engine::setProgressSink([&](const engine::TransferProgress &p) {
      if (!inlineView && p.total>0) progress.setValue(qBound(0,int(100.*p.transferred/p.total),100));
      QApplication::processEvents();
      tooLarge = limited && (tooLarge || p.total>64*1024*1024 || p.transferred>64*1024*1024);
      cancelled = cancelled || tooLarge || progress.wasCanceled() || !current();
      return cancelled;
    });
    auto cleanup = qScopeGuard([]{ engine::setProgressSink({}); });
    std::string reason;
    engine::TransferSettings settings;
    settings.resume = 2;
    settings.mode = 0;
    const bool ok = engine::downloadFromRemote(source.toStdString(),temp->path().toStdString(),&reason,false,&settings);
    if (tooLarge) { error = FscText::tr("Preview size limit is 64 MiB."); return false; }
    if (cancelled || progress.wasCanceled() || !current()) { error.clear(); return false; }
    path = temp->filePath(name);
    if (!ok || !QFileInfo(path).isFile() || QFileInfo(path).isSymLink() ||
        !QFile::setPermissions(path,QFile::ReadOwner)) return false;
    error.clear();
    return true;
  }
};
