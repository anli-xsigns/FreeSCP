#pragma once
#include "translations.h"
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <filesystem>
#include <unistd.h>
#include <QTemporaryDir>
#include <QUuid>
#include <sys/stat.h>
#include <pwd.h>

namespace finderUpload {
inline QString uploadTitle() {
#ifdef Q_OS_MACOS
  return FscText::tr("Upload from Finder");
#else
  return FscText::tr("Upload preview");
#endif
}
inline bool readable(const QString &path) {
  namespace fs=std::filesystem;
  const auto check=[](const fs::path &p) {
    std::error_code ec;
    const auto st=fs::symlink_status(p,ec);
    return !ec && ((fs::is_regular_file(st) && !access(p.c_str(),R_OK)) ||
                   (fs::is_directory(st) && !access(p.c_str(),R_OK|X_OK)));
  };
  std::error_code ec;
  const fs::path source(path.toStdString());
  if (!check(source)) return false;
  if (fs::is_regular_file(source,ec)) return true;
  fs::recursive_directory_iterator it(source,ec);
  for (;!ec && it!=fs::recursive_directory_iterator();it.increment(ec))
    if (!check(it->path())) return false;
  return !ec;
}

inline QStringList importShare(const QString &path,QTemporaryDir &stage) {
  const auto *user=getpwuid(getuid());
  if (!user) return {};
  const auto base=QString::fromUtf8(user->pw_dir)+"/Library/Containers/org.freescp.app.share/Data/tmp";
  const QFileInfo source(path);
  const auto ticket=source.completeBaseName();
  if (!stage.isValid() || QUuid(ticket).isNull() || !source.isAbsolute() ||
      source.isSymLink() || !source.isDir() || source.ownerId()!=getuid() ||
      source.canonicalPath()!=base || source.absolutePath()!=base || source.suffix()!="freescpshare") return {};
  QDir directory(path);
  const auto entries=directory.entryInfoList(QDir::AllEntries|QDir::Hidden|QDir::System|QDir::NoDotAndDotDot);
  if (entries.isEmpty() || entries.size()>32) return {};
  QStringList files;
  for (const auto &entry:entries) {
    const auto target=stage.filePath(entry.fileName());
    if (!entry.isFile() || entry.isSymLink() || entry.ownerId()!=getuid() ||
        !QFile::copy(entry.absoluteFilePath(),target)) return {};
    files.append(target);
  }
  // Only consume regular files from the authenticated extension container.
  for (const auto &entry:entries) QFile::remove(entry.absoluteFilePath());
  QDir().rmdir(path);
  return files;
}

inline QStringList confirm(QWidget *parent,const QStringList &paths,const QString &connection,
                           QString &directory) {
  QDialog d(parent);
  d.setObjectName("finderUpload");
  d.setWindowTitle(uploadTitle());
  QFormLayout form(&d);
  QLabel name(connection);
  name.setTextFormat(Qt::PlainText);
  form.addRow(FscText::tr("Connection"),&name);
  QLineEdit target(directory);
  form.addRow(FscText::tr("Remote directory"),&target);
  QListWidget list;
  list.setSelectionMode(QAbstractItemView::NoSelection);
  form.addRow(&list);
  QSet<QString> selected;
  for (const auto &path:paths) {
    auto *item=new QListWidgetItem(path,&list);
    QFileInfo f(path);
    if (!f.isAbsolute() || f.fileName().isEmpty() || path!=QDir::cleanPath(path) || !readable(path)) {
      item->setText(FscText::tr("Skipped (unreadable or unsafe): %1").arg(path));
      item->setFlags(Qt::NoItemFlags);
      continue;
    }
    const auto key=f.fileName().normalized(QString::NormalizationForm_C).toCaseFolded();
    item->setCheckState(selected.contains(key)?Qt::Unchecked:Qt::Checked);
    selected.insert(key);
  }
  QLabel hint(FscText::tr("Choose one source per name. Existing files and folders are skipped."));
  hint.setWordWrap(true);
  form.addRow(&hint);
  QDialogButtonBox buttons(QDialogButtonBox::Cancel);
  auto *upload=buttons.addButton(FscText::tr("Upload"),QDialogButtonBox::AcceptRole);
  upload->setEnabled(!selected.isEmpty());
  buttons.button(QDialogButtonBox::Cancel)->setDefault(true);
  form.addRow(&buttons);
  QStringList chosen;
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&d,[&] {
    QSet<QString> names;
    chosen.clear();
    if (!target.text().startsWith('/') || QDir::cleanPath(target.text())!=target.text()) {
      hint.setText(FscText::tr("Enter an absolute remote directory."));
      return;
    }
    for (int i=0;i<paths.size();++i) if (list.item(i)->checkState()==Qt::Checked) {
      const auto key=QFileInfo(paths[i]).fileName().normalized(QString::NormalizationForm_C).toCaseFolded();
      if (names.contains(key)) {
        hint.setText(FscText::tr("Select only one file or folder with each name."));
        return;
      }
      names.insert(key);
      chosen.append(paths[i]);
    }
    if (chosen.isEmpty()) return;
    directory=target.text();
    d.accept();
  });
  d.resize(580,360);
  return d.exec()==QDialog::Accepted?chosen:QStringList{};
}
}
