#pragma once
#include "editor.h"
#include <QFileInfo>
#include <QScopedValueRollback>
#include <QTabWidget>
#include <QSplitter>
#include <QToolButton>
#include <QScrollBar>
#include <QTextBlock>
#include <QCloseEvent>
#include <QPlainTextEdit>
#include <QPointer>
#include <QTabBar>
#include <QDockWidget>
#include <QMenu>
#include <QKeyEvent>

// Each page keeps its own document, codec, undo stack and save callbacks.
class EditorTabs final : public QMainWindow {
  QSplitter *panes=new QSplitter(Qt::Horizontal);
  QTabWidget *primary=new QTabWidget,*secondary=new QTabWidget,*tabs=primary;
  bool linking=false,scrolling=false,moving=false;
  QTabWidget *sideOf(EditorWindow *ed) const {
    if (primary->indexOf(ed)>=0) return primary;
    return secondary->indexOf(ed)>=0?secondary:nullptr;
  }
  void focusPane(QTabWidget *side) {
    if (moving || !side || !side->count()) return;
    tabs=side;
    if (auto *ed=current()) {
      label(ed);
      if (selected) selected(ed);
    }
  }
  void transfer(EditorWindow *ed,QTabWidget *to) {
    QScopedValueRollback<bool> guard(moving,true);
    auto *from=sideOf(ed);
    from->removeTab(from->indexOf(ed));
    to->addTab(ed,QString());label(ed);
  }
  void follow(EditorWindow *ed) {
    if (!linking || scrolling || moving || !ed->isVisible()) return;
    auto *from=sideOf(ed);
    if (!from || from->currentWidget()!=ed) return;
    auto *to=from==primary?secondary:primary;
    if (!to->currentWidget()) return;
    QScopedValueRollback<bool> guard(scrolling,true);
    auto *input=ed->findChild<QPlainTextEdit*>();
    auto *other=to->currentWidget()->findChild<QPlainTextEdit*>();
    const int line=input->cursorForPosition(QPoint(1,1)).blockNumber();
    auto target=other->document()->findBlockByNumber(qMin(line,other->blockCount()-1));
    other->verticalScrollBar()->setValue(target.firstLineNumber());
  }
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
    auto *tabs=sideOf(ed);
    if (!tabs) return;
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
    setCentralWidget(panes);panes->setChildrenCollapsible(false);
    for (auto *side:{primary,secondary}) {
      panes->addWidget(side);
      if (side==primary) side->tabBar()->setObjectName("primaryDocuments");
      side->setTabsClosable(true);side->setMovable(true);
      side->setElideMode(Qt::ElideNone);side->setUsesScrollButtons(true);
      side->setDocumentMode(true);
      auto *tools=new QToolButton(side);
      tools->setText("⋯");tools->setAutoRaise(true);
      tools->setToolTip(FscText::tr("Editor panes"));
      tools->setAccessibleName(tools->toolTip());
      tools->setPopupMode(QToolButton::InstantPopup);
      auto *menu=new QMenu(tools);
      auto *move=menu->addAction(FscText::tr("Move tab to other pane"),this,[this,side]{
        focusPane(side);moveCurrent();
      });
      auto *sync=menu->addAction(FscText::tr("Scroll together"));
      sync->setCheckable(true);
      connect(sync,&QAction::triggered,this,[this](bool on){link(on);});
      auto *combine=menu->addAction(FscText::tr("Join panes"),this,[this,side]{focusPane(side);join();});
      connect(menu,&QMenu::aboutToShow,this,[this,side,move,sync,combine]{
        move->setEnabled(side->count()>1 || split());
        sync->setChecked(linking);sync->setEnabled(split());combine->setEnabled(split());
      });
      tools->setMenu(menu);side->setCornerWidget(tools);
      connect(side,&QTabWidget::tabCloseRequested,this,[this,side](int i){
        auto *ed=static_cast<EditorWindow*>(side->widget(i));
        if (ed) {activate(ed);ed->close();}
      });
      connect(side,&QTabWidget::currentChanged,this,[this,side](int){focusPane(side);});
    }
    secondary->hide();
    connect(qApp,&QApplication::focusChanged,this,[this](QWidget*,QWidget *w){
      if (!w) return;
      for (auto *side:{primary,secondary}) if (side->isAncestorOf(w)) focusPane(side);
    });
    resize(940,640);
  }
  bool split() const {return secondary->count()>0;}
  void link(bool on) {linking=on && split();}
  void join() {
    auto *keep=current();
    linking=false;
    while (secondary->count()) transfer(static_cast<EditorWindow*>(secondary->widget(0)),primary);
    tabs=primary;secondary->hide();
    if (keep) activate(keep);
  }
  void moveCurrent() {
    auto *ed=current();
    if (!ed || count()<2) return;
    bool first=!split();
    auto *to=tabs==primary?secondary:primary;
    transfer(ed,to);
    if (!primary->count() || !secondary->count()) {join();activate(ed);return;}
    secondary->show();
    if (first) panes->setSizes({500,500});
    activate(ed);
  }
  EditorWindow *page(int i) const {
    return static_cast<EditorWindow*>(i<primary->count()?primary->widget(i):secondary->widget(i-primary->count()));
  }
  EditorWindow *current() const {return static_cast<EditorWindow*>(tabs->currentWidget());}
  int count() const {return primary->count()+secondary->count();}
  bool contains(EditorWindow *ed) const {return sideOf(ed)!=nullptr;}
  EditorWindow *find(const QStringList &key) const {
    for (int i=0;i<count();++i)
      if (page(i)->property("documentIdentity").toStringList()==key) return page(i);
    return nullptr;
  }
  void activate(EditorWindow *ed) {
    if (!contains(ed)) return;
    tabs=sideOf(ed);
    tabs->setCurrentWidget(ed);
    focusPane(tabs);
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
    auto *input=ed->findChild<QPlainTextEdit*>();
    connect(input->verticalScrollBar(),&QScrollBar::valueChanged,this,[this,ed]{follow(ed);});
    ed->acceptedClose=[this,ed]{
      auto *side=sideOf(ed);
      side->removeTab(side->indexOf(ed));
      if (side->count()==0) join();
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
