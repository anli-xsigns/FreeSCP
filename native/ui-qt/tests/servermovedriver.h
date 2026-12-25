  uiCmd["server-move-test"] = [&](const QStringList & args) {
    using syncTest::require;
    QList<int> tabs;
    for (int i : {0,1}) {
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
    auto move = [&](int from, QString name, QString expected, bool cancel = false) {
      tabBar->setCurrentIndex(tabs[from]);
      right->onActivated();
      right->refresh();
      right->selectNames({name});
      require(right->selectedItems().contains(name), "move source");
      const auto prior = nextJob;
      QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        require(d && d->windowTitle().startsWith("Move"), "move confirmation");
        QString text;
        for (auto * label : d->findChildren<QLabel *>()) text += label->text();
        require(text.contains("Delete originals"), "removal warning");
        d->findChild<QLineEdit *>("targetDirectory")->setText("/out");
        if (cancel) d->reject();
        else d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
      });
      serverMove();
      require(nextJob == prior + (cancel ? 0 : 1), "confirmed move");
      if (cancel) return;
      if (name == "abort") { cancelJobs({nextJob}); resumeAll->trigger(); }
      uiCmd.at("waitidle")({});
      qInfo() << "move" << name << statusOf(nextJob);
      require(statusOf(nextJob).startsWith(expected), "server move result");
    };
    if (args.first() == "first") {
      move(0, "cancel", {}, true);
      pauseAll->trigger();
      move(0, "abort", "cancelled");
      QTimer skip;
      QObject::connect(&skip, &QTimer::timeout, [&] {
        auto * dialog = QApplication::activeModalWidget();
        if (dialog && dialog->objectName() == "overwrite") dialog->findChild<QPushButton *>("skipButton")->click();
      });
      skip.start(5);
      move(0, "skip", "skipped");
      skip.stop();
      move(0, "forward", "done");
      move(1, "reverse", "done");
      move(0, "tree", "done");
      move(0, "changed", "partial");
      move(0, "corrupt", "partial");
      move(0, "blocked", "partial");
      move(0, "offline", "partial");
      require(moves.pending() == 4, "pending moves");
    } else {
      require(moves.pending() == 4 && !nextJob, "no automatic removal");
      move(0, "blocked", {}, true);
      move(0, "blocked", "done");
      require(moves.pending() == 3, "verified retry only");
    }
    qInfo() << "PASS verified moves" << args;
  };
