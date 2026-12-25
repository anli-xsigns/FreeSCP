#pragma once
#include "filepanel.h"
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QMessageBox>
#include <QSettings>

namespace directoryPairs {
struct Pair { QString name, local, remote; };
inline QString key(const QString & scope) { return "directoryPairs/"+scope; }
inline QList<Pair> read(const QString & scope) {
  QList<Pair> result;
  if (scope.isEmpty()) return result;
  const auto rows = QSettings().value(key(scope)).toStringList();
  for (int i=0; i+2<rows.size(); i+=3) result.append(Pair{rows[i],rows[i+1],rows[i+2]});
  return result;
}
inline bool store(const QString & scope, QString old, const Pair & item) {
  if (scope.isEmpty()) return false;
  QStringList rows;
  bool found = old.isEmpty();
  for (const auto & p : read(scope)) {
    if (p.name==old) { found=true; continue; }
    if (p.name.compare(item.name,Qt::CaseInsensitive)==0) return false;
    rows << p.name << p.local << p.remote;
  }
  if (!found) return false;
  if (!item.name.isEmpty()) rows << item.name << item.local << item.remote;
  QSettings settings;
  settings.setValue(key(scope),rows);
  settings.sync();
  return settings.status()==QSettings::NoError;
}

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
