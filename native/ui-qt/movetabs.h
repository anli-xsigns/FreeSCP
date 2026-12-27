movedEditorPanel=[&](int id)->FilePanel* {
  for (auto *w:companions) if (w->current() && w->current()->info.sessionId==id) return w->current()->other;
  return nullptr;
};
// A tab index is only meaningful within one event. Menus and drags carry
// the stable identity and resolve both strips again when committed.
auto companionFor=[&](QTabBar *bar)->Companion* {
  for (auto *w:companions) if (w->pages->tabBar()==bar) return w;
  return nullptr;
};
handoff.identify=[&](QTabBar *bar,int i)->quint64 {
  if (!bar || i<0 || i>=bar->count()) return 0;
  if (bar==tabBar) return tabSessions.at(i).identity;
  auto *w=companionFor(bar);
  return w?w->page(i)->info.identity:0;
};
auto movePage=[&](QTabBar *from,quint64 identity,QTabBar *to,int at)->bool {
  auto *src=companionFor(from),*dst=companionFor(to);
  if (!from || !to || from==to || !identity || (!src && from!=tabBar) || (!dst && to!=tabBar) ||
      (src && src->blocked) || (dst && dst->blocked) || tabSwitching || scheduling ||
      pendingActivation || engine::insideEngine() || (gTransferRunning.load() && !queueNavigation)) return false;
  int i=0;
  while (i<from->count() && handoff.identify(from,i)!=identity) ++i;
  if (i==from->count()) return false;
  auto *p=src?src->page(i):nullptr;
  const auto title=from->tabText(i);
  TabInfo meta=p?p->info:tabSessions.at(i);
  if (meta.lost) return false;
  if (meta.sessionId) {
    meta.session=engine::sessionIndex(meta.sessionId);
    if (meta.session<0 || !engine::connectedSession(meta.session,nullptr)) return false;
  }
  QScopedValueRollback<bool> switching(tabSwitching,true);
  QScopedValueRollback<bool> deferSpace(FilePanel::movingTab,true);
  bool dummySource=false,dummyTarget=false;
  QScopedValueRollback<bool> sourceGuard(src?src->blocked:dummySource,true);
  QScopedValueRollback<bool> targetGuard(dst?dst->blocked:dummyTarget,true);
  at=qBound(0,at,to->count());
  if (!src) {
    auto data=tabBar->tabData(i).toStringList();
    QString a=data.value(meta.sessionId?1:0),b=data.value(meta.sessionId?0:1);
    if (i==curTab) {
      left->saveSelection();right->saveSelection();
      a=left->path();b=right->path();
    }
    const int previous=dst->pages->currentIndex();
    p=attachPage(dst,meta,a,b);
    p->routing=data.mid(2);
    if (p->local->path()!=a || p->other->path()!=b) {
      companionSessions.remove(meta.sessionId);
      dst->pages->removeTab(dst->pages->indexOf(p));
      dst->pages->setCurrentIndex(previous);
      p->deleteLater();
      return false;
    }
    if (meta.sessionId) stopInactive(meta.sessionId);
    tabBar->removeTab(i);
    tabSessions.erase(tabSessions.begin()+i);
    if (curTab==i) {
      curTab=-1;
      if (tabBar->count()) {
        activateTab(tabBar->currentIndex());
        updateProduction();
      }
      else {
        left->useHistory(std::make_shared<FilePanel::Navigation>());
        right->useHistory(std::make_shared<FilePanel::Navigation>());
        left->setLocal();right->setLocal();
        left->navigate(QDir::homePath());right->navigate(QDir::homePath());
        addLocalTab();
        updateProduction();
      }
    } else if (i<curTab) --curTab;
  } else {
    p->local->saveSelection();p->other->saveSelection();
    src->pages->removeTab(i);
    if (dst) dst->pages->insertTab(at,p,title);
    else {
      if (curTab>=0) {
        if (tabSessions[curTab].sessionId) saveRemotePaths();
        else tabBar->setTabData(curTab,QStringList{left->path(),right->path()});
      }
      companionSessions.remove(meta.sessionId);
      int boundary=tabBar->pinnedCount();
      at=meta.pinned?qMin(boundary,at):qMax(boundary,at);
      tabSessions.insert(tabSessions.begin()+at,meta);
      tabBar->insertTab(at,title);
      QStringList data{p->local->path(),p->other->path()};
      if (meta.sessionId) {data.swapItemsAt(0,1);data+=p->routing;}
      tabBar->setTabData(at,data);
      tabBar->refreshIcon(at);tabBar->refreshMarker(at);
      tabRow->show();tabBar->setCurrentIndex(at);
      activateTab(at);
      updateProduction();
      p->deleteLater();
      window.show();window.raise();
    }
    if (!src->pages->count()) attachPage(src,{-1,FscText::tr("Local Tab"),{},{},{},{}},QDir::homePath(),QDir::homePath());
  }
  if (dst) {
    int n=dst->pages->indexOf(p);
    dst->pages->setTabText(n,title);
    dst->pages->setTabIcon(n,meta.sessionId?tabColor::icon(meta.symbol,meta.color,false):appIcon("folder"));
    dst->pages->setTabToolTip(n,meta.pinned?FscText::tr("Pin Tab"):QString());
    to->moveTab(n,qMin(at,to->count()-1));
    dst->pages->setCurrentWidget(p);
    dst->setWindowTitle(title+" — FreeSCP");
    dst->show();dst->raise();
    p->local->restoreSelection();p->other->restoreSelection();
  }
  return true;
};
handoff.move=movePage;
windowTargets=[&](QMenu *menu,QTabBar *bar,int i){
  const auto id=handoff.identify(bar,i);
  QPointer<QTabBar> source=bar;
  auto *choices=menu->addMenu(FscText::tr("Move to another window"));
  auto target=[&,source,id,choices](QTabBar *to,QString label){
    if (source==to) return;
    QPointer<QTabBar> destination=to;
    auto *positions=choices->addMenu(label);
    for (int n=0;n<=to->count();++n) {
      auto where=n==to->count()?FscText::tr("At end"):FscText::tr("Before %1 · %2").arg(n+1).arg(to->tabText(n));
      positions->addAction(where,&window,[&,source,id,destination,n]{
        if (source && destination && !movePage(source,id,destination,n))
          appMessage(source,FscText::tr("Move to another window"),FscText::tr("Finish the current operation or reconnect the tab before moving it."));
      });
    }
  };
  target(tabBar,FscText::tr("First window"));
  int number=1;
  for (auto *w:companions) target(w->pages->tabBar(),QString("%1 · %2").arg(++number).arg(w->windowTitle()));
  choices->setEnabled(!choices->actions().isEmpty());
  menu->addAction(FscText::tr("Move to new window"),&window,[&,source,id]{
    if (!source) return;
    auto *dst=newWindow();
    if (!movePage(source,id,dst->pages->tabBar(),0)) {
      dst->close();
      appMessage(source,FscText::tr("Move to another window"),FscText::tr("Finish the current operation or reconnect the tab before moving it."));
      return;
    }
    auto *placeholder=dst->page(1);
    dst->pages->removeTab(1);
    placeholder->deleteLater();
  });
  menu->addSeparator();
};
