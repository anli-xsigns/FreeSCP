#pragma once
#include "portable.h"
#include <future>
#include "checksums.h"
#include "uicommon.h"
#include <QDir>
#include <QPushButton>
#include <QSaveFile>
#include "writeguard.h"
#include <QStandardPaths>
#include <QUuid>

namespace editguard {
inline QByteArray digest(const QByteArray &bytes) {
  return QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex();
}

inline QByteArray version(QString path,bool remote) {
  std::string error;
  checksums::File file{path,remote};
  file.meta=transfer::inspectPath(path,remote,error);
  if (!error.empty() || file.meta.link || file.meta.folder) return {};
  if (!file.meta.exists) return "missing";
  file.native=remote && engine::serverSha256Supported();
  return file.compute([](qint64){ return false; }) ? file.digest : QByteArray();
}

inline QString preserve(QWidget *parent,QString source,const QByteArray *bytes=nullptr) {
  const auto dir=portable::state(QStandardPaths::AppLocalDataLocation)+
      "/recovery/"+QUuid::createUuid().toString(QUuid::WithoutBraces);
  const auto path=QDir(dir).filePath(QFileInfo(source).fileName());
  bool ok=writeGuard::allow(false,path.toStdString()) && QDir().mkpath(dir) && QFile::setPermissions(dir,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
  if (ok && bytes) {
    QSaveFile out(path);
    ok=out.open(QIODevice::WriteOnly) && out.write(*bytes)==bytes->size() && out.commit();
  } else if (ok) ok=QFile::copy(source,path);
  appMessage(parent,FscText::tr("Recovery copy"),ok ? FscText::tr("Your changes were saved separately.")+"\n"+path :
             FscText::tr("Could not create a separate copy. Keep the working file open.")+"\n"+source);
  return ok ? path : QString();
}

inline bool upload(QString local,QString target,const QByteArray &expected,std::string &error,
                   std::function<bool()> stop=[] {return false;},
                   std::function<bool(QString)> staged={},std::function<void()> concurrent={}) {
  if (!writeGuard::allow(true,target.toStdString(),&error)) return false;
  const auto dir=QFileInfo(target).path();
  if (!engine::editorSftp()) {
    if (staged || stop() || expected!=version(target,true)) { error="Target changed"; return false; }
    return engine::uploadToRemote(local.toStdString(),dir.toStdString(),&error,true);
  }
  // Stage under a unique sibling. Never unlink the original to retry an upload.
  const auto name=".freescp-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
  const auto path=QDir(dir).filePath(name);
  engine::TransferSettings binary;
  binary.targetName=name.toStdString();
  binary.mode=0;
  binary.resume=2;
  binary.setRights=true;
  try { binary.rightsOctal=expected=="missing" ? "600" : engine::remoteFileOctal(target.toStdString()); }
  catch (...) { error="Cannot verify permissions"; return false; }
  if (binary.rightsOctal.empty()) { error="Cannot verify permissions"; return false; }
  if (stop()) return false;
  auto transfer=[&] {
    if (!concurrent) return engine::uploadToRemote(local.toStdString(),dir.toStdString(),&error,false,&binary);
    const auto session=engine::activeSessionId();
    auto job=engine::deploymentStage(session,local.toStdString(),dir.toStdString(),binary);
    if (!job) return false;
    auto work=std::async(std::launch::async,std::move(job));
    concurrent();
    return work.get() && engine::activeSessionId()==session;
  };
  if (!transfer()) {
    std::string ignored;
    const auto partial=transfer::inspectPath(path,true,ignored);
    if (ignored.empty() && partial.exists && !partial.folder && !partial.link)
      engine::remoteDelete(path.toStdString(),&ignored,true);
    return false;
  }
  auto cleanup=qScopeGuard([&]{ std::string ignored; engine::remoteDelete(path.toStdString(),&ignored,true); });
  if (stop() || (staged && !staged(path)) || stop() || version(target,true)!=expected || stop()) {
    error="Target changed during transfer or transfer cancelled";
    return false;
  }
  if (!engine::publishEditorFile(path.toStdString(),target.toStdString(),expected!="missing",error)) return false;
  cleanup.dismiss();
  return true;
}

enum class Action { Cancel, Write, Reload, Copy };
inline Action decide(QWidget *parent, const QString &target, int session, const QByteArray &original, QByteArray &expected,bool allowReload=true) {
  const bool remote=session!=0;
  auto current=[&] { return !remote || engine::activeSessionId()==session; };
  if (!current()) return Action::Cancel;
  auto &latest=expected;
  latest=version(target,remote);
  if (latest.size()==64 && latest==original) return Action::Write;
  for (;;) {
    const auto connection=remote ? QString::fromStdString(engine::sessionLabel(engine::sessionIndex(session))) : FscText::tr("Local");
    const auto reason=latest.isEmpty() ? FscText::tr("Could not verify the destination.") :
        latest=="missing" ? FscText::tr("The destination was deleted.") : FscText::tr("The destination changed.");
    QMessageBox dialog(QMessageBox::Warning,FscText::tr("Save conflict"),reason+"\n"+connection+"\n"+target,
                       QMessageBox::Cancel,parent);
    dialog.setObjectName("editConflict");
    dialog.setTextFormat(Qt::PlainText);
    dialog.setDefaultButton(QMessageBox::Cancel);
    auto copy=dialog.addButton(FscText::tr("Save separate copy"),QMessageBox::ActionRole);
    copy->setObjectName("keepCopy");
    auto reload=dialog.addButton(FscText::tr("Reload and discard edits"),QMessageBox::ActionRole);
    reload->setObjectName("reloadTarget");
    reload->setEnabled(allowReload && latest.size()==64);
    auto write=dialog.addButton(latest=="missing" ? FscText::tr("Recreate") : FscText::tr("Overwrite"),
                                QMessageBox::DestructiveRole);
    write->setObjectName("replaceTarget");
    write->setEnabled(!latest.isEmpty());
    dialog.exec();
    if (dialog.clickedButton()==copy) return Action::Copy;
    if (!current() || latest.isEmpty() || (dialog.clickedButton()!=reload && dialog.clickedButton()!=write)) return Action::Cancel;
    auto checked=version(target,remote);
    if (checked==latest) return dialog.clickedButton()==write ? Action::Write : Action::Reload;
    latest=checked;
  }
}
}
