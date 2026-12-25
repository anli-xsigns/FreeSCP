#pragma once
#include "translations.h"
#include <QFontComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>

namespace editorfont {
inline QFont system() {
  auto f=QFontDatabase::systemFont(QFontDatabase::FixedFont);
  if (f.pointSizeF()<11) f.setPointSize(11);
  return f;
}
inline QFont standard() {
  auto f=system();
  QSettings settings;
  const auto family=settings.value("editor/family").toString();
  if (QFontDatabase::families().contains(family)) f.setFamily(family);
  f.setPointSize(qBound(6,settings.value("editor/size",f.pointSize()).toInt(),72));
  return f;
}
class Settings : public QWidget {
  QFontComboBox *family=new QFontComboBox;
  QSpinBox *size=new QSpinBox;
  QLabel *sample=new QLabel("Aa 0O 1Il {}");
  bool reset=false;
public:
  Settings() {
    auto row=new QHBoxLayout(this);
    auto button=new QPushButton(FscText::tr("System default"));
    button->setObjectName("systemFont");
    family->setObjectName("editorFont");
    size->setObjectName("editorSize");
    size->setRange(6,72);
    size->setSuffix(" pt");
    sample->setObjectName("editorSample");
    sample->setMaximumSize(170,85);
    row->addWidget(family);
    row->addWidget(size);
    row->addWidget(sample);
    row->addWidget(button);
    auto apply=[this] {
      reset=false;
      auto f=family->currentFont();
      f.setPointSize(size->value());
      sample->setFont(f);
    };
    family->setCurrentFont(standard());
    size->setValue(standard().pointSize());
    sample->setFont(standard());
    reset=!QSettings().contains("editor/family") && !QSettings().contains("editor/size");
    connect(family,&QFontComboBox::currentFontChanged,this,apply);
    connect(size,&QSpinBox::valueChanged,this,apply);
    connect(button,&QPushButton::clicked,this,[this] {
      family->setCurrentFont(system());
      size->setValue(system().pointSize());
      sample->setFont(system());
      reset=true;
    });
  }
  void save() const {
    QSettings s;
    if (reset) { s.remove("editor/family"); s.remove("editor/size"); }
    else { s.setValue("editor/family",family->currentFont().family()); s.setValue("editor/size",size->value()); }
  }
};
}
