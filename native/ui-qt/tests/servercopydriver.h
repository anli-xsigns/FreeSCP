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
    qInfo() << "PASS server copies, identities, rejection, reorder, cancellation and cleanup";
  };
