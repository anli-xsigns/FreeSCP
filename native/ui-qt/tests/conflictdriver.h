  uiCmd["conflict-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host = "127.0.0.1";
    o.user = "test";
    o.password = qgetenv("SYNC_PASSWORD").toStdString();
    o.port = qEnvironmentVariableIntValue("SYNC_PORT");
    require(connectWith(o), "conflict SFTP");
    gConfirmOverwrite = true;
    auto wait = [&] { uiCmd.at("waitidle")({}); };
    int prompts = 0;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, [&] {
      auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      if (!d || d->objectName() != "overwrite") return;
      ++prompts;
      QString text;
      for (auto * l : d->findChildren<QLabel *>()) text += l->text() + "\n";
      require(text.contains("Source") && text.contains("Destination") && text.contains("Local") &&
              text.contains("Modified (local)") && text.contains("identical") && text.contains(root), "comparison fields");
      auto * overwrite = d->findChild<QPushButton *>("overwriteButton");
      auto * skip = d->findChild<QPushButton *>("skipButton");
      if (prompts == 1 || prompts == 2) {
        require(text.contains("Conflict 1 of 2") && text.contains("larger") && text.contains("newer"), "first conflict");
        if (prompts == 1) {
          QFile f(root + "/out/a");
          require(f.open(QIODevice::Append) && f.write("changed") == 7, "target changed");
          f.close();
        } else require(text.contains("updated information") && text.contains("10 bytes"), "rechecked target");
        overwrite->click();
      } else if (prompts == 3) {
        require(text.contains("Conflict 2 of 2"), "second conflict");
        skip->click();
      } else if (prompts == 4 || prompts == 5) {
        require(!overwrite->isEnabled() && text.contains("Folder"), "file versus folder");
        if (prompts == 4) d->close();
        else {
          QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
          QApplication::sendEvent(d, &escape);
        }
      } else {
        require(text.contains("test@127.0.0.1") && text.contains("2026-03-30 14:15:00") &&
                (prompts == 7 || text.contains("2026-03-28 13:15:00")), "connection and DST comparison");
        if (prompts == 6) {
          QFile remote(root + "/right/up");
          require(remote.open(QIODevice::Append) && remote.write("changed") == 7, "update remote");
          remote.close();
        }
        if (prompts == 7) require(text.contains("updated information"), "remote target refreshed");
        require(prompts <= 8, "no repeated completed files");
        overwrite->click();
      }
    });
    timer.start(20);
    submit({root + "/a", root + "/b"}, root + "/out", false, false, true);
    wait();
    submit({root + "/file", root + "/dir"}, root + "/out", false, false, false);
    wait();
    submit({root + "/up"}, "/", false, true, false);
    wait();
    submit({"/down"}, root + "/out", true, false, false);
    wait();
    timer.stop();
    require(prompts == 8, "all conflict cases");
    int row = 0;
    for (auto expected : {"done", "skipped", "cancelled", "cancelled", "done", "done"})
      require(queueModel->item(row++, 6)->text() == expected, "per-job decisions");
    auto settings = engine::transferSettings();
    settings.newerOnly = true;
    engine::setTransferSettings(settings);
    gConfirmOverwrite = false;
    submit({root + "/ambiguous"}, root + "/out", false, false, false);
    wait();
    require(queueModel->item(6, 6)->text().startsWith("failed: cannot verify"), "ambiguous clock protected");
    qInfo("PASS comparison, refresh, move, skip, both type conflicts, Escape, upload and download");
  };
