  auto testMenus = [&] {
    using syncTest::require;
    auto *view=left->view();
    QFile extra(left->path()+"/second");
    require(extra.open(QIODevice::WriteOnly|QIODevice::NewOnly),"second file");
    extra.close();
    left->refresh();
    shortcuts::saved.insert("main-open","F12");
    shortcuts::saved.insert("main-delete-files","");
    for (int count:{0,1,2}) {
      view->clearSelection();
      if (count) left->selectNames(count==1?QStringList{"sample.txt"}:QStringList{"sample.txt","second"});
      const auto rows=view->selectionModel()->selectedRows();
      require(rows.size()==count,"selection");
      const auto pos=count?view->visualRect(rows.first()).center():QPoint(-1,-1);
      if (count) {
        for (auto t:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
          QMouseEvent event(t,pos,view->viewport()->mapToGlobal(pos),Qt::RightButton,
                            t==QEvent::MouseButtonPress?Qt::RightButton:Qt::NoButton,Qt::NoModifier);
          QApplication::sendEvent(view->viewport(),&event);
        }
      }
      QTimer::singleShot(0,&window,[&]{
        auto *menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
        require(menu && view->selectionModel()->selectedRows().size()==count,"preserved selection");
        QList<QAction*> entries;
        for (auto *action:menu->actions()) if (!action->isSeparator()) entries<<action;
#ifdef Q_OS_MACOS
        require(entries.size()==22 && entries.at(8)->text()==FscText::tr("Delete permanently…") &&
                entries.at(8)->isEnabled()==(count>0),"separate permanent delete");
        entries.removeAt(8);
#endif
        require(entries.size()==21,"file actions");
        require(entries[1]->text()==shortcuts::contextLabel(FscText::tr("&Open\tF3"),"main-open") &&
                entries[1]->text().endsWith("F12") && !entries[7]->text().contains('\t'),"live bindings");
        for (int i:{0,1,2,3,14}) require(entries[i]->isEnabled()==(count==1),"one file");
        for (int i:{4,5,6,7,8,10,11,13,18}) require(entries[i]->isEnabled()==(count>0),"selection action");
        require(entries[9]->menu() && entries[9]->menu()->actions().size()==4 &&
                entries[9]->menu()->actions().at(1)->menu() &&
                entries[9]->menu()->actions().at(1)->text()==FscText::tr("New from template"),"create actions");
        QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QApplication::sendEvent(menu,&escape);
      });
      view->customContextMenuRequested(pos);
      require(!QApplication::activePopupWidget() && window.focusWidget()==view,"popup focus");
    }
    tabBar->customContextMenuRequested(tabBar->tabRect(tabBar->currentIndex()).center());
    auto *tabs=qobject_cast<QMenu*>(QApplication::activePopupWidget());
    require(tabs && tabs->actions().first()->menu(),"tab commands");
    QAction *rename=nullptr;
    for (auto *a:tabs->actions()) if (a->text()==FscText::tr("Rename Tab…")) rename=a;
    require(rename,"tab rename");
    const auto title=tabBar->tabText(tabBar->currentIndex());
    tabs->close();
    QTimer::singleShot(0,&window,[]{
      auto *input=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
      syncTest::require(input,"rename dialog");
      input->setTextValue("Discard");
      QKeyEvent event(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
      QApplication::sendEvent(input,&event);
    });
    rename->trigger();
    require(title==tabBar->tabText(tabBar->currentIndex()),"Escape keeps title");
    queueView->window()->activateWindow();
    for (int i=0;i<2;++i) {
      transfer::Job j;
      j.id=++nextJob;
      j.source=left->path()+"/sample.txt";
      j.operation="Copy";
      auto row=queueAdd(j,6,false);
      queueModel->item(row,0)->setData(j.id);
      records.insert(j.id,j);
      jobRows.insert(j.id,queueModel->index(row,0));
      queueStatus(row,"failed: test");
      queueView->selectionModel()->select(queueModel->index(row,0),
          QItemSelectionModel::Select|QItemSelectionModel::Rows);
    }
    const auto selected=selectedIds();
    require(selected.size()==2,"selected jobs");
    queueView->customContextMenuRequested(queueView->visualRect(jobRows.value(selected.first())).center());
    auto *queueMenu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
    require(queueMenu && selectedIds()==selected && queueMenu->actions().contains(retrySelected) &&
            queueMenu->actions().contains(removeSelected) && !queueMenu->actions().contains(cancelSelected),
            "failed job commands");
    queueMenu->close();
    removeSelected->trigger();
    qInfo("PASS file, tab and queue menus");
  };
  uiCmd["access-test"] = [&](const QStringList &args) {
    using syncTest::require;
    auto check=[](QWidget *w,QAccessible::Role role) {
      auto *i=QAccessible::queryAccessibleInterface(w);
      if (i) qInfo()<<"role"<<i->role()<<i->text(QAccessible::Name);
      syncTest::require(i && i->role()==role && !i->text(QAccessible::Name).isEmpty(),"accessible control");
      return i;
    };
    auto key=[](Qt::Key k) {
      auto *w=QApplication::focusWidget();
      if (!w) qInfo()<<"no focus"<<k<<QApplication::activeModalWidget();
      syncTest::require(w,"focus");
      for (auto t:{QEvent::KeyPress,QEvent::KeyRelease}) {
        QKeyEvent e(t,k,Qt::NoModifier);
        QApplication::sendEvent(w,&e);
      }
    };
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto font=qApp->font();
    font.setPointSize(18);
    qApp->setFont(font);
    auto palette=qApp->palette();
    palette.setColor(QPalette::Window,args.first()=="de"?Qt::black:Qt::white);
    palette.setColor(QPalette::WindowText,args.first()=="de"?Qt::white:Qt::black);
    qApp->setPalette(palette);
    engine::ConnectOptions site;
    site.host="example.invalid";
    site.user="test";
    site.port=22;
    require(saveSite("Keyboard",site),"profile");
    addLocalTab();
    left->navigate(root+"/left");
    right->navigate(root+"/right");
    window.activateWindow();
    left->view()->setFocus();
    QApplication::processEvents();
    check(left->view(),QAccessible::Table);
    auto *queue=check(queueView,QAccessible::Table)->tableInterface();
    require(queue && queueModel->insertRow(0),"job");
    queueModel->setData(queueModel->index(0,3),"45 %");
    queueModel->setData(queueModel->index(0,6),"failed: test");
    require(queue->cellAt(0,3)->text(QAccessible::Name)=="45 %" &&
            queue->cellAt(0,6)->text(QAccessible::Name)==FscText::tr("Failed: %1").arg("test"),"job state");
    queueModel->removeRow(0);
    auto *tabs=QAccessible::queryAccessibleInterface(tabBar);
    require(tabs && tabs->role()==QAccessible::PageTabList && tabs->childCount()>0,"tab list");
    auto *current=tabs->child(tabBar->currentIndex());
    if (current) qInfo()<<"tab"<<current->role()<<current->text(QAccessible::Name)
                        <<current->state().selected<<current->state().focused<<current->state().active;
    require(current && current->role()==QAccessible::PageTab &&
            (current->state().selected || current->state().focused || current->state().active) &&
            !current->text(QAccessible::Name).isEmpty(),"named current tab");
    require(left->view()->accessibleName()==(args.first()=="de"?"Linke Dateiliste":"Left file list"),"language");
    bool segment=false;
    for (auto *b:left->findChildren<QToolButton*>())
      if (b->isVisible() && b->accessibleName()==left->path()) {
        check(b,QAccessible::Button);
        segment=true;
      }
    require(segment,"path segment");
    QTimer::singleShot(20,&window,[&]{
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      require(d,"login dialog");
      auto *sites=d->findChild<QTreeWidget*>();
      check(sites,QAccessible::Tree);
      auto *password=d->findChild<QLineEdit*>("loginPassword");
      auto *secret=check(password,QAccessible::EditableText);
      const QSignalBlocker noEdit(password);
      password->setText("secret-marker");
      require(secret->state().passwordEdit && !secret->text(QAccessible::Value).contains("secret-marker"),"protected");
      password->clear();
      sites->setFocus();
      key(Qt::Key_End);
      require(sites->currentItem()->text(0)=="Keyboard","saved profile");
      check(d->findChild<QLineEdit*>("loginHost"),QAccessible::EditableText);
      key(Qt::Key_Return);
    });
    QTimer guard;
    QObject::connect(&guard,&QTimer::timeout,&window,[]{
      auto *dialog=QApplication::activeModalWidget();
      if (dialog) qWarning()<<"timeout"<<dialog->windowTitle()<<QApplication::focusWidget();
      if (auto *box=qobject_cast<QMessageBox*>(dialog)) qWarning()<<box->text();
      syncTest::require(false,"keyboard timeout");
    });
    guard.setSingleShot(true);
    guard.start(6000);
    auto result=showLoginDialog(&window);
    require(result.ok && result.o.host=="example.invalid","open saved profile");
    QApplication::processEvents();
    require(window.focusWidget()==left->view(),"login focus restored");
    // The offscreen plugin lacks a window manager to reactivate the parent.
    if (!QApplication::activeWindow()) window.activateWindow();
    QApplication::processEvents();
    key(Qt::Key_Tab);
    require(right->view()->hasFocus(),"switch pane");
    key(Qt::Key_Tab);
    require(left->view()->hasFocus(),"return pane");
    for (int i=0;i<3 && left->view()->currentIndex().row()!=1;++i) key(Qt::Key_Down);
    bool highlighted=false;
    for (auto *frame:window.findChildren<QFocusFrame*>())
      if (frame->widget()==left->view() && frame->isVisible()) highlighted=true;
    require(highlighted,"visible focus ring");
    key(Qt::Key_Return);
    require(left->path()==root+"/left/sub","enter folder");
    for (int i=0;i<3 && left->view()->currentIndex().row()!=1;++i) key(Qt::Key_Down);
    require(left->selectedItems()==QStringList{"sample.txt"},"source selected");
    bool copy=false,conflict=false;
    QTimer dialogs;
    QObject::connect(&dialogs,&QTimer::timeout,&window,[&]{
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      if (!d->isActiveWindow()) { d->activateWindow(); return; }
      if (!QApplication::focusWidget()) return;
      qInfo()<<"keyboard"<<d->windowTitle()<<QApplication::focusWidget();
      if (auto *skip=d->findChild<QPushButton*>("skipButton")) {
        dialogs.stop();
        for (int i=0;i<32 && !skip->hasFocus();++i) key(Qt::Key_Tab);
        require(skip->hasFocus(),"skip reachable");
        conflict=true;
        key(Qt::Key_Space);
      } else if (!copy) {
        copy=true;
        key(Qt::Key_Return);
      }
    });
    dialogs.start(10);
    key(Qt::Key_F5);
    QElapsedTimer timer;
    timer.start();
    while (!conflict && timer.elapsed()<3000) QApplication::processEvents();
    QApplication::processEvents();
    require(copy && conflict && window.focusWidget()==left->view(),"conflict and focus restored");
    require(!left->view()->accessibleDescription().isEmpty(),"selection status");
    qInfo("PASS keyboard and accessibility");
    testMenus();
  };
