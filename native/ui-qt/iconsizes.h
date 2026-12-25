#pragma once
#include "icons.h"
#include "translations.h"
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QToolButton>

namespace iconsizes {
inline QSize size(int index) {
  int n=16+8*qBound(0,index,2);
  return {n,n};
}
inline int index(QString key) {
  return qBound(0,QSettings().value("icons/"+key,0).toInt(),2);
}
inline QSize lists() { return size(index("lists")); }
inline QSize tools() { return size(index("tools")); }

class Settings : public QWidget {
  QComboBox *toolbar=new QComboBox, *list=new QComboBox;
public:
  Settings() {
    auto *form=new QFormLayout(this);
    auto add=[&](QComboBox *box,QString name,QString label,QIcon icon) {
      auto *row=new QHBoxLayout;
      box->setObjectName(name+"Icons");
      box->addItems({FscText::tr("Small"),FscText::tr("Medium"),FscText::tr("Large")});
      box->setCurrentIndex(index(name));
      row->addWidget(box);
      auto *preview=new QLabel;
      preview->setFixedSize(36,36);
      preview->setAlignment(Qt::AlignCenter);
      row->addWidget(preview);
      auto update=[icon,preview](int i) { preview->setPixmap(icon.pixmap(iconsizes::size(i),preview->devicePixelRatioF())); };
      connect(box,&QComboBox::currentIndexChanged,this,update);
      update(box->currentIndex());
      auto *reset=new QPushButton(FscText::tr("Reset"));
      reset->setObjectName(name+"IconReset");
      connect(reset,&QPushButton::clicked,box,[box]{ box->setCurrentIndex(0); });
      row->addWidget(reset);
      form->addRow(label,row);
    };
    add(toolbar,"tools",FscText::tr("Toolbar icons"),appIcon("settings"));
    add(list,"lists",FscText::tr("List icons"),appIcon("folder"));
  }
  void save() const {
    QSettings s;
    s.setValue("icons/lists",list->currentIndex());
    s.setValue("icons/tools",toolbar->currentIndex());
  }
};
}
