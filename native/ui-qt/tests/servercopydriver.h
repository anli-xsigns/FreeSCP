  uiCmd["server-copy-test"] = [&](const QStringList &) {
    using syncTest::require;
    QList<int> tabs;
    for (int i : {0,1,2,0}) {
      engine::ConnectOptions options;
      options.host = "127.0.0.1";
      options.port = qgetenv("TEST_PORTS").split(',').at(i).toInt();
      options.user = "test";
      options.password = qgetenv("TEST_PASS").split(',').at(i).toStdString();
      options.protocol = i == 2 ? engine::Protocol::Ftp : engine::Protocol::Sftp;
      require(connectWith(options), "connect test endpoint");
      tabs << tabBar->currentIndex();
      tabBar->setTabText(tabs.last(), "Same");
    }
    auto copy = [&](int from, int to, const QStringList & names, QString dir, bool reject = false) {
      tabBar->setCurrentIndex(tabs[from]);
      right->onActivated();
      right->refresh();
      right->selectNames(names);
      require(right->selectedItems().size() == names.size(), "source selection");
      const auto prior = nextJob;
      QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        require(d && d->objectName() == "serverCopy", "confirmation");
        auto * list = d->findChild<QComboBox *>("targetServer");
        list->setCurrentIndex(list->findData(tabs[to]));
        require(list->currentText().contains("127.0.0.1:") && list->currentText().contains("#"), "endpoint identity");
        d->findChild<QLineEdit *>("targetDirectory")->setText(dir);
        if (dir != "/cancel") d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        if (reject) {
          require(d->isVisible(), "prevent overlap");
          d->reject();
        }
      });
      serverCopy();
      require(nextJob == prior + (reject ? 0 : names.size()), "one job per item");
    };
    auto drain = [&] { uiCmd.at("waitidle")({}); };
    copy(0, 1, {"data"}, "/cancel", true);
    copy(0, 3, {"data"}, "/", true);
    copy(0, 3, {"tree"}, "/tree/sub", true);
    pauseAll->trigger();
    copy(0, 1, {"data", "tree", "empty"}, "/received");
    copy(0, 2, {"data", "tree", "empty"}, "/received");
    copy(2, 0, {"ftp.bin"}, "/received");
    copy(0, 1, {"cancel"}, "/received");
    const auto stage = records[nextJob].staging->path();
    require(QFileInfo(stage).isDir() && !(QFileInfo(stage).permissions() & (QFile::ReadGroup | QFile::ReadOther)), "private staging");
    cancelJobs({nextJob});
    require(!QFileInfo::exists(stage), "cancel cleanup");
    tabBar->setCurrentIndex(tabs[3]);
    std::reverse(pendingTransfers.begin(), pendingTransfers.end());
    resumeAll->trigger();
    const auto running=nextJob;
    right->onActivated();
    explorer->setChecked(true);
    require(left->isHidden() && !right->isHidden() && right->treeVisible() && nextJob==running,"explorer during transfer");
    tabBar->setCurrentIndex(tabs[0]);
    const auto localPath=left->path();
    auto checkListing=[&] {
      auto *tree=right->findChild<QTreeView*>();
      require(tree && tree->currentIndex().data(Qt::UserRole+1).toString()==right->path() &&
              right->dirComboItems().first()==right->path() && left->path()==localPath,"explorer tree, tab and path");
    };
    checkListing();
    tabBar->setCurrentIndex(tabs[3]);
    checkListing();
    explorer->setChecked(false);
    drain();
    qInfo()<<"PASS Explorer tab changes and transfer continuity";
    for (quint64 id = 1; id <= 7; ++id) {
      qInfo() << "relay" << id << statusOf(id);
      require(statusOf(id) == "done" && !records[id].staging &&
              queueModel->item(rowOf(id),9)->text().contains("→"), "relay complete");
    }
    require(statusOf(8) == "cancelled", "cancel status");
    pauseAll->trigger();
    copy(2, 1, {"ftp.bin"}, "/received");
    records[nextJob].size = std::numeric_limits<qint64>::max();
    const auto full = records[nextJob].staging->path();
    resumeAll->trigger();
    drain();
    require(statusOf(nextJob).contains("insufficient local space") && !QFileInfo::exists(full), "capacity check");
    int prompts = 0;
    QTimer skip;
    QObject::connect(&skip, &QTimer::timeout, [&] {
      auto * prompt = QApplication::activeModalWidget();
      if (!prompt || prompt->objectName() != "overwrite") return;
      ++prompts;
      prompt->findChild<QPushButton *>("skipButton")->click();
    });
    skip.start(10);
    gConfirmOverwrite = true;
    copy(0, 1, {"existing"}, "/received");
    drain();
    skip.stop();
    require(prompts == 1 && statusOf(nextJob) == "skipped", "target conflict");
    copy(0, 1, {"drop"}, "/received");
    drain();
    require(statusOf(nextJob).startsWith("failed") && !records[nextJob].staging, "disconnected");
    qInfo() << "PASS conflict skip, insufficient space and connection loss";
    tabBar->setCurrentIndex(tabs[1]);
    right->navigate("/received");
    tabBar->setCurrentIndex(tabs[0]);
    left->navigate(qEnvironmentVariable("SYNC_ROOT"));
    auto drag = [&](FilePanel * panel, QStringList names, int target, QString mode) {
      const auto prior = nextJob;
      const auto oldOrder=tabSessions;
      const auto saved=tabBar->tabData(tabs[target]);
      auto * view = panel->view();
      panel->selectNames(names);
      require(panel->selectedItems().size() == names.size(), "tab selection");
      auto * port = view->viewport();
      const auto p = view->visualRect(view->currentIndex()).center();
      QMouseEvent press(QEvent::MouseButtonPress, QPointF(p), QPointF(port->mapToGlobal(p)),
                        Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(port, &press);
      bool triggered = false;
      panel->testDrag = [&] {
        triggered = true;
        require(tabBar->eligible(tabs[1]) && !tabBar->eligible(tabs[0]), "available tabs only");
        const auto pos = tabBar->tabRect(tabs[target]).center();
        QMimeData mime;
        mime.setData("application/x-winscp-files", "1");
        QDragEnterEvent enter(pos, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tabBar, &enter);
        QDragMoveEvent move(pos, Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tabBar, &move);
        require(move.isAccepted() == (target != 0), "hover target");
        if (target) {
          const auto hint=QToolTip::text();
          require(hint.contains("/received") && hint.contains("Copy") && hint.contains("127.0.0.1:") &&
            hint.contains("#"+QString::number(tabSessions[tabs[target]].sessionId)) &&
            !hint.contains("test@") && nextJob==prior,"visible safe drop preview");
        }
        if (mode.startsWith("hover")) {
          auto wait=[&](int ms){uiCmd.at("wait")({QString::number(ms)});};
          wait(410);
          QDragMoveEvent change(tabBar->tabRect(tabs[2]).center(),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
          QApplication::sendEvent(tabBar,&change);
          require(change.isAccepted(),"intermediate tab");
          wait(360);
          QApplication::sendEvent(tabBar,&move);
          wait(420);
          require(curTab==tabs[0] && nextJob==prior,"no early switch");
          wait(440);
          if (mode=="hoverOff") {require(curTab==tabs[0],"disabled");return;}
          require(curTab==tabs[1] && right->path()=="/received" && prior==nextJob,"hover switch");
          if (mode=="hoverEsc") return;
          auto *area=right->view()->viewport();
          int index=0;
          while (index<int(right->entries().size()) && u8(right->entries()[index].name)!="deep") ++index;
          require(index<int(right->entries().size()),"target folder visible");
          const QPoint where(5,right->view()->rowViewportPosition(index)+4);
          QDragEnterEvent folder(where,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
          QApplication::sendEvent(area,&folder);
          QDragMoveEvent over(where,Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
          QApplication::sendEvent(area,&over);
          require(over.isAccepted() && QToolTip::text().contains("/received/deep"),"subfolder preview");
          wait(810);
          require(right->contains("marker") && nextJob==prior,"folder activated");
          if (mode=="hoverLost") tabSessions[tabs[1]].lost=true;
          QDropEvent nested(QPointF(where),Qt::CopyAction,&mime,Qt::LeftButton,Qt::NoModifier);
          QApplication::sendEvent(area,&nested);
          require(nested.isAccepted()==(mode=="hoverOK"),"activated drop");
          tabSessions[tabs[1]].lost=false;
          return;
        }
        if (mode=="stale") tabBar->setTabData(tabs[target],QStringList{"/other"});
        QDropEvent drop(QPointF(pos), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tabBar, &drop);
        if (mode=="stale") {
          require(!drop.isAccepted(),"stale target");
          tabBar->setTabData(tabs[target],saved);
        }
      };
      const QPoint end = p + QPoint(35,0);
      QMouseEvent motion(QEvent::MouseMove, QPointF(end), QPointF(port->mapToGlobal(end)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(port, &motion);
      panel->testDrag = {};
      require(triggered, "file drag");
      bool dialog = false;
      require(curTab==tabs[0],"return to original tab");
      const bool confirmation=target && mode!="stale" && (!mode.startsWith("hover") || mode=="hoverOK");
      if (confirmation) QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        require(d && d->objectName() == "serverCopy", "drop confirmation");
        dialog = true;
        auto * list = d->findChild<QComboBox *>("targetServer");
        auto * path = d->findChild<QLineEdit *>("targetDirectory");
        require(list->count() == 1 && list->currentData() == tabs[1] && path->text() == (mode=="hoverOK"?"/received/deep":"/received"), "exact tab path");
        if (mode == "escape") {
          QKeyEvent key(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(d,&key);
        } else {
          if (mode == "lost") tabSessions[tabs[1]].lost = true;
          if (mode=="drift") tabBar->setTabData(tabs[target],QStringList{"/other"});
          if (mode!="hoverOK") path->setText("/other");
          d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
          tabSessions[tabs[1]].lost = false;
          if (mode=="drift") tabBar->setTabData(tabs[target],saved);
        }
      });
      QApplication::processEvents();
      for (int i=0;i<int(oldOrder.size());++i) require(oldOrder[i].identity==tabSessions[i].identity,"stable order");
      require(dialog == confirmation && nextJob == prior + ((mode == "ok" || mode=="hoverOK") ? names.size() : 0), "single drop");
      if (mode != "ok" && mode!="hoverOK") require(panel->selectedItems().size() == names.size(), "retain selection");
      drain();
    };
    drag(right, {"data"}, 0, "invalid");
    QSettings().setValue("drag/openTabs",false);
    drag(right,{"data"},1,"hoverOff");
    QSettings().setValue("drag/openTabs",true);
    drag(right,{"data"},1,"hoverEsc");
    drag(right,{"data"},1,"hoverLost");
    drag(right,{"data"},1,"hoverOK");
    qInfo()<<"PASS hover switch, threshold reset, loss, escape and nested target";
    drag(right, {"data"}, 1, "escape");
    drag(right, {"data"}, 1, "stale");
    drag(left, {"local.bin"}, 1, "drift");
    drag(left, {"local.bin"}, 1, "lost");
    drag(left, {"local.bin", "local-dir"}, 1, "ok");
    drag(right, {"data", "tree"}, 1, "ok");
    qInfo() << "PASS mouse selection, hover, drop, escape, loss and confirmed target";
    tabBar->setCurrentIndex(tabs[0]);
    const auto local = left->path();
    auto breadcrumb=[&](FilePanel *src,FilePanel *dst,QStringList names,QString path,bool moving,bool cancel) {
      const auto before=nextJob;
      auto *caption=dynamic_cast<PathCaption*>(dst->findChild<QStackedWidget*>());
      auto *bar=caption->currentWidget();
      caption->setFixedWidth(1800);
      QApplication::processEvents();
      auto *view=src->view();
      src->selectNames(names);
      view->scrollTo(view->currentIndex());
      auto *port=view->viewport();
      const auto point=view->visualRect(view->currentIndex()).center();
      QMouseEvent press(QEvent::MouseButtonPress,QPointF(point),QPointF(port->mapToGlobal(point)),
                        Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
      QApplication::sendEvent(port,&press);
      bool triggered=false;
      src->testDrag=[&]{
        triggered=true;
        QPoint pos(-1,-1);
        for (auto *button:bar->findChildren<QToolButton*>())
          if (button->isVisible() && button->accessibleName()==path)
            pos=button->geometry().topLeft()+QPoint(4,5);
        require(pos.x()>=0,"visible segment");
        QMimeData mime;
        mime.setData("application/x-winscp-files","1");
        const auto actions=Qt::CopyAction|Qt::MoveAction;
        QDragEnterEvent enter(QPoint(-1,-1),actions,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(bar,&enter);
        require(enter.isAccepted() && enter.dropAction()==Qt::IgnoreAction,"track entry outside segment");
        QDragMoveEvent restricted(pos,Qt::CopyAction,&mime,Qt::LeftButton,Qt::ShiftModifier);
        QApplication::sendEvent(bar,&restricted);
        require(!restricted.isAccepted(),"no move with a copy-only source");
        if (src==dst) {
          require(!caption->dropFolder(src->path(),moving,false),"reject same directory");
          require(!caption->dropFolder(QDir(src->path()).filePath(names.first()),moving,false),"reject self");
        }
        QDragMoveEvent arrow(pos+QPoint(0,-20),actions,&mime,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(bar,&arrow);
        require(!arrow.isAccepted(),"outside segment");
        for (bool shift:{false,true,false}) {
          QDragMoveEvent change(pos,actions,&mime,Qt::LeftButton,shift?Qt::ShiftModifier:Qt::NoModifier);
          QApplication::sendEvent(bar,&change);
          require(change.isAccepted() && change.dropAction()==(shift?Qt::MoveAction:Qt::CopyAction),"live modifier");
        }
        const auto expected=moving?Qt::MoveAction:Qt::CopyAction;
        const auto action=moving?Qt::ShiftModifier:Qt::NoModifier;
        QDragMoveEvent motion(pos,actions,&mime,Qt::LeftButton,action);
        QApplication::sendEvent(bar,&motion);
        require(motion.isAccepted() && motion.dropAction()==expected,"breadcrumb hover");
        QDropEvent drop(QPointF(pos),actions,&mime,Qt::LeftButton,action);
        QApplication::sendEvent(bar,&drop);
        require(drop.isAccepted() && drop.dropAction()==expected,"breadcrumb drop");
      };
      const auto end=point+QPoint(40,0);
      QMouseEvent motion(QEvent::MouseMove,QPointF(end),QPointF(port->mapToGlobal(end)),
                         Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
      QApplication::sendEvent(port,&motion);
      src->testDrag={};
      require(triggered,"breadcrumb drag");
      bool dialog=false;
      QTimer accept;
      QObject::connect(&accept,&QTimer::timeout,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!d) return;
        accept.stop();
        auto *folder=d->findChild<QLineEdit*>("targetDirectory");
        if (!folder) folder=d->findChild<QLineEdit*>();
        require(folder && folder->text()==path,"exact destination");
        dialog=true;
        d->findChild<QDialogButtonBox*>()->button(cancel?QDialogButtonBox::Cancel:QDialogButtonBox::Ok)->click();
      });
      accept.start(10);
      QApplication::processEvents();
      require(dialog && nextJob==before+(cancel?0:names.size()),"confirmed once");
      drain();
      caption->setMinimumWidth(0);
      caption->setMaximumWidth(QWIDGETSIZE_MAX);
    };
    require(left->navigate(local+"/local-dir"),"local child");
    breadcrumb(left,left,{"child"},local,true,true);
    breadcrumb(left,left,{"child"},local,false,false);
    require(left->navigate(local) && right->navigate("/same/sub"),"mixed pair");
    breadcrumb(left,right,{"local.bin","child"},"/",false,false);
    right->navigate("/");
    showPair();
    showPair();
    require(pairView && pairView->id(0) == tabSessions[tabs[0]].sessionId &&
            pairView->id(1) == tabSessions[tabs[1]].sessionId, "independent endpoints");
    auto * a = pairView->panel(0);
    auto * b = pairView->panel(1);
    a->navigate("/same");
    b->navigate("/same");
    require(a->entryNamed("alpha") && !a->entryNamed("beta") &&
            b->entryNamed("beta") && !b->entryNamed("alpha"), "independent contents");
    b->selectNames({"beta"});
    right->onActivated();
    explorer->setChecked(true);
    require(a->isVisible() && b->isVisible() && !left->isVisible() &&
            a->path()=="/same" && b->selectedItems().contains("beta"),"independent server pair");
    explorer->setChecked(false);
    a->navigate("/same/sub");
    a->goBack();
    require(a->path() == "/same", "back");
    a->goForward();
    require(a->path() == "/same/sub" && b->path() == "/same" && b->selectedItems().contains("beta"), "forward");
    a->goBack();
    a->refresh();
    const auto first = pairView->id(0), second = pairView->id(1);
    tabBar->setCurrentIndex(tabs[2]);
    tabBar->moveTab(tabs[1], tabs[0]);
    tabBar->setTabText(tabs[0], "Renamed");
    tabBar->setCurrentIndex(sessionTab(first));
    require(pairView->id(0) == first && pairView->id(1) == second && a->path() == "/same" &&
            b->path() == "/same" && a->entryNamed("alpha"), "retain pair across tab changes");
    auto relayPair = [&](int i, QString name) {
      auto * src = pairView->panel(i);
      auto * dst = pairView->panel(1-i);
      src->selectNames({name});
      pairView->activateWindow();
      src->view()->setFocus();
      QApplication::processEvents();
      const auto prior = nextJob;
      QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        require(d && d->objectName() == "serverCopy", "pair confirmation");
        auto * endpoints = d->findChild<QComboBox *>("targetServer");
        require(endpoints->currentData().toInt() == sessionTab(pairView->id(1-i)) &&
                d->findChild<QLineEdit *>("targetDirectory")->text() == dst->path(), "pair direction");
        d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
      });
      if (i == 0) {
        QKeyEvent f5(QEvent::KeyPress, Qt::Key_F5, Qt::NoModifier);
        QApplication::sendEvent(src->view(), &f5);
      } else dst->onDropFiles(src, {name});
      require(nextJob == prior + 1, "pair job count");
      drain();
      require(statusOf(nextJob) == "done", "pair result");
      dst->refresh();
      require(dst->entryNamed(name), "pair target bytes");
    };
    b->navigate("/same/sub");
    breadcrumb(a,b,{"crumb"},"/same",true,false);
    b->navigate("/same");
    a->refresh();
    require(!a->entryNamed("crumb") && b->entryNamed("crumb"),"verified move");
    qInfo("PASS breadcrumb copy, cancel, mixed multi-selection and server move");
    relayPair(0, "alpha");
    relayPair(1, "beta");
    const int secondTab = sessionTab(second);
    tabSessions[secondTab].lost = true;
    b->refresh();
    a->navigate("/same/sub");
    require(a->path() == "/same/sub" && pairView->id(1) == second, "loss isolation");
    tabSessions[secondTab].lost = false;
    closeTab(secondTab);
    QApplication::processEvents();
    require(sessionTab(second) < 0 && pairView->id(1) == second, "closed endpoint not replaced");
    a->goBack();
    require(a->entryNamed("alpha"), "remaining side after close");
    pairView->close();
    QApplication::processEvents();
    require(left->path() == local && !left->isRemote() && visibleSession() == first, "return to local view");
    qInfo() << "PASS independent navigation, F5, drag, tab changes, loss and local view";
    qInfo() << "PASS server copies, identities, rejection, reorder, cancellation and cleanup";
  };
