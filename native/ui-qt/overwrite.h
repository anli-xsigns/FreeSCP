#pragma once
#include <QPointer>
#include <QApplication>
#include "transfermetadata.h"
#include "transferjob.h"
#include <QCheckBox>
#include <QFile>
#include "translations.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace transfer {
inline bool verifiedPrefix(const Job & job, const Metadata & source, const Metadata & part) {
  if (!job.sftp || job.settings.mode != 0 || job.folder || source.folder || source.link ||
      !part.exists || part.folder || part.link || part.size <= 0 || part.size >= source.size) return false;
  const auto path = job.destination + ".filepart";
  QFile local(job.upload ? job.source : path);
  if (!local.open(QIODevice::ReadOnly)) return false;
  bool equal = true;
  const bool read = engine::readSftpPrefix((job.upload ? path : job.source).toStdString(), part.size,
      [&](const char * bytes, size_t n) {
        if (equal && local.read(qint64(n)) != QByteArray::fromRawData(bytes, qsizetype(n))) equal = false;
      });
  return read && equal && local.pos() == part.size;
}

inline Decision compareFiles(QWidget * parent, const Metadata & source, const Metadata & target,
                             const QString & from, const QString & to, const QString & connection,
                             bool upload, bool download, int index, int count, bool changed, bool partial, bool canResume, bool & apply, bool canAppend=false) {
  QDialog dialog(parent);
  dialog.setObjectName("overwrite");
  dialog.setWindowTitle(FscText::tr("Confirm overwrite"));
  auto * layout = new QVBoxLayout(&dialog);
  auto label = [](const QString & text) {
    auto * l = new QLabel(text);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    l->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    return l;
  };
  auto * title = label(FscText::tr("Conflict %1 of %2").arg(index).arg(count));
  title->setObjectName("position");
  layout->addWidget(title);
  const bool blocked = source.folder != target.folder || source.link || target.link;
  if (changed) layout->addWidget(label(FscText::tr("The source or destination changed. Review the updated information.")));
  if (blocked) layout->addWidget(label(FscText::tr("Different file types or symbolic links. Overwriting is disabled.")));
  else if (source.folder) layout->addWidget(label(FscText::tr("Merging folders may replace files inside them.")));
  if (partial) layout->addWidget(label(canResume
      ? FscText::tr("The partial file matches the beginning of the source.")
      : FscText::tr("Cannot verify this partial file. Choose a different name or skip it.")));
  if (canResume && !partial) layout->addWidget(label(FscText::tr("Resume from byte %1 only after comparing the prefix. Verification reads the remote file.").arg(target.size)));
  auto * body = new QWidget;
  auto * grid = new QGridLayout(body);
  grid->setColumnStretch(1, 1);
  grid->setColumnStretch(2, 1);
  const bool times = source.comparable() && target.comparable();
  auto side = [&](int col, bool remote, const QString & path, const Metadata & item, const Metadata & other) {
    auto * head = label(col == 1 ? FscText::tr("Source") : FscText::tr("Destination"));
    auto font = head->font();
    font.setBold(true);
    head->setFont(font);
    grid->addWidget(head, 0, col);
    grid->addWidget(label(remote ? connection : FscText::tr("Local")), 1, col);
    grid->addWidget(label(path), 2, col);
    grid->addWidget(label(item.link ? FscText::tr("Symbolic link") :
                         item.folder ? FscText::tr("Folder") : FscText::tr("File")), 3, col);
    QString size = item.folder || item.size < 0 ? FscText::tr("Unknown") : FscText::tr("%1 bytes").arg(item.size);
    if (!item.folder && !other.folder && other.size >= 0 && item.size > other.size) size += FscText::tr(" (larger)");
    grid->addWidget(label(size), 4, col);
    QString time = item.wall ? QDateTime::fromSecsSinceEpoch(item.wall, QTimeZone::utc())
                                  .toString(item.precise ? "yyyy-MM-dd HH:mm:ss" : "yyyy-MM-dd HH:mm")
                             : FscText::tr("Unknown");
    if (item.wall && !item.comparable()) time += FscText::tr(" (approximate or ambiguous)");
    if (times && item.wall > other.wall) time += FscText::tr(" (newer)");
    grid->addWidget(label(time), 5, col);
  };
  side(1, download, from, source, target);
  side(2, upload, to, target, source);
  int row = 1;
  for (const auto & name : {FscText::tr("Connection"), FscText::tr("Path"), FscText::tr("Type"),
                            FscText::tr("Size"), FscText::tr("Modified (local)")})
    grid->addWidget(label(name), row++, 0);
  auto * scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setWidget(body);
  layout->addWidget(scroll);
  layout->addWidget(label(FscText::tr("Matching sizes and times do not prove that file contents are identical.")));
  auto * rest = new QCheckBox(FscText::tr("Apply to remaining matching conflicts in this transfer"));
  rest->setObjectName("applyConflicts");
  rest->setVisible(count > index && !blocked);
  layout->addWidget(rest);
  auto * actions = new QDialogButtonBox(QDialogButtonBox::Cancel);
  auto * overwrite = actions->addButton(FscText::tr("Overwrite"), QDialogButtonBox::DestructiveRole);
  overwrite->setObjectName("overwriteButton");
  overwrite->setEnabled(!blocked && !partial);
  overwrite->setAutoDefault(false);
  auto * skip = actions->addButton(FscText::tr("Skip existing"), QDialogButtonBox::ActionRole);
  skip->setObjectName("skipButton");
  auto add = [&](const QString & text, const QString & key, Decision decision) {
    auto * button = actions->addButton(text, QDialogButtonBox::ActionRole);
    button->setObjectName(key);
    button->setAutoDefault(false);
    QObject::connect(button, &QPushButton::clicked, &dialog, [&, decision] { dialog.done(int(decision) + 10); });
    return button;
  };
  add(FscText::tr("Rename…"), "renameButton", Decision::Rename);
  add(FscText::tr("Newer only"), "newerButton", Decision::Newer)->setEnabled(times && !blocked && !partial);
  if (canAppend) add(FscText::tr("Append"), "appendButton", Decision::Append);
  if (canResume) add(FscText::tr("Resume"), "resumeButton", Decision::Resume);
  auto * cancel = actions->button(QDialogButtonBox::Cancel);
  cancel->setDefault(true);
  cancel->setFocus();
  layout->addWidget(actions);
  QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
  QObject::connect(overwrite, &QPushButton::clicked, &dialog, &QDialog::accept);
  QObject::connect(skip, &QPushButton::clicked, &dialog, [&] { dialog.done(2); });
  dialog.resize(720, 370);
  const QPointer<QWidget> trigger=QApplication::focusWidget();
  const auto result = dialog.exec();
  if (trigger && trigger->isVisible() && trigger->isEnabled() &&
      dialog.parentWidget() && trigger->window()==dialog.parentWidget()->window())
    trigger->setFocus(Qt::OtherFocusReason);
  apply = rest->isChecked();
  if (result >= 10) return Decision(result - 10);
  if (result == 2) return Decision::Skip;
  return result == QDialog::Accepted && !blocked && !partial ? Decision::Overwrite : Decision::Cancel;
}
}
