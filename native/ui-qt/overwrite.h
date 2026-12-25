#pragma once
#include "transfermetadata.h"
#include "translations.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QVBoxLayout>

namespace transfer {
enum class Decision { Overwrite, Skip, Cancel };
inline Decision compareFiles(QWidget * parent, const Metadata & source, const Metadata & target,
                             const QString & from, const QString & to, const QString & connection,
                             bool upload, bool download, int index, int count, bool changed) {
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
  auto * actions = new QDialogButtonBox(QDialogButtonBox::Cancel);
  auto * overwrite = actions->addButton(FscText::tr("Overwrite"), QDialogButtonBox::DestructiveRole);
  overwrite->setObjectName("overwriteButton");
  overwrite->setEnabled(!blocked);
  overwrite->setAutoDefault(false);
  auto * skip = actions->addButton(FscText::tr("Skip existing"), QDialogButtonBox::ActionRole);
  skip->setObjectName("skipButton");
  auto * cancel = actions->button(QDialogButtonBox::Cancel);
  cancel->setDefault(true);
  cancel->setFocus();
  layout->addWidget(actions);
  QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
  QObject::connect(overwrite, &QPushButton::clicked, &dialog, &QDialog::accept);
  QObject::connect(skip, &QPushButton::clicked, &dialog, [&] { dialog.done(2); });
  dialog.resize(720, 370);
  const auto result = dialog.exec();
  if (result == 2) return Decision::Skip;
  return result == QDialog::Accepted && !blocked ? Decision::Overwrite : Decision::Cancel;
}
}
