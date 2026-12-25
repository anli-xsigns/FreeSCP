// Test commands registered inside main, with the same controls as the production queue.
  uiCmd["recover-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto phase = args.first(), root = qEnvironmentVariable("SYNC_ROOT");
    auto status = [&](int row) { return queueModel->item(row, 6)->text(); };
    auto choose = [&](int r) { queueView->selectRow(r); };
    auto wait = [&] {
      QElapsedTimer elapsed;
      elapsed.start();
      while (gTransferRunning.load() && elapsed.elapsed() < 15000) {
        QEventLoop loop;
        QTimer::singleShot(20, &loop, &QEventLoop::quit);
        loop.exec();
      }
      require(!gTransferRunning.load(), "restored transfer completed");
    };
    require(!engine::remoteConnected() && !gTransferRunning.load(), "offline startup");
    if (phase == "corrupt") {
      require(!queueError.isEmpty() && !queueModel->rowCount(), "corruption rejected");
    } else if (phase == "empty") {
      require(!queueModel->rowCount(), "no completed or removed rows");
    } else if (phase == "save") {
      pauseAll->trigger();
      for (const QString name : {"one", "two", "three", "four", "five"})
        submit({root + "/" + name}, root + "/out", false, false, false);
      choose(0);
      pauseSelected->trigger();
      choose(4);
      cancelSelected->trigger();
      choose(3);
      removeSelected->trigger();
      choose(1);
      high->trigger();
      require(queueModel->item(0, 1)->text() == "two", "saved order");
      records[pendingTransfers.first()].retries = 2;
      saveQueue();
      QSaveFile unfinished(queueDirectory + "/queue-v1.json");
      require(unfinished.open(QIODevice::WriteOnly) && unfinished.write("incomplete") > 0, "unfinished save");
      unfinished.cancelWriting();
    } else if (phase == "local") {
      require(queueModel->rowCount() == 3 && queueModel->item(0, 10)->text() == FscText::tr("High") &&
              status(1).contains("paused") && status(0).contains("2/3"), "restart state");
      choose(2);
      removeSelected->trigger();
      resumeAll->trigger();
      wait();
      require(status(0) == "done" && status(1).contains("paused"), "individual hold");
      choose(1);
      resumeSelected->trigger();
      wait();
      require(status(1).contains("changed"), "source changed while offline");
    } else {
      engine::ConnectOptions o;
      o.host = "127.0.0.1";
      o.port = qEnvironmentVariableIntValue("TEST_PORT");
      o.user = "Fixture";
      o.password = "do-not-store";
      o.remoteDir = "/";
      if (phase == "kill") {
        require(saveSite("Original", o) && loadSite("Original", o), "save profile");
        o.password = "do-not-store";
        require(connectWith(o), "connect original");
        auto settings = engine::transferSettings();
        settings.speedLimitKB = 512;
        settings.resume = 0;
        engine::setTransferSettings(settings);
        QSettings().sync();
        submit({root + "/payload"}, "/", false, true, false);
        QEventLoop loop;
        QTimer::singleShot(16000, &loop, &QEventLoop::quit);
        loop.exec();
        require(false, "expected process termination");
      }
      require(queueModel->rowCount() == 1 && status(0).contains("interrupted"), "interrupted job");
      const auto job = records.value(pendingTransfers.first());
      require(job.settings.speedLimitKB == 512 && !job.site.isEmpty(), "settings and profile");
      o.siteId = job.site.toStdString();
      if (phase == "replace") o.siteId = "replacement";
      QSettings().remove("sites/Original");
      const QString name = phase == "replace" ? "Original" : "Renamed";
      QSettings().setValue("sites/" + name + "/siteId", u8(o.siteId));
      require(saveSite(name, o) && loadSite(name, o), "load profile");
      o.password = "do-not-store";
      require(connectWith(o), "connect after restart");
      int assignments = 0, partials = 0, conflicts = 0;
      QTimer dialog;
      QObject::connect(&dialog, &QTimer::timeout, [&] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box) return;
        if (box->text().startsWith("Use ")) {
          ++assignments;
          box->button(QMessageBox::No)->click();
        } else if (box->text().startsWith("Restart from")) {
          ++partials;
          box->button(QMessageBox::Yes)->click();
        } else if (box->text().startsWith("Already exists")) {
          ++conflicts;
          box->button(QMessageBox::Cancel)->click();
        }
      });
      dialog.start(20);
      resumeAll->trigger();
      wait();
      if (phase == "replace") {
        require(assignments == 1 && !partials && !conflicts, "reject replacement");
        choose(0);
        removeSelected->trigger();
      } else if (phase == "conflict") require(!assignments && conflicts == 1, "target rechecked");
      else require(!assignments && partials == 1 && status(0) == "done", "safe restart");
    }
    qInfo() << "PASS recovery" << phase;
  };
