// Runs only in test_sync_ui with isolated settings and loopback credentials.
  uiCmd["limits-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    const auto ports = qEnvironmentVariable("TEST_PORTS").split(',');
    Endpoint a{"LOCALHOST.", "first", 0};
    Endpoint b{"localhost", "second", 22};
    require(transfer::serverKey(a) == transfer::serverKey(b), "normalized effective port");
    b.protocol = engine::Protocol::Scp;
    require(transfer::serverKey(a) != transfer::serverKey(b), "different protocol");
    a.host = "127.0.0.1";
    a.port = ports.first().toInt();
    const auto server = transfer::serverKey(a);
    if (args.first() == "set") {
      require(!gLimits.save(0, server, 1) && !gLimits.save(10, server, 1) &&
              !gLimits.save(2, server, -1) && !gLimits.save(2, server, 10), "limits range");
      require(gLimits.save(3, server, 1), "store limits");
    } else if (args.first() == "reset") {
      require(gLimits.global == 2 && !gLimits.perServer(server), "reset persists");
    } else {
      require(gLimits.global == 3 && gLimits.perServer(server) == 1, "loaded limits");
      auto configure = [&](int global, int local) {
        QTimer::singleShot(0, [&] {
          auto * dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
          require(dialog, "limit dialog");
          dialog->findChild<QSpinBox *>("globalLimit")->setValue(global);
          dialog->findChild<QSpinBox *>("serverLimit")->setValue(local);
          dialog->accept();
        });
        limitsButton->click();
      };
      auto state = [&](int row) { return queueModel->item(row, 6)->text(); };
      auto until = [&](auto predicate) {
        QElapsedTimer timer;
        timer.start();
        while (!predicate() && timer.elapsed() < 22000) {
          QEventLoop loop;
          QTimer::singleShot(20, &loop, &QEventLoop::quit);
          loop.exec();
        }
        require(predicate(), "slot timeout");
      };
      auto throttled = engine::transferSettings();
      throttled.resume = 2;
      throttled.speedLimitKB = 256;
      engine::setTransferSettings(throttled);
      pauseAll->trigger();
      for (const QString user : {"a1", "a2", "b"}) {
        engine::ConnectOptions o;
        o.host = a.host;
        o.port = ports.at(user == "b").toInt();
        o.user = user.toStdString();
        o.password = "test-" + o.user;
        o.remoteDir = "/";
        require(saveSite(user, o) && loadSite(user, o), "profile");
        o.password = "test-" + o.user;
        require(connectWith(o), "loopback login");
        if (user != "b") submit({root + "/" + user}, "/", false, true, false);
        else submit({root + "/b1", root + "/b2", root + "/b3"}, "/", false, true, false);
      }
      const int serverB = tabBar->currentIndex();
      resumeAll->trigger();
      require(state(0) == "active" && state(1) == "waiting" && state(2) == "active" &&
              state(3) == "active" && state(4) == "waiting", "global three and server one");
      until([&] { return QFileInfo(root + "/B/b2").size() > 65536 && QFileInfo(root + "/A/a1").size() > 65536; });
      configure(2, 0);
      require(running.size() == 3, "no interruption on reduction");
      require(queueModel->item(2, 1)->text() == "b1", "pause correct file");
      queueView->selectRow(2);
      pauseSelected->trigger();
      until([&] { return state(2) == "paused"; });
      require(state(4) == "waiting", "lowered global limit");
      configure(3, 0);
      require(state(4) == "active", "raise starts next");
      resumeSelected->trigger();
      require(state(2) == "waiting" && parked.size() == 1, "resume respects occupied slots");
      until([&] { return !gTransferRunning.load(); });
      for (int i = 0; i < 5; ++i) require(state(i) == "done", "all completed");
      tabBar->setCurrentIndex(serverB - 1);
      configure(2, 0);
      require(!gLimits.perServer(server), "remove server limit");
    }
    QSettings().sync();
    qInfo() << "PASS limits" << args.first();
  };
