#pragma once
#include "filepanel.h"
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QMessageBox>
#include <QSettings>

#include "directorypairsettings.h"

namespace directoryPairs {
inline void edit(QWidget * parent, QString scope, Pair initial) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Directory pair"));
  auto * form = new QFormLayout(&dialog);
  auto field = [&](const QString & title, const QString & value, const QString & id) {
    auto * edit = new QLineEdit(value);
    edit->setObjectName(id);
    edit->setMinimumWidth(340);
    form->addRow(title,edit);
    return edit;
  };
  auto * name = field(FscText::tr("Name"),initial.name,"pairName");
  auto * local = field(FscText::tr("Local"),initial.local,"pairLocal");
  auto * remote = field(FscText::tr("Remote"),initial.remote,"pairRemote");
  auto * error = new QLabel;
  form->addRow(error);
  auto * buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
  form->addRow(buttons);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&] {
    Pair p{name->text().trimmed(),local->text(),remote->text()};
    if (p.name.isEmpty() || !p.local.startsWith('/') || !p.remote.startsWith('/') ||
        p.remote.contains('\n') || p.remote.contains('\r')) {
      error->setText(FscText::tr("Enter a name and two absolute paths."));
      return;
    }
    if (!store(scope,initial.name,p)) {
      error->setText(FscText::tr("Cannot save. Check the name for duplicates."));
      return;
    }
    dialog.accept();
  });
  dialog.exec();
}

// Preflight both directories without entering them. Navigation never fires the
// relative enter/leave callbacks used by synchronized browsing.
inline QString open(FilePanel * left, FilePanel * right, const Pair & p) {
  auto localError = FscText::tr("Cannot open local directory %1").arg(p.local);
  auto remoteError = FscText::tr("Cannot open remote directory %1").arg(p.remote);
  const QFileInfo folder(p.local);
  if (!folder.isAbsolute() || !folder.isDir() || !folder.isReadable() || !folder.isExecutable()) return localError;
  if (!p.remote.startsWith('/') || p.remote.contains('\r') || p.remote.contains('\n')) return remoteError;
  std::string error;
  engine::listRemoteDir(s8(p.remote),&error,true);
  if (!error.empty()) return remoteError;
  const auto old=left->path();
  const auto history=*left->history;
  if (!left->navigate(p.local)) return localError;
  if (!right->navigate(p.remote)) {
    *left->history=history;
    left->navigate(old);
    return remoteError;
  }
  return {};
}
}
