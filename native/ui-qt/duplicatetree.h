#pragma once
#include "writeguard.h"
#include "overwrite.h"
#include "fileversions.h"
#include <QApplication>
#include <QInputDialog>
#include <QMessageBox>
#include <QProgressDialog>
#include <QSaveFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QStorageInfo>
#include <QCryptographicHash>

// Work one entry at a time. Recursive protocol commands can follow directory
// links and cannot apply the user's conflict decision to individual children.
inline QString duplicateTree(QWidget *parent, QString source, QString directory, QString name, bool remote,
                             bool singleFtp=false, qint64 available=-1) {
  using namespace transfer;
  const auto unsafe = FscText::tr("Invalid or overlapping paths, symbolic link or unavailable directory.");
  const auto cancelled = FscText::tr("Cancelled. Any files already copied remain at the destination.");
  std::string error;
  const int session = remote ? engine::activeSessionId() : 0;
  auto connected = [&] { return !remote || (engine::activeSessionId() == session && engine::remoteConnected()); };
  auto safeParent = [&](QString path) {
    if (!path.startsWith('/') || !connected()) return false;
    while (path != "/") {
      const auto m = inspectPath(path, remote, error);
      if (!error.empty() || !m.folder || m.link) return false;
      path = QFileInfo(path).path();
    }
    return true;
  };
  source = QDir::cleanPath(source);
  directory = QDir::cleanPath(directory);
  if (!remote) {
    if (QFileInfo(source).isSymLink()) return unsafe;
    source = QFileInfo(source).canonicalFilePath();
    directory = QFileInfo(directory).canonicalFilePath();
  }
  auto overlaps = [&](QString dest) {
    auto key = [](QString path) { return path.normalized(QString::NormalizationForm_C).toCaseFolded() + "/"; };
    return key(dest).startsWith(key(source)) || key(source).startsWith(key(dest));
  };
  if (!validTargetName(name) || source.isEmpty() || source == "/" || overlaps(QDir(directory).filePath(name)) ||
      !safeParent(singleFtp?QFileInfo(source).path():source) || !safeParent(directory)) return unsafe;
  const bool direct = remote && engine::remoteCapable(engine::Capability::RemoteCopy);
  if (singleFtp && (direct || !remote)) return unsafe;
  if (!singleFtp && remote && !direct && QMessageBox::question(parent, FscText::tr("Duplicate"),
      FscText::tr("Copy via a private temporary folder on this computer? Files will be downloaded and uploaded individually."),
      QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return cancelled;
  QProgressDialog progress(source, FscText::tr("Stop"), 0, 0, parent);
  progress.setWindowModality(Qt::WindowModal);
  progress.setMinimumDuration(0);
  progress.show();
  auto stopped = [&] {
    QApplication::processEvents();
    return progress.wasCanceled() || !connected();
  };
  struct Item { QString from, to; bool directory; };
  QList<Item> pending{{source, QDir(directory).filePath(name), !singleFtp}};
  QStringList skipped;
  auto failed = [&](QString path) {
    return FscText::tr("Incomplete copy at %1.").arg(path) + "\n" + QString::fromStdString(error);
  };
  while (!pending.isEmpty()) {
    auto item = pending.takeLast();
    const auto &from = item.from;
    auto &to = item.to;
    if (!writeGuard::allow(remote,to.toStdString())) return writeGuard::denied;
    progress.setLabelText(from);
    if (stopped()) return cancelled;
    if (!safeParent(QFileInfo(from).path()) || !safeParent(QFileInfo(to).path())) return unsafe;
    const auto src = inspectPath(from, remote, error);
    if (!error.empty() || !src.exists || src.folder != item.directory) return failed(from);
    if (src.link || (!remote && !src.folder && !QFileInfo(from).isFile())) {
      skipped << from;
      continue;
    }
    auto dst = inspectPath(to, remote, error);
    if (!error.empty()) return failed(to);
    if (dst.exists) {
      bool apply = false;
      const auto choice = compareFiles(parent, src, dst, from, to, FscText::tr("Server"), remote, remote,
                                       1, 1, false, false, false, apply);
      if (choice == Decision::Cancel) return cancelled;
      if (choice == Decision::Skip || (choice == Decision::Newer && src.wall <= dst.wall)) {
        skipped << from;
        continue;
      }
      if (choice == Decision::Rename) {
        bool ok = false;
        auto leaf = QInputDialog::getText(parent, FscText::tr("Rename destination"),
            FscText::tr("New name in the same directory"), QLineEdit::Normal, QFileInfo(to).fileName(), &ok);
        if (!ok) return cancelled;
        if (!validTargetName(leaf)) return unsafe;
        to = QFileInfo(to).dir().filePath(leaf);
        if (overlaps(to)) return unsafe;
        dst = inspectPath(to, remote, error);
        if (dst.exists || !error.empty()) return failed(to);
      }
    }
    auto unchanged = [&] {
      return connected() && safeParent(QFileInfo(from).path()) && safeParent(QFileInfo(to).path()) &&
        src.sameAs(inspectPath(from, remote, error)) && error.empty() &&
        dst.sameAs(inspectPath(to, remote, error)) && error.empty();
    };
    if (stopped()) return cancelled;
    if (!writeGuard::allow(remote,to.toStdString()) || !unchanged()) return failed(to);
    const auto dir = QFileInfo(to).path().toStdString();
    const auto leaf = QFileInfo(to).fileName().toStdString();
    if (singleFtp) {
      const QStorageInfo storage(QDir::tempPath());
      const auto free=available>=0?available:storage.bytesAvailable();
      if (src.size<0 || free<0 || src.size>free) return FscText::tr("Not enough verified temporary space.");
      QMessageBox box(QMessageBox::Question,FscText::tr("Duplicate"),
          FscText::tr("Download %1 to a private temporary folder, upload to %2 and verify the copy?\nTemporary space required: %3 bytes.")
            .arg(from,to).arg(src.size),QMessageBox::Yes|QMessageBox::Cancel,parent);
      box.setTextFormat(Qt::PlainText);
      box.setObjectName("ftpDuplicate");
      box.setDefaultButton(QMessageBox::Cancel);
      if (box.exec()!=QMessageBox::Yes || stopped()) return cancelled;
      if (!writeGuard::allow(remote,to.toStdString()) || !unchanged()) return failed(to);
    }
    versions::Backup backup(remote);
    if (!src.folder && !backup.take(to)) return failed(to);
    if (src.folder) {
      if (!dst.exists) {
        if (remote) {
          const auto prior = engine::remoteCurrentDir();
          const auto restore = qScopeGuard([&] { engine::listRemoteDir(prior); });
          engine::listRemoteDir(dir, &error);
          if (!error.empty() || !engine::remoteMakeDir(leaf, &error)) return failed(to);
        } else if (!QDir().mkdir(to)) return failed(to);
      }
      auto add = [&](QString child, bool folder, bool link) {
        const auto path = QDir(from).filePath(child);
        if (link || !validTargetName(child)) skipped << path;
        else pending.append(Item{path, QDir(to).filePath(child), folder});
      };
      if (remote) {
        const auto entries = engine::listRemoteDir(from.toStdString(), &error, true);
        if (!error.empty()) return failed(from);
        for (const auto &e : entries)
          if (!e.isParent) add(QString::fromStdString(e.name), e.isDir, e.isLink);
      } else {
        if (!QFileInfo(from).isReadable()) return failed(from);
        const auto entries = QDir(from).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const auto &e : entries) add(e.fileName(), e.isDir(), e.isSymLink());
      }
    } else if (!remote) {
      QFile in(from);
      QSaveFile out(to);
      if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return failed(to);
      while (!in.atEnd()) {
        const auto block = in.read(1024*1024);
        if (block.isEmpty() || out.write(block) != block.size()) return failed(to);
        if (stopped()) return cancelled;
      }
      if (out.pos() != src.size || !unchanged() || !out.commit()) return failed(to);
    } else if (direct) {
      const auto prior = engine::remoteCurrentDir();
      const auto restore = qScopeGuard([&] { engine::listRemoteDir(prior); });
      engine::listRemoteDir(QFileInfo(from).path().toStdString(), &error);
      if (!error.empty() || !engine::remoteDuplicate(QFileInfo(from).fileName().toStdString(), dir, leaf, &error))
        return failed(to);
    } else {
      QTemporaryDir temp(QDir::tempPath() + "/freescp-duplicate-XXXXXX");
      engine::TransferSettings binary;
      binary.mode = 0;
      binary.resume = 2;
      if (singleFtp) engine::setProgressSink([&](const auto &){return stopped();});
      const auto clear=qScopeGuard([&]{if (singleFtp) engine::setProgressSink(nullptr);});
      if (!temp.isValid() || !engine::downloadFromRemote(from.toStdString(), temp.path().toStdString(),
                                                         &error, false, &binary)) return failed(from);
      const QFileInfo file(temp.filePath(QFileInfo(from).fileName()));
      if (stopped()) return cancelled;
      auto digest=[](const QString &path) {
        QFile input(path);
        QCryptographicHash hash(QCryptographicHash::Sha256);
        if (!input.open(QIODevice::ReadOnly) || !hash.addData(&input) || input.error()!=QFileDevice::NoError)
          return QByteArray();
        return hash.result();
      };
      const auto expected=singleFtp?digest(file.filePath()):QByteArray();
      if (singleFtp && (expected.isEmpty() || stopped())) return failed(from);
      binary.targetName = leaf;
      if (!file.isFile() || file.isSymLink() || file.size() != src.size || !unchanged() ||
          !engine::uploadToRemote(file.filePath().toStdString(), dir, &error, false, &binary)) return failed(to);
      if (singleFtp) {
        binary.targetName.clear();
        if (stopped() || !QFile::remove(file.filePath()) ||
            !engine::downloadFromRemote(to.toStdString(),temp.path().toStdString(),&error,false,&binary) ||
            stopped() || digest(temp.filePath(QFileInfo(to).fileName()))!=expected ||
            !src.sameAs(inspectPath(from,true,error)) || !error.empty()) return failed(to);
      }
    }
    backup.finish();
  }
  return skipped.empty() ? QString() : FscText::tr("Skipped entries or symbolic links") + "\n" + skipped.join("\n");
}
