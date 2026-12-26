#pragma once
#include "translations.h"
#include "logindialog.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace siteTags {
inline QString key(const QString &name) { return "sites/"+name+"/tags"; }
inline QStringList read(const QString &name) { return QSettings().value(key(name)).toStringList(); }
inline QString normalized(QString tag) { return tag.simplified().normalized(QString::NormalizationForm_C).toCaseFolded(); }

// Stage every operation in the dialog, including changes affecting other profiles.
inline bool edit(QWidget *parent,const QStringList &selection) {
  if (selection.isEmpty()) return false;
  QMap<QString,QStringList> original;
  QStringList tags;
  for (const auto &name:savedSiteNames()) {
    const auto assigned=read(name);
    original.insert(name,assigned);
    for (const auto &tag:assigned) if (!tags.contains(tag)) tags.append(tag);
  }
  tags.sort(Qt::CaseInsensitive);
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Connection tags"));
  dlg.resize(420,350);
  auto *layout=new QVBoxLayout(&dlg);
  auto *hint=new QLabel(FscText::tr("Checked tags apply to the selection. A dash keeps mixed assignments. Renaming and deleting affect all connections."));
  hint->setWordWrap(true);
  layout->addWidget(hint);
  auto *list=new QListWidget;
  layout->addWidget(list);
  auto addRow=[&](QString label,QString previous,Qt::CheckState state) {
    auto *item=new QListWidgetItem(label,list);
    item->setData(Qt::UserRole,previous);
    item->setCheckState(state);
    list->setCurrentItem(item);
  };
  for (const auto &tag:tags) {
    int count=0;
    for (const auto &name:selection) if (original.value(name).contains(tag)) ++count;
    addRow(tag,tag,!count?Qt::Unchecked:count==selection.size()?Qt::Checked:Qt::PartiallyChecked);
  }
  auto *input=new QLineEdit;
  input->setPlaceholderText(FscText::tr("Tag name"));
  input->setMaxLength(80);
  layout->addWidget(input);
  auto *row=new QHBoxLayout;
  layout->addLayout(row);
  auto button=[&](QString name,QString label) {
    auto *b=new QPushButton(label);
    b->setObjectName(name);
    row->addWidget(b);
    return b;
  };
  auto *add=button("addTag",FscText::tr("Add"));
  auto *rename=button("renameTag",FscText::tr("Rename"));
  auto *remove=button("deleteTag",FscText::tr("Delete"));
  auto update=[&] {
    bool valid=!normalized(input->text()).isEmpty();
    for (int i=0;i<list->count();++i)
      if (normalized(list->item(i)->text())==normalized(input->text())) valid=false;
    add->setEnabled(valid);
    rename->setEnabled(valid && list->currentItem());
    remove->setEnabled(list->currentItem());
  };
  QObject::connect(input,&QLineEdit::textChanged,&dlg,update);
  QObject::connect(list,&QListWidget::currentItemChanged,&dlg,update);
  QObject::connect(add,&QPushButton::clicked,&dlg,[&] {
    addRow(input->text().simplified(),{},Qt::Checked);
    input->clear();
  });
  QObject::connect(rename,&QPushButton::clicked,&dlg,[&] {
    list->currentItem()->setText(input->text().simplified());
    input->clear();
  });
  QObject::connect(remove,&QPushButton::clicked,&dlg,[&] {
    if (QMessageBox::question(&dlg,dlg.windowTitle(),FscText::tr("Remove this tag from all connections?"),
                              QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    delete list->takeItem(list->currentRow());
    update();
  });
  update();
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  if (dlg.exec()!=QDialog::Accepted) return false;
  QSettings s;
  for (auto it=original.cbegin();it!=original.cend();++it) {
    QStringList assigned;
    for (int i=0;i<list->count();++i) {
      const auto *item=list->item(i);
      const bool retain=!selection.contains(it.key()) || item->checkState()==Qt::PartiallyChecked;
      if (retain?it.value().contains(item->data(Qt::UserRole).toString()):item->checkState()==Qt::Checked)
        assigned.append(item->text());
    }
    if (assigned==it.value()) continue;
    if (assigned.isEmpty()) s.remove(key(it.key())); else s.setValue(key(it.key()),assigned);
  }
  return true;
}
}
