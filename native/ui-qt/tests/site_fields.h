#include <QScrollBar>
#include "appearance.h"
#include <QScrollArea>

static void fieldChecks(bool advanced) {
  auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
  CHECK(dlg);
  auto *tabs=advanced?dlg->findChild<QTabWidget*>():dlg->findChild<QTabWidget*>("siteProperties");
  CHECK(tabs);
  const auto prefix=qEnvironmentVariable("TEST_SITE_SHOTS");
  auto page=[&](int index,QString name,bool shot) {
    tabs->setCurrentIndex(index);
    QTest::qWait(20);
    auto *body=tabs->currentWidget();
    auto *area=qobject_cast<QScrollArea*>(body);
    if(area) body=area->widget();
    QList<QRect> rects;
    for(auto *field:body->findChildren<QWidget*>()) {
      if(!field->isVisible() || field->window()!=dlg) continue;
      if(auto *edit=qobject_cast<QLineEdit*>(field)) {
        if(qobject_cast<QAbstractSpinBox*>(edit->parentWidget()) || qobject_cast<QComboBox*>(edit->parentWidget())) continue;
      } else if(!qobject_cast<QComboBox*>(field) && !qobject_cast<QAbstractSpinBox*>(field)) continue;
      auto rect=QRect(field->mapTo(body,QPoint()),field->size());
      for(auto other:rects) CHECK(!rect.intersects(other));
      rects.append(rect);
      if(area) area->ensureVisible(rect.center().x(),rect.center().y(),rect.width()/2+3,rect.height()/2+4);
      qInfo().noquote()<<"FIELD"<<name<<rects.size()<<field->metaObject()->className()<<field->height()
                       <<field->fontMetrics().height()<<field->objectName()<<field->sizeHint().height();
      if(field->height()<field->fontMetrics().height()) qInfo()<<"CLIPPED"<<name<<field->objectName();
      if(qEnvironmentVariableIsSet("TEST_FIELD_GROWTH")) {
        CHECK(field->height()>=field->fontMetrics().height());
        if(!qobject_cast<QComboBox*>(field) || field->styleSheet().isEmpty())
          CHECK(field->height()-field->sizeHint().height()==3);
        CHECK(body->rect().contains(rect));
        if(area && !area->viewport()->rect().contains(QRect(field->mapTo(area->viewport(),QPoint()),field->size()))) qInfo()<<"VIEW"<<area->viewport()->size()<<body->size()<<field->mapTo(area->viewport(),QPoint())<<field->size();
        if(area) CHECK(area->viewport()->rect().contains(QRect(field->mapTo(area->viewport(),QPoint()),field->size())));
      }
    }
    if(area) area->verticalScrollBar()->setValue(0);
    if(shot && !prefix.isEmpty()) CHECK(dlg->grab().save(prefix+"-"+name+".png"));
  };
  for(bool large:{false,true}) {
    dlg->resize(large?QSize(940,700):advanced?QSize(660,630):QSize(760,505));
    QTest::qWait(40);
    qInfo()<<"SIZE"<<advanced<<large<<dlg->size()<<dlg->devicePixelRatioF();
    auto key=QString(large?"wide":"small");
    if(advanced && dlg->findChild<QComboBox*>("proxyMethod")->count()==4) key+="-ftp";
    if(advanced) {
      for(int i=0;i<tabs->count();++i) page(i,key+"-advanced"+QString::number(i),large && i==1);
      auto *proxy=dlg->findChild<QComboBox*>("proxyMethod");
      if(proxy->count()>5){proxy->setCurrentIndex(5);page(1,key+"-program",false);proxy->setCurrentIndex(2);}
    } else {
      auto *proto=dlg->findChild<QComboBox*>("loginProtocol");
      for(int i=0;i<proto->count();++i) {
        proto->setCurrentIndex(i);
        page(0,key+"-protocol"+QString::number(i),large && i==0);
      }
      proto->setCurrentIndex(0);
      page(1,key+"-appearance",false);page(2,key+"-organization",false);
      qInfo()<<"UNCHANGED"<<dlg->findChild<QLineEdit*>("siteSearch")->height()
             <<dlg->findChild<QPlainTextEdit*>("siteNotes")->height();
    }
  }
  if(advanced && qEnvironmentVariableIsSet("TEST_FIELD_GROWTH")) {
    dlg->resize(540,520);
    for(int i=0;i<tabs->count();++i) page(i,"compact"+QString::number(i),false);
  }
  dlg->reject();
}
