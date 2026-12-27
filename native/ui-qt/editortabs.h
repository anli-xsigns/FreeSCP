#pragma once
#include "editor.h"
#include <QFileInfo>
#include <QScopedValueRollback>
#include <QTabWidget>
#include <QCloseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTabBar>
#include <QDockWidget>
#include <QMenu>
#include <QKeyEvent>

// Each page keeps its own document, codec, undo stack and save callbacks.
class EditorTabs final : public QMainWindow {
  QTabWidget *tabs=new QTabWidget;
  bool closing=false;
  QPointer<QMainWindow> home;
  QPointer<QDockWidget> dock;
  QByteArray separateGeometry;
  int requestedHeight=280;
  bool eventFilter(QObject *obj,QEvent *e) override {
    if (dock && obj==dock && e->type()==QEvent::Resize && dock->isVisible() && dock->height()>=100)
      requestedHeight=dock->height();
    if (!dock || (e->type()!=QEvent::ShortcutOverride && e->type()!=QEvent::KeyPress)) return false;
    auto *target=qobject_cast<QWidget*>(obj);
    if (!target || !current() || !current()->isAncestorOf(target)) return false;
    auto *key=static_cast<QKeyEvent*>(e);
    const auto sequence=QKeySequence(key->keyCombination());
    for (auto *action:current()->findChildren<QAction*>()) {
      if (!action->shortcuts().contains(sequence)) continue;
      if (qobject_cast<QLineEdit*>(target) && (key->matches(QKeySequence::Undo) ||
          key->matches(QKeySequence::Cut) || key->matches(QKeySequence::Paste) ||
          key->matches(QKeySequence::Copy))) return false;
      key->accept();
      if (e->type()==QEvent::KeyPress && action->isEnabled()) action->trigger();
      return true;
    }
    if (e->type()==QEvent::ShortcutOverride && (key->key()==Qt::Key_Delete || key->key()==Qt::Key_Backspace ||
        (key->key()>=Qt::Key_F1 && key->key()<=Qt::Key_F12))) {
      e->accept();return true;
    }
    return false;
  }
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
  QMainWindow *owner() const {return dock?static_cast<QMainWindow*>(dock->parentWidget()):nullptr;}
  bool concealed() const {return dock && dock->isHidden();}
  int panelHeight() const {return dock && !dock->isHidden()?dock->height():requestedHeight;}
  void detach() {
    if (!dock) return;
    auto *host=owner();
    requestedHeight=panelHeight();
    hide();
    setParent(home,Qt::Window);
    host->removeDockWidget(dock);
    dock->deleteLater();dock.clear();
    if (!separateGeometry.isEmpty()) restoreGeometry(separateGeometry);
    if (count()) {show();activate(current());}
  }
  void attach(QMainWindow *host,int height=0,bool hidden=false) {
    if (!host) return;
    if (host!=owner()) {
      detach();
      separateGeometry=saveGeometry();
      dock=new QDockWidget(FscText::tr("Editor"),host);
      dock->setObjectName("documentDock");
      dock->setFeatures(QDockWidget::DockWidgetClosable);
      setParent(dock,Qt::Widget);
      dock->setWidget(this);
      host->addDockWidget(Qt::BottomDockWidgetArea,dock);
    }
    if (height>0) requestedHeight=height;
    show();
    dock->hide();
    if (count() && !hidden) activate(current());
  }
  void commands(QMenu *menu,QMainWindow *host) {
    auto *group=menu->addMenu(FscText::tr("Editor"));
    auto *here=group->addAction(FscText::tr("Dock editor here"),this,[this,host]{attach(host);});
    auto *away=group->addAction(FscText::tr("Undock editor"),this,[this]{detach();});
    auto *toggle=group->addAction(FscText::tr("Show or hide editor"),this,[this]{
      if (!count()) return;
      if (dock ? !concealed() : isVisible()) {
        if (dock) {requestedHeight=dock->height();dock->hide();} else hide();
      } else activate(current());
    });
    connect(group,&QMenu::aboutToShow,group,[=]{
      here->setEnabled(owner()!=host);away->setEnabled(owner()!=nullptr);toggle->setEnabled(count()>0);
    });
  }
  explicit EditorTabs(QMainWindow *parent):QMainWindow(parent,Qt::Window),home(parent) {
    qApp->installEventFilter(this);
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
    if (dock) {
      const bool opening=dock->isHidden();
      dock->show();show();
      if (opening || dock->height()<100)
        owner()->resizeDocks({dock.data()},{qMin(requestedHeight,owner()->height()/2)},Qt::Vertical);
      owner()->show();owner()->raise();owner()->activateWindow();
    } else {
      if (isMinimized()) showNormal(); else show();
      raise();activateWindow();
    }
    if (auto *text=ed->findChild<QPlainTextEdit*>()) text->setFocus();
    if (selected) selected(ed);
  }
  void append(EditorWindow *ed,QStringList key,QString path,QString origin) {
    ed->setProperty("documentIdentity",key);
    ed->setProperty("documentPath",path);
    ed->setProperty("documentOrigin",origin);
    ed->setParent(tabs,Qt::Widget);
    for (auto *action:ed->findChildren<QAction*>()) if (!action->shortcuts().isEmpty()) {
      action->setShortcutContext(Qt::WidgetWithChildrenShortcut);
      ed->addAction(action);
    }
    tabs->addTab(ed,QString());
    connect(ed,&QWidget::windowTitleChanged,this,[this,ed]{label(ed);});
    ed->acceptedClose=[this,ed]{
      tabs->removeTab(tabs->indexOf(ed));
      if (!count()) {hide();if (dock) dock->hide();}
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
