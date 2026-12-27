#pragma once
#include "protectedpaths.h"
#include "translations.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace protectedPaths {
inline void manage(QWidget *parent,bool remote,QString initial) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Protected directories"));
  dialog.resize(580,400);
  auto *layout=new QVBoxLayout(&dialog);
  auto *notice=new QLabel(FscText::tr("Blocks writes by FreeSCP. Shell commands and external programs are outside this protection. Server paths apply to all connections."));
  notice->setWordWrap(true);
  auto *side=new QComboBox;
  side->addItems({FscText::tr("Local"),FscText::tr("All servers")});
  side->setCurrentIndex(remote?1:0);
  auto *list=new QListWidget;
  auto *path=new QLineEdit(initial);
  path->setPlaceholderText(FscText::tr("Absolute directory path"));
  auto *recursive=new QCheckBox(FscText::tr("Include subdirectories"));
  recursive->setChecked(true);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
  auto *add=buttons->addButton(FscText::tr("Protect directory"),QDialogButtonBox::ActionRole);
  auto *remove=buttons->addButton(FscText::tr("Remove protection…"),QDialogButtonBox::ActionRole);
  remove->setAutoDefault(false);
  layout->addWidget(notice);
  layout->addWidget(side);
  layout->addWidget(list);
  layout->addWidget(path);
  layout->addWidget(recursive);
  layout->addWidget(buttons);
  auto load=[&]{
    list->clear();
    const auto rules=QSettings().value(key(side->currentIndex()==1)).toMap();
    for (auto it=rules.cbegin();it!=rules.cend();++it) {
      auto *item=new QListWidgetItem(it.key()+(it.value().toBool()?" · "+recursive->text():QString()),list);
      item->setData(Qt::UserRole,it.key());
    }
    remove->setEnabled(false);
  };
  QObject::connect(side,&QComboBox::currentIndexChanged,&dialog,[&]{ path->clear();load(); });
  QObject::connect(list,&QListWidget::currentRowChanged,&dialog,[&](int row){ remove->setEnabled(row>=0); });
  QObject::connect(add,&QPushButton::clicked,&dialog,[&]{
    const bool server=side->currentIndex()==1;
    const auto value=path->text();
    if (QSettings().value(key(server)).toMap().contains(value) || !save(server,value,recursive->isChecked(),false))
      QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Check the path, existing rules and permissions. Links are not allowed."));
    load();
  });
  QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{
    if (!list->currentItem()) return;
    const auto value=list->currentItem()->data(Qt::UserRole).toString();
    if (QMessageBox::question(&dialog,dialog.windowTitle(),FscText::tr("Allow changes again in %1?").arg(value),
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes) {
      save(side->currentIndex()==1,value,false,true);
      load();
    }
  });
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  load();
  dialog.exec();
}
}
