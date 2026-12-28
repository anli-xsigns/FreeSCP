  uiCmd["space-test"] = [&](const QStringList & args) {
    using syncTest::require;
    QList<int> tabs;
    for (int i : {0,1}) {
      engine::ConnectOptions options;
      options.host = "127.0.0.1";
      options.port = qgetenv("TEST_PORTS").split(',').at(i).toInt();
      options.user = "test";
      options.password = qgetenv("TEST_PASS").split(',').at(i).toStdString();
      options.protocol = engine::Protocol::Sftp;
      require(connectWith(options), "connect test endpoint");
      tabs << tabBar->currentIndex();
      tabBar->setTabText(tabs.last(), "Same");
    }
    tabBar->setCurrentIndex(tabs[0]);
    left->navigate(qEnvironmentVariable("SYNC_ROOT")+"/a/right");
    auto wait = [&](int ms) { uiCmd.at("wait")({QString::number(ms)}); };
    auto value = [](FilePanel * pane) { return pane->findChild<QLabel *>("availableSpace")->text(); };
    auto expect = [&](QString text) {
      for (int i=0; i<40 && value(right)!=text; ++i) wait(100);
      qInfo() << "space" << right->path() << value(right);
      require(value(right)==text,"remote space");
    };
    right->navigate("/");
    expect("16.0 KiB free of 512.0 KiB");
    QStorageInfo disk(left->path());
    require(value(left).endsWith("free of "+u8(engine::formatSize(disk.bytesTotal()))),"local capacity");
    for (auto * pane : {left,right}) {
      const auto prior = gShowHidden;
      gShowHidden = false;
      pane->setFilter("|zero/;slow/;late/;absent/;denied/");
      pane->selectNames({"plain","alpha","empty",".."});
      auto * status = pane->findChild<QLabel *>("selectionSummary");
      qInfo() << pane->path() << status->text();
      require(status->text().startsWith("Files 2/3 · Folders 1/1 · 7 B + 1 unknown"),"mixed selection");
      require(!pane->hasDirSize("empty"),"no scan");
      auto measured=[&](QString name,qint64 bytes) {
        auto &scan=pane->history->analysis;
        scan.root=pane->path();
        auto &n=scan.entries[storage::child(scan.root,name)];
        n.folder=true;
        n.total=bytes;
        n.measured=QDateTime::currentDateTime();
        pane->updateUsage();
      };
      measured("empty",0);
      require(status->text().endsWith("7 B of 107 B"),"empty known");
      gShowHidden = true;
      pane->setFilter("|zero/;slow/;late/;absent/;denied/");
      pane->selectNames({"alpha",".folder","empty"});
      require(status->text().contains("Folders 2/2 · 2 B + 1 unknown"),"partial sum");
      measured(".folder",17);
      measured(".folder",17);
      require(status->text().contains("19 B of") && !status->text().contains("unknown"),"idempotent sum");
      pane->setFilter("alpha");
      pane->selectNames({"alpha"});
      require(status->text().startsWith("Files 1/1") && !pane->statusRightText().isEmpty(),"filtered counts");
      status->resize(30,status->height());
      require(status->toolTip()==pane->statusText(),"full tooltip");
      gShowHidden = prior;
      pane->setFilter({});
    }
    right->selectNames({"plain"});
    wait(700);
    right->refresh();
    expect("16.0 KiB free of 512.0 KiB");
    right->navigate("/late");
    wait(900);
    QElapsedTimer timer;
    timer.start();
    right->navigate("/zero");
    require(timer.elapsed()<1000,"nonblocking navigation");
    expect("0 B free of 512.0 KiB");
    wait(1900);
    require(value(right).startsWith("0 B free"),"late ignored");
    for (QString path : {"/denied","/absent","/slow"}) {
      right->navigate(path);
      wait(path=="/slow" ? 7200 : 1500);
      require(value(right)=="Not available","failure or timeout");
    }
  };
