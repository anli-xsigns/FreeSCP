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
  };
