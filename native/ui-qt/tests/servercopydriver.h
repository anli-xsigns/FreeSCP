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
    drain();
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
        QDropEvent drop(QPointF(pos), Qt::CopyAction, &mime, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(tabBar, &drop);
      };
      const QPoint end = p + QPoint(35,0);
      QMouseEvent motion(QEvent::MouseMove, QPointF(end), QPointF(port->mapToGlobal(end)),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(port, &motion);
      panel->testDrag = {};
      require(triggered, "file drag");
      bool dialog = false;
      if (target) QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        require(d && d->objectName() == "serverCopy", "drop confirmation");
        dialog = true;
        auto * list = d->findChild<QComboBox *>("targetServer");
        auto * path = d->findChild<QLineEdit *>("targetDirectory");
        require(list->count() == 1 && list->currentData() == tabs[1] && path->text() == "/received", "exact tab path");
        if (mode == "escape") {
          QKeyEvent key(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(d,&key);
        } else {
          if (mode == "lost") tabSessions[tabs[1]].lost = true;
          path->setText("/other");
          d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
          tabSessions[tabs[1]].lost = false;
        }
      });
      QApplication::processEvents();
      require(dialog == bool(target) && nextJob == prior + (mode == "ok" ? names.size() : 0), "single drop");
      if (mode != "ok") require(panel->selectedItems().size() == names.size(), "retain selection");
      drain();
    };
    drag(right, {"data"}, 0, "invalid");
    drag(right, {"data"}, 1, "escape");
    drag(left, {"local.bin"}, 1, "lost");
    drag(left, {"local.bin", "local-dir"}, 1, "ok");
    drag(right, {"data", "tree"}, 1, "ok");
    qInfo() << "PASS mouse selection, hover, drop, escape, loss and confirmed target";
    qInfo() << "PASS server copies, identities, rejection, reorder, cancellation and cleanup";
  };
