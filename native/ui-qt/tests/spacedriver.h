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
