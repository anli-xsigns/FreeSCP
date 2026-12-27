#pragma once
#include "editor.h"
#include <QFileInfo>
#include <QScopedValueRollback>
#include <QTabWidget>
#include <QCloseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTabBar>

// Each page keeps its own document, codec, undo stack and save callbacks.
class EditorTabs final : public QMainWindow {
  QTabWidget *tabs=new QTabWidget;
  bool closing=false;
  void label(EditorWindow *ed) {
    int i=tabs->indexOf(ed);
    if (i<0) return;
    auto path=ed->property("documentPath").toString();
    auto name=QFileInfo(path).fileName();
    auto origin=ed->property("documentOrigin").toString();
    QString caption=origin;
    if (ed->property("documentIdentity").toStringList().value(0)=="local" && origin.size()>28)
      caption="…/"+origin.section('/',-2);
    auto text=(ed->isModified()?QString("* "):QString())+name+" · "+caption;
    tabs->setTabText(i,text.replace("&","&&"));
    tabs->setTabToolTip(i,Qt::convertFromPlainText(origin+" — "+path));
    if (ed==current()) setWindowTitle(ed->windowTitle()+(origin.startsWith("/")?QString():" · "+origin));
  }
public:
  std::function<void(EditorWindow*)> selected;
  explicit EditorTabs(QWidget *parent):QMainWindow(parent,Qt::Window) {
    setCentralWidget(tabs);
    tabs->setTabsClosable(true);tabs->setMovable(true);
    tabs->setElideMode(Qt::ElideNone);tabs->setUsesScrollButtons(true);
    tabs->setDocumentMode(true);
    resize(940,640);
    connect(tabs,&QTabWidget::tabCloseRequested,this,[this](int i){
      auto *ed=page(i);
      if (ed) {activate(ed);ed->close();}
    });
    connect(tabs,&QTabWidget::currentChanged,this,[this](int){
      if (auto *ed=current()) {
        label(ed);
        if (selected) selected(ed);
      }
    });
  }
  EditorWindow *page(int i) const {return static_cast<EditorWindow*>(tabs->widget(i));}
  EditorWindow *current() const {return page(tabs->currentIndex());}
  int count() const {return tabs->count();}
  bool contains(EditorWindow *ed) const {return tabs->indexOf(ed)>=0;}
  EditorWindow *find(const QStringList &key) const {
    for (int i=0;i<count();++i)
      if (page(i)->property("documentIdentity").toStringList()==key) return page(i);
    return nullptr;
  }
  void activate(EditorWindow *ed) {
    if (!contains(ed)) return;
    tabs->setCurrentWidget(ed);
    if (isMinimized()) showNormal(); else show();
    raise();activateWindow();
    if (auto *text=ed->findChild<QPlainTextEdit*>()) text->setFocus();
    if (selected) selected(ed);
  }
  void append(EditorWindow *ed,QStringList key,QString path,QString origin) {
    ed->setProperty("documentIdentity",key);
    ed->setProperty("documentPath",path);
    ed->setProperty("documentOrigin",origin);
    ed->setParent(tabs,Qt::Widget);
    tabs->addTab(ed,QString());
    connect(ed,&QWidget::windowTitleChanged,this,[this,ed]{label(ed);});
    ed->acceptedClose=[this,ed]{
      tabs->removeTab(tabs->indexOf(ed));
      if (!count()) hide();
    };
    label(ed);activate(ed);
  }
  void closeEvent(QCloseEvent *event) override {
    if (closing) {event->ignore();return;}
    QScopedValueRollback<bool> guard(closing,true);
    while (auto *ed=current()) {
      if (!ed->close()) {event->ignore();activate(ed);return;}
    }
    event->accept();
  }
};
