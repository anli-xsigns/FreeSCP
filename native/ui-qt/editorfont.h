#pragma once
#include "translations.h"
#include <QFontComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>

#include <QColorDialog>
#include <QApplication>
#include <QVBoxLayout>
#include <QTabWidget>
#include <QMessageBox>
#include <cmath>

namespace editorfont {
inline QFont system() {
  auto f=QFontDatabase::systemFont(QFontDatabase::FixedFont);
  if (f.pointSizeF()<11) f.setPointSize(11);
  return f;
}
struct Style {
  QString key;
  QFont base;
  QFont font;
  QColor text, background;
  bool custom = false;

  Style(QString area, QFont fallback) : key(area + "/"), base(fallback), font(base) {
    QSettings settings;
    const auto family = settings.value(key+"family").toString();
    custom = !family.isEmpty() || settings.contains(key+"size");
    if (QFontDatabase::families().contains(family)) font.setFamily(family);
    if (custom) font.setPointSize(qBound(6, settings.value(key+"size",base.pointSize()).toInt(),72));
    text = settings.value(key+"text").value<QColor>();
    background = settings.value(key+"background").value<QColor>();
    if (!valid()) text = background = QColor();
  }

  static double luminance(QColor c) {
    auto linear = [](double x) { return x<=0.04045 ? x/12.92 : std::pow((x+0.055)/1.055,2.4); };
    return .2126*linear(c.redF())+.7152*linear(c.greenF())+.0722*linear(c.blueF());
  }
  bool valid() const {
    if (!text.isValid() || !background.isValid()) return !text.isValid() && !background.isValid();
    double a=luminance(text), b=luminance(background);
    return (qMax(a,b)+.05)/(qMin(a,b)+.05)>=4.5;
  }
  void apply(QWidget *widget) const {
    widget->setFont(font);
    QPalette palette=QApplication::palette();
    if (text.isValid()) {
      palette.setColor(QPalette::Text,text);
      palette.setColor(QPalette::WindowText,text);
      palette.setColor(QPalette::Base,background);
      palette.setColor(QPalette::Window,background);
      palette.setColor(QPalette::AlternateBase,background);
      const bool dark=luminance(background)<.18;
      palette.setColor(QPalette::Highlight,QColor(dark ? "#91caff" : "#003a78"));
      palette.setColor(QPalette::HighlightedText,dark ? Qt::black : Qt::white);
    } else palette.setResolveMask(0);
    widget->setPalette(palette);
  }
  void save() const {
    QSettings s;
    if (custom) {
      s.setValue(key+"family",font.family());
      s.setValue(key+"size",font.pointSize());
    } else { s.remove(key+"family"); s.remove(key+"size"); }
    if (text.isValid()) {
      s.setValue(key+"text",text);
      s.setValue(key+"background",background);
    } else { s.remove(key+"text"); s.remove(key+"background"); }
  }
};
inline QFont standard() { return Style("editor",system()).font; }

class Settings : public QTabWidget {
  QList<Style> styles;
  void add(QString title, const QString &key, QFont fallback) {
    int index=styles.size();
    styles.append(Style(key,fallback));
    auto *page=new QWidget;
    addTab(page,title);
    auto *layout=new QVBoxLayout(page);
    auto *row=new QHBoxLayout;
    layout->addLayout(row);
    auto *family=new QFontComboBox;
    auto *size=new QSpinBox;
    auto *sample=new QLabel("Aa 0O 1Il {}    FreeSCP    12:30");
    auto *reset=new QPushButton(FscText::tr("System default"));
    reset->setObjectName(key=="editor" ? "systemFont" : key+"Reset");
    family->setObjectName(key+"Font");
    size->setObjectName(key+"Size");
    size->setRange(6,72);
    size->setSuffix(" pt");
    sample->setObjectName(key+"Sample");
    sample->setAutoFillBackground(true);
    sample->setTextInteractionFlags(Qt::TextSelectableByMouse);
    sample->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Ignored);
    sample->setMinimumHeight(120);
    row->addWidget(family);
    row->addWidget(size);
    row->addWidget(reset);
    auto *colors=new QHBoxLayout;
    layout->addLayout(colors);
    layout->addWidget(sample);
    layout->addStretch();
    auto preview=[this,index,family,size,sample] {
      const auto &style=styles[index];
      QSignalBlocker a(family), b(size);
      family->setCurrentFont(style.font);
      size->setValue(style.font.pointSize());
      style.apply(sample);
      sample->setSelection(0,2);
    };
    for (bool ink : {true,false}) {
      auto *button=new QPushButton(ink ? FscText::tr("Text color") : FscText::tr("Background color"));
      button->setObjectName(key+(ink ? "Text" : "Background"));
      colors->addWidget(button);
      connect(button,&QPushButton::clicked,this,[this,index,ink,sample,preview] {
        auto &style=styles[index];
        const auto palette=sample->palette();
        auto c=QColorDialog::getColor(palette.color(ink ? QPalette::Text : QPalette::Base),
                                      this,QString(),QColorDialog::DontUseNativeDialog);
        if (!c.isValid()) return;
        style.text=ink ? c : palette.color(QPalette::Text);
        style.background=ink ? palette.color(QPalette::Base) : c;
        preview();
      });
    }
    connect(family,&QFontComboBox::currentFontChanged,this,[this,index,preview](QFont f) {
      auto &style=styles[index];
      f.setPointSize(style.font.pointSize());
      style.font=f;
      style.custom=true;
      preview();
    });
    connect(size,&QSpinBox::valueChanged,this,[this,index,preview](int value) {
      styles[index].font.setPointSize(value);
      styles[index].custom=true;
      preview();
    });
    connect(reset,&QPushButton::clicked,this,[this,index,preview] {
      auto &style=styles[index];
      style.custom=false;
      style.font=style.base;
      style.text=style.background=QColor();
      preview();
    });
    preview();
  }
public:
  Settings(QFont listFont) {
    add(FscText::tr("Editor"),"editor",system());
    add(FscText::tr("File lists"),"lists",listFont);
    add(FscText::tr("Log"),"log",QApplication::font());
    add(FscText::tr("Queue"),"queue",QApplication::font());
  }
  bool validate() {
    for (int i=0;i<styles.size();++i) if (!styles[i].valid()) {
      setCurrentIndex(i);
      QMessageBox::warning(this,tabText(i),FscText::tr("Increase contrast between text and background (minimum 4.5:1)."));
      return false;
    }
    return true;
  }
  void save() const { for (const auto &style : styles) style.save(); }
};
}
