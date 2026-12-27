// A frame on each row lets selective crash recovery keep window membership
// even if the first tab was not selected. Older arrays have no frames.
auto describeFrame=[&](int n,QMainWindow *w,QSplitter *split,FilePanel *a,FilePanel *b,FilePanel *side) {
  workspace::Frame frame;
  frame.number=n;
  frame.bounds=w->normalGeometry().isValid()?w->normalGeometry():w->geometry();
  frame.focused=lastBrowser==w;
  frame.right=side==b;
  frame.explorer=w==&window && explorer->isChecked();
  frame.leftTree=a->treeVisible();frame.rightTree=b->treeVisible();
  auto sizes=split->sizes();
  if (sizes.value(0)>0 && sizes.value(1)>0)
    frame.split=qBound(1,qRound(100.*sizes[0]/(sizes[0]+sizes[1])),99);
  return frame;
};
addWindows=[&](workspace::Layout &rows) {
  int skipped=0,n=0;
  auto first=describeFrame(0,&window,splitter,left,right,active);
  for (auto &row:rows) row.frame=first;
  for (auto ref:windowOrder) {
    auto *w=ref.data();
    if (!w || !companions.contains(w)) continue;
    ++n;
    for (int i=0;i<w->pages->count();++i) {
      auto *p=w->page(i);
      const auto &meta=p->info;
      if (meta.sessionId && meta.siteId.isEmpty()) {++skipped;continue;}
      auto title=w->pages->tabText(i);
      rows.append(workspace::Tab{meta.siteId,title==meta.standardTitle?QString():title,meta.color,
        p->local->path(),p->other->path(),!meta.sessionId,meta.pinned,i==w->pages->currentIndex(),
        describeFrame(n,w,p,p->local,p->other,p->side)});
    }
  }
  return skipped;
};
auto placeFrame=[](QMainWindow *w,workspace::Frame f){
  auto *screen=QGuiApplication::screenAt(f.bounds.center());
  if (!screen) screen=QGuiApplication::primaryScreen();
  if (!screen) return;
  const auto area=screen->availableGeometry();
  auto r=f.bounds;
  r.setSize(r.size().boundedTo(area.size()));
  r.moveLeft(qBound(area.left(),r.left(),area.right()-r.width()+1));
  r.moveTop(qBound(area.top(),r.top(),area.bottom()-r.height()+1));
  w->setGeometry(r);
};
auto layoutProtected=[&] {
  if (!openJobs().isEmpty() || !watcher->files().isEmpty() || scheduling || engine::insideEngine()) return true;
  for (auto e:editors) if (e && e->isVisible()) return true;
  for (auto *w:companions) if (w->blocked) return true;
  return false;
};
restoreWindows=[&](const workspace::Layout &rows,QProgressDialog *progress,bool recovery){
  QMap<int,workspace::Layout> groups;
  for (auto row:rows) groups[row.frame.number].append(row);
  if (groups.isEmpty()) return;
  const bool multiple=groups.lastKey()>0;
  auto &first=groups.first();
  const bool replace=(multiple || !companions.isEmpty()) && !recovery && !progress &&
                     (tabBar->count() || !companions.isEmpty());
  if (replace) {
    if (layoutProtected()) {
      appMessage(&window,FscText::tr("Workspace"),FscText::tr("Close editors and finish transfers before replacing these windows."));
      return;
    }
    QPointer<QWidget> previousFocus=QApplication::focusWidget();
    if (QMessageBox::question(&window,FscText::tr("Workspace"),
        FscText::tr("Replace all open windows and tabs, including pinned tabs?"),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes || layoutProtected()) {
      if (previousFocus) previousFocus->setFocus();
      return;
    }
  }
  auto oldWindows=companions;
  QSet<quint64> oldTabs;
  for (const auto &t:tabSessions) oldTabs.insert(t.identity);
  auto activeFrame=[](const workspace::Layout &list) {
    for (const auto &t:list) if (t.active) return t.frame;
    return list.front().frame;
  };
  const auto mainFrame=activeFrame(first);
  QPointer<QMainWindow> focus=&window;
  QScopedValueRollback<bool> restoring(restoringSession,progress || recovery);
  restoreFlat(first,progress);
  if (progress && progress->wasCanceled()) return;
  int opened=tabBar->count()-oldTabs.size();
  int number=first.size();
  QStringList issues;
  for (auto group=std::next(groups.cbegin());group!=groups.cend();++group) {
    auto *w=newWindow();
    auto *placeholder=w->current();
    WindowPage *selected=nullptr;
    const auto frame=activeFrame(group.value());
    placeFrame(w,frame);
    int tabNumber=0;
    for (const auto &t:group.value()) {
      ++tabNumber;
      if (progress) {
        progress->setValue(number);
        QApplication::processEvents();
        if (progress->wasCanceled()) break;
      }
      ++number;
      const auto name=workspace::profileName(t.profile);
      const auto label=FscText::tr("Window %1, tab %2").arg(group.key()+1).arg(tabNumber);
      WindowPage *p=nullptr;
      if (t.local) {
        p=attachPage(w,{-1,FscText::tr("Local Tab"),{},{},{},{}},t.left,t.right);
      } else {
        engine::ConnectOptions o;
        if (name.isEmpty() || !loadSite(name,o) || u8(o.siteId)!=t.profile) {
          issues<<label+" · "+t.title+" · "+FscText::tr("Profile missing or unavailable.");
          continue;
        }
        o.forwardAgent=false;o.localDir=s8(t.left);o.remoteDir=s8(t.right);
        const int count=w->pages->count();
        w->login(o);
        if (w->pages->count()==count) {issues<<label+" · "+name+" · "+FscText::tr("Login failed or cancelled.");continue;}
        p=w->current();
      }
      ++opened;
      if (t.active) selected=p;
      if (p->local->path()!=t.left || p->other->path()!=t.right)
        issues<<label+" · "+FscText::tr("Unavailable directory");
      int i=w->pages->indexOf(p);
      p->info.color=t.color;p->info.pinned=t.pinned;
      if (!t.title.isEmpty()) w->pages->setTabText(i,t.title);
      if (t.pinned) w->pages->setTabToolTip(i,FscText::tr("Pin Tab"));
      if (!t.local) w->pages->setTabIcon(i,tabColor::icon(p->info.symbol,t.color,false));
      p->local->setTreeVisible(t.frame.leftTree);p->other->setTreeVisible(t.frame.rightTree);
      p->setSizes({t.frame.split*10,(100-t.frame.split)*10});
      (t.frame.right?p->other:p->local)->onActivated();
    }
    if (w->pages->count()==1) {w->close();continue;}
    w->pages->removeTab(0);placeholder->deleteLater();
    w->pages->setCurrentWidget(selected?selected:w->page(0));
    auto *side=frame.right?w->current()->other:w->current()->local;
    side->onActivated();
    side->view()->setFocus();
    w->setWindowTitle(w->pages->tabText(w->pages->currentIndex())+" — FreeSCP");
    if (frame.focused) focus=w;
    if (progress && progress->wasCanceled()) break;
  }
  if (replace && opened && !layoutProtected()) {
    QList<int> remove;
    for (int i=0;i<tabBar->count();++i) if (oldTabs.contains(tabSessions[i].identity)) {
      tabSessions[i].pinned=false;
      remove<<i;
    }
    closeTabs(remove);
    for (auto *w:oldWindows) if (companions.contains(w)) {
      for (int i=0;i<w->pages->count();++i) w->page(i)->info.pinned=false;
      w->close();
    }
  }
  if (opened) {
    placeFrame(&window,mainFrame);
    explorer->setChecked(false);
    splitter->setSizes({mainFrame.split*10,(100-mainFrame.split)*10});
    left->setTreeVisible(mainFrame.leftTree);right->setTreeVisible(mainFrame.rightTree);
    (mainFrame.right?right:left)->onActivated();
    explorer->setChecked(mainFrame.explorer);
    if (focus) {
      focus->show();focus->raise();focus->activateWindow();
      if (auto *w=dynamic_cast<Companion*>(focus.data())) {
        w->current()->side->view()->setFocus();
      } else active->view()->setFocus();
      lastBrowser=focus;
    }
  }
  if (!issues.isEmpty()) appMessage(&window,FscText::tr("Workspace"),issues.join('\n'));
};
