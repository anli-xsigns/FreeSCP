// Additional windows share the existing application controller and job scheduler.
// A page owns its panels. Only immutable session IDs survive an event loop.
struct WindowPage final : QSplitter {
  TabInfo info;
  FilePanel *local=new FilePanel(nullptr,true);
  FilePanel *other=new FilePanel(nullptr,true,"right");
  FilePanel *side=local;
  QStringList routing;
  explicit WindowPage(TabInfo meta):info(std::move(meta)) {
    addWidget(local);addWidget(other);
    setSizes({550,550});
    local->setLocal();other->setLocal();
    for (auto *panel:{local,other}) {
      panel->onActivated=[this,panel]{
        side=panel;
        local->setActive(local==side);
        other->setActive(other==side);
      };
      panel->onSwitchPanel=[this,panel]{(panel==local?other:local)->view()->setFocus();};
    }
    local->onActivated();
  }
};
struct Companion final : QMainWindow {
  QTabWidget *pages=new QTabWidget;
  std::function<bool(int)> requestClose;
  std::function<void(engine::ConnectOptions)> login;
  std::function<void(WindowPage*,FilePanel*,QStringList)> copy;
  bool blocked=false;
  WindowPage *page(int i) const {return static_cast<WindowPage*>(pages->widget(i));}
  WindowPage *current() const {return page(pages->currentIndex());}
  void closeEvent(QCloseEvent *event) override {
    if (blocked || !requestClose(-1)) event->ignore();
    else event->accept();
  }
};
QSet<Companion*> companions;
QList<QPointer<Companion>> windowOrder;
QPointer<QMainWindow> lastBrowser=&window;
QObject::connect(&app,&QApplication::focusChanged,&window,[&](QWidget*,QWidget *next){
  if (!next) return;
  auto *top=next->window();
  if (top==&window) lastBrowser=&window;
  for (auto *w:companions) if (w==top) lastBrowser=w;
});
TabHandoff handoff;
handoff.watch(tabBar);
QPointer<Companion> resumeWindow;
dialogOwner=[&](const transfer::Job &job)->QWidget* {
  for (auto *w:companions) for (int i=0;i<w->pages->count();++i) {
    const auto &meta=w->page(i)->info;
    if ((job.session && job.session==meta.sessionId) || (job.localTab && job.localTab==meta.identity)) return w;
  }
  return &window;
};
std::function<bool()> lastCompanion;
auto attachPage=[&](Companion *w,TabInfo meta,QString local,QString other) {
  auto *p=new WindowPage(meta);
  p->local->useHistory(meta.localHistory);
  p->other->useHistory(meta.otherHistory);
  auto id=meta.sessionId;
  if (id) {
    p->other->spaceSession=id;
    p->other->setRemote(meta.standardTitle,endpointKey(meta.endpoint,meta.siteId));
    p->other->sessionList=[id](const QString &path,std::string *error) {
      if (!engine::insideEngine() && (!gTransferRunning.load() || queueNavigation)) {
        const int index=engine::sessionIndex(id);
        if (index>=0) {
          auto previous=engine::activeSession();
          auto restore=qScopeGuard([previous]{engine::switchSession(previous);});
          engine::switchSession(index);
          if (engine::activeSessionId()==id) return engine::listRemoteDir(s8(path),error);
        }
      }
      if (error) *error="Session unavailable";
      return std::vector<engine::DirEntry>{};
    };
    companionSessions.insert(id);
    p->other->onListing=[id,site=meta.siteId,endpoint=transfer::endpointId(meta.endpoint)](int owner,const QString &path,const std::vector<engine::DirEntry> &rows){
      if (owner!=id || site.isEmpty() || !offlineList::enabled()) return;
      deployment::Site target;
      target.id=site;target.endpoint=endpoint;
      offlineList::capture(target,path,rows);
    };
    p->local->setTransferCaption(FscText::tr("Upload"),"upload");
    p->other->setTransferCaption(FscText::tr("Download"),"download");
  }
  for (auto *panel:{p->local,p->other}) {
    panel->onListError=[p](QString reason){if (auto *owner=dynamic_cast<Companion*>(p->window())) owner->statusBar()->showMessage(reason);};
    panel->onCommand=[p,panel](QString cmd){
      auto *owner=dynamic_cast<Companion*>(p->window());
      if (owner && cmd=="transfer") owner->copy(p,panel,panel->selected(true));
    };
    panel->onDropFiles=[p](FilePanel *from,QStringList names){
      if (auto *owner=dynamic_cast<Companion*>(p->window())) owner->copy(p,from,names);
    };
  }
  w->pages->addTab(p,appIcon(id?"login":"folder"),meta.standardTitle);
  w->pages->setCurrentWidget(p);
  if (!p->local->navigate(local)) p->local->navigate(QDir::homePath());
  p->other->navigate(other);
  p->local->view()->setFocus();
  return p;
};
std::function<Companion*()> newWindow;
newWindow=[&] {
  auto *w=new Companion;
  companions.insert(w);
  windowOrder.append(w);
  w->setAttribute(Qt::WA_DeleteOnClose);
  w->resize(1100,650);
  w->setCentralWidget(w->pages);
  w->pages->setTabsClosable(true);
  w->pages->setMovable(true);
  auto *strip=w->pages->tabBar();
  handoff.watch(strip);
  strip->setContextMenuPolicy(Qt::CustomContextMenu);
  QObject::connect(strip,&QTabBar::customContextMenuRequested,w,[&,strip,w](QPoint point){
    int index=strip->tabAt(point);
    if (index<0) return;
    auto *menu=new QMenu(strip);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    windowTargets(menu,strip,index);
    auto *p=w->page(index);
    menu->addAction(p->info.pinned?FscText::tr("Unpin Tab"):FscText::tr("Pin Tab"),p,[p,w]{
      p->info.pinned=!p->info.pinned;
      int n=w->pages->indexOf(p);
      if (n>=0) w->pages->setTabToolTip(n,p->info.pinned?FscText::tr("Pin Tab"):QString());
    });
    menu->popup(strip->mapToGlobal(point));
  });
  QObject::connect(w->pages,&QTabWidget::currentChanged,w,[w](int i){
    w->setWindowTitle(w->pages->tabText(i)+" — FreeSCP");
  });
  auto localPage=[&,w]{
    attachPage(w,{-1,FscText::tr("Local Tab"),{},{},{},{}},QDir::homePath(),QDir::homePath());
  };
  w->copy=[&,w](WindowPage *p,FilePanel *from,QStringList names){
    if (names.isEmpty() || w->blocked || queueUnavailable || w->current()!=p ||
        (from!=p->local && from!=p->other)) return;
    QScopedValueRollback<bool> guard(w->blocked,true);
    auto *to=from==p->local?p->other:p->local;
    QStringList paths;
    QMap<QString,engine::DirEntry> entries;
    for (const auto &name:names) {
      auto *entry=from->entryNamed(name);
      if (!entry || entry->isParent) return;
      auto path=u8(engine::joinPath(s8(from->path()),s8(name)));
      paths<<path;
      entries.insert(path,*entry);
    }
    const auto target=to->path();
    const auto origin=p->info;
    auto settings=profileTransfers(origin.siteId);
    if (settings.namePolicy && origin.sessionId) {
      appMessage(w,FscText::tr("Transfer settings"),FscText::tr("Review destination names in the first window."));
      return;
    }
    if (QMessageBox::question(w,FscText::tr("Copy"),
        Qt::convertFromPlainText(FscText::tr("Copy %1 item(s) to %2 in %3 (session %4)?")
          .arg(paths.size()).arg(target,origin.standardTitle).arg(origin.sessionId)),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    submit(paths,target,from->isRemote(),to->isRemote(),false,false,origin.sessionId,&settings,{},
           from->isRemote()?&entries:nullptr,{},nullptr,-1,true,{},&origin,w);
  };
  auto opened=[&,w](const engine::ConnectOptions &o,const engine::ConnectResult &result){
    auto label=u8(o.user)+"@"+u8(o.host);
    QString symbol;
    auto color=tabColor::saved(u8(o.siteId),symbol);
    TabInfo meta{engine::activeSession(),label,u8(o.siteId),color,symbol,
                 {o.host,o.user,o.port,o.protocol,o.tls,o.ftpExplicitTls},engine::activeSessionId()};
    auto *p=attachPage(w,meta,o.localDir.empty()?QDir::homePath():u8(o.localDir),u8(result.currentDir));
    auto profile=directorySync::Profile::remote(o,protocolName(o.protocol));
    p->routing=QStringList{profile.key,profile.endpoint};
    if (!o.remoteDir.empty()) p->other->navigate(u8(o.remoteDir));
  };
  w->login=[&,w,opened](engine::ConnectOptions o){
    if (w->blocked || busy() || engine::insideEngine()) return;
    QScopedValueRollback<bool> guard(w->blocked,true);
    int previous=engine::activeSessionId();
    auto restore=qScopeGuard([previous]{engine::switchSession(engine::sessionIndex(previous));});
    auto result=connectShowing(o,false,w);
    if (result.ok) opened(o,result);
    else if (!result.cancelled) appMessage(w,FscText::tr("Login"),u8(result.error));
  };
  auto remotePage=[&,w,opened]{
    if (w->blocked || busy() || engine::insideEngine()) return;
    auto lp=showLoginDialog(w,nullptr,siteStatus());
    if (!lp.ok || busy()) return;
    if (lp.sites.isEmpty()) { if (!lp.o.host.empty()) w->login(lp.o); return; }
    QScopedValueRollback<bool> guard(w->blocked,true);
    int previous=engine::activeSessionId();
    BatchLogin batch(w);
    batch.run(lp.sites,opened,[w](QString name,QString reason){w->statusBar()->showMessage(name+" · "+reason);});
    engine::switchSession(engine::sessionIndex(previous));
  };
  w->requestClose=[&,w](int index){
    if (w->blocked || scheduling || engine::insideEngine() || QApplication::activeModalWidget()) return false;
    QScopedValueRollback<bool> guard(w->blocked,true);
    bool whole=index<0 || w->pages->count()==1;
    for (int i=0;i<w->pages->count();++i) if ((whole || i==index) && w->page(i)->info.pinned &&
        QMessageBox::question(w,FscText::tr("Close Pinned Tab"),FscText::tr("Close the pinned tab “")+w->pages->tabText(i)+"”?",
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return false;
    if (whole && window.isHidden() && companions.size()==1) {
      if (!lastCompanion()) {
#ifdef Q_OS_MACOS
        if (QSettings().value("menu/stayRunning",false).toBool()) { w->hide(); resumeWindow=w; }
#endif
        return false;
      }
    } else {
      QSet<int> sessions;
      QSet<quint64> identities;
      for (int i=0;i<w->pages->count();++i) if (whole || i==index) {
        const auto &meta=w->page(i)->info;
        if (meta.sessionId) sessions.insert(meta.sessionId);
        identities.insert(meta.identity);
      }
      QList<quint64> affected;
      for (auto id:openJobs()) {
        auto &job=records[id];
        if (sessions.contains(job.session) || identities.contains(job.localTab)) affected<<id;
      }
      if (!affected.isEmpty()) {
        QMessageBox box(QMessageBox::Question,FscText::tr("Close Tabs"),
          FscText::tr("Open transfers in the selected tabs: %1").arg(affected.size()),QMessageBox::NoButton,w);
        auto *keep=box.addButton(FscText::tr("Keep tabs open"),QMessageBox::RejectRole);
        auto *run=box.addButton(FscText::tr("Continue in background"),QMessageBox::AcceptRole);
        auto *stop=box.addButton(FscText::tr("Cancel transfers and close"),QMessageBox::DestructiveRole);
        box.setDefaultButton(keep);box.exec();
        if (box.clickedButton()==stop) cancelJobs(affected);
        else if (box.clickedButton()!=run) return false;
      }
      backgroundSessions.unite(sessions);
      scheduleCleanup();
    }
    if (whole && editorTabs->owner()==w) editorTabs->detach();
    if (whole) {companions.remove(w);windowOrder.removeAll(w);}
    else {auto *p=w->page(index);w->pages->removeTab(index);p->deleteLater();}
    return true;
  };
  QObject::connect(w->pages,&QTabWidget::tabCloseRequested,w,[w](int i){
    if (w->pages->count()==1) w->close();else w->requestClose(i);
  });
  auto *menu=w->menuBar()->addMenu(FscText::tr("&Tabs"));
  editorTabs->commands(menu,w);
  auto *bar=w->addToolBar(FscText::tr("&Tabs"));
  bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  auto action=[&](QString label,QString icon,QKeySequence key,std::function<void()> run){
    auto *a=menu->addAction(appIcon(icon),label,w,run,key);
    bar->addAction(a);
  };
  action(FscText::tr("New Window"),"tab",QKeySequence("Ctrl+Shift+N"),[&]{newWindow();});
  action(FscText::tr("Remote Tab…"),"login",QKeySequence("Ctrl+T"),remotePage);
  action(FscText::tr("Local Tab"),"folder",{},localPage);
  action(FscText::tr("Copy"),"copy",QKeySequence("F5"),[w]{auto *p=w->current();if (p) w->copy(p,p->side,p->side->selected(true));});
  action(FscText::tr("Refresh"),"refresh",QKeySequence("Ctrl+R"),[w]{if(auto *p=w->current()) p->side->navigate(p->side->path());});
  action(FscText::tr("Tree"),"folder",{},[w]{if(auto *p=w->current()) p->side->setTreeVisible(!p->side->treeVisible());});
  action(FscText::tr("Queue"),"queue",{},[&]{window.show();window.raise();queueDock->show();});
  menu->addAction(FscText::tr("&Quit"),w,doQuit,QKeySequence::Quit)->setMenuRole(QAction::QuitRole);
  localPage();
  w->show();
  return w;
};
