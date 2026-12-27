#pragma once
#include "icons.h"
#include "translations.h"
#include <QApplication>
#include <QMenu>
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

inline int fontIndex() {return qBound(0,QSettings().value("icons/toolbarFont",1).toInt(),2);}
inline QFont toolbarFont(int index) {
  auto font=QApplication::font();
  int delta=index==0?-1:index==2?2:0;
  if(font.pointSizeF()>0) font.setPointSizeF(qMax(1.,font.pointSizeF()+delta));
  else font.setPixelSize(qMax(1,font.pixelSize()+delta));
  return font;
}
inline int buttonHeight(QSize icon,const QFont &font) {
  return qMax(icon.height(),QFontMetrics(font).height())+10;
}
// QToolBar lays out widget actions from their hints, including overflow decisions.
class PanelButton final:public QToolButton {
public:
  QSize sizeHint() const override {
    auto hint=QToolButton::sizeHint();
    int h=buttonHeight(iconSize(),font());
    return {toolButtonStyle()==Qt::ToolButtonIconOnly?h:hint.width(),h};
  }
  QSize minimumSizeHint() const override {return sizeHint();}
};
inline void fit(QToolButton *b,QSize icon,const QFont &font) {
  b->setFont(font);
  b->setIconSize(icon);
  int h=buttonHeight(icon,font);
  b->setFixedHeight(h);
  if(b->toolButtonStyle()==Qt::ToolButtonIconOnly) b->setFixedWidth(h);
}

// Preserve the original buttons (including custom shortcut labels) in the overflow menu.
class FunctionBar final:public QWidget {
  QList<QToolButton*> buttons;
  QToolButton *more=new QToolButton(this);
  QMenu *menu=new QMenu(more);
  void arrange() {
    const int available=width()-4;
    int count=0,total=0;
    for(auto *b:buttons) {
      int needed=b->sizeHint().width();
      int reserve=count+1<buttons.size()?more->width()+2:0;
      if(total+needed+reserve>available) break;
      ++count;total+=needed;
    }
    bool overflow=count<buttons.size();
    more->setVisible(overflow);
    int space=available-total-(overflow?more->width():0);
    int gaps=qMax(1,count-1+int(overflow)),x=2;
    for(int i=0;i<buttons.size();++i) {
      auto *b=buttons[i];
      b->setVisible(i<count);
      if(i>=count) continue;
      int w=b->sizeHint().width();
      b->setGeometry(x+space*i/gaps,2,w,height()-4);
      x+=w;
    }
    more->move(width()-more->width()-2,2);
  }
  bool event(QEvent *e) override {
    auto result=QWidget::event(e);
    if(e->type()==QEvent::Resize || e->type()==QEvent::Show || e->type()==QEvent::LayoutRequest) arrange();
    return result;
  }
public:
  FunctionBar() {
    more->setText("…");more->setAccessibleName(FscText::tr("More"));
    more->setObjectName("functionOverflow");
    more->setMenu(menu);more->setPopupMode(QToolButton::InstantPopup);
    connect(menu,&QMenu::aboutToShow,this,[this]{
      menu->clear();
      for(auto *b:buttons) if(b->isHidden()) {
        auto *a=menu->addAction(b->icon(),b->text());
        a->setEnabled(b->isEnabled());
        connect(a,&QAction::triggered,b,&QToolButton::click);
      }
    });
  }
  void add(QToolButton *b) {b->setParent(this);buttons.append(b);}
  void refresh() {
    auto font=toolbarFont(fontIndex());
    setFont(font);
    for(auto *b:buttons) fit(b,tools(),font);
    fit(more,tools(),font);
    setFixedHeight(more->height()+4);
    arrange();
  }
};

class Settings : public QWidget {
  QComboBox *fontChoice=new QComboBox,*toolbar=new QComboBox, *list=new QComboBox;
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
    auto *fontRow=new QHBoxLayout;
    fontChoice->setObjectName("toolbarFont");
    fontChoice->addItems({FscText::tr("Compact"),FscText::tr("Standard"),FscText::tr("Large")});
    fontChoice->setCurrentIndex(fontIndex());
    auto *sample=new QLabel(FscText::tr("Copy"));
    sample->setObjectName("toolbarFontPreview");
    auto update=[sample](int n){sample->setFont(toolbarFont(n));};
    connect(fontChoice,&QComboBox::currentIndexChanged,this,update);
    update(fontIndex());
    auto *reset=new QPushButton(FscText::tr("Reset"));
    reset->setObjectName("toolbarFontReset");
    connect(reset,&QPushButton::clicked,this,[this]{fontChoice->setCurrentIndex(1);});
    fontRow->addWidget(fontChoice);fontRow->addWidget(sample);fontRow->addWidget(reset);
    form->addRow(FscText::tr("Toolbar font"),fontRow);
    add(list,"lists",FscText::tr("List icons"),appIcon("folder"));
  }
  void save() const {
    QSettings s;
    s.setValue("icons/toolbarFont",fontChoice->currentIndex());
    s.setValue("icons/lists",list->currentIndex());
    s.setValue("icons/tools",toolbar->currentIndex());
  }
};
}
