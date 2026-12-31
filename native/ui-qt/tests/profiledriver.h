  uiCmd["profile-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    const auto preset = QStringLiteral("f11347a7-68b1-4672-a61b-eb795564ac17");
    QSettings s;
    auto id = [&](QString name) { return s.value("sites/" + name + "/siteId").toString(); };
    auto choose = [&](QString site, QString key) {
      QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto * list = d->findChild<QComboBox *>("profileDefault");
        list->setCurrentIndex(key.isEmpty() ? 0 : list->findData(key));
        require(list->currentIndex() >= 0, "profile option");
        if (key == "custom") {
          QTimer::singleShot(0, &window, [] {
            auto * editor = qobject_cast<QDialog *>(QApplication::activeModalWidget());
            editor->findChild<QSpinBox *>("jobSpeed")->setValue(83);
            editor->accept();
          });
          d->findChild<QPushButton *>("editCustom")->click();
        }
        d->accept();
      });
      editProfileTransfers(&window, site);
    };
    const auto global = engine::transferSettings().speedLimitKB;
    if (args.first() == "create") {
      engine::ConnectOptions o;
      o.host = "127.0.0.1";
      o.user = "test";
      o.port = qEnvironmentVariableIntValue("SYNC_PORT");
      o.password = qgetenv("SYNC_PASSWORD").toStdString();
      require(saveSite("First", o) && saveSite("Second", o), "save profiles");
      auto x = engine::transferSettings();
      x.speedLimitKB = 72;
      require(saveTransferPresets({{preset, {"Limited", x}}}), "save template");
      require(profileTransfers(id("Second")).speedLimitKB == global, "legacy default");
      choose(id("First"), preset);
      choose(id("Second"), "custom");
      const auto first = id("First");
      require(renameSite("First", "Moved") && first == id("Moved"), "rename");
      s.setValue("sites/Moved/folder", "Other");
      qInfo() << "PASS profile assignment, rename and folder change";
      return;
    }
    const auto a = id("Moved"), b = id("Second");
    require(a != b && profileTransfers(a).speedLimitKB == 72 && profileTransfers(b).speedLimitKB == 83,
            "restart with distinct settings");
    pauseAll->trigger();
    for (QString name : {"Moved", "Second"}) {
      engine::ConnectOptions o;
      require(loadSite(name, o), "load profile");
      o.password = qgetenv("SYNC_PASSWORD").toStdString();
      require(connectWith(o) && transferSite() == id(name), "connect matching session");
      left->navigate(root + "/out");
      right->onDropExternal(right, {root + "/up" + name});
      left->onDropFiles(right, {"down" + name});
    }
    require(pendingTransfers.size() == 4, "four drops");
    auto selection = [&](int action) {
      engine::TransferSettings selected;
      QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto * list = d->findChild<QComboBox *>("transferPreset");
        require(d->findChild<QLabel *>("effectiveSettings")->text().contains(action ? "72" : "83"), "summary");
        if (!action) list->setCurrentIndex(0);
        else {
          QTimer::singleShot(0, &window, [&] {
            auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            require(box && box->text().contains("Moved") && box->text().contains("Second") &&
                    box->text().contains("global"), "affected sites and fallback");
            box->button(action == 1 ? QMessageBox::Cancel : QMessageBox::Yes)->click();
          });
          d->findChild<QPushButton *>("deletePreset")->click();
        }
        d->accept();
      });
      require(!showCopyDialog("Copy",left,right,{"example"},root,selected,false).isEmpty(), "confirmed choice");
      return selected.speedLimitKB;
    };
    require(selection(0) == global && profileTransfers(b).speedLimitKB == 83, "override");
    engine::ConnectOptions before, after;
    require(loadSite("Second", before), "before reset");
    choose(b, {});
    require(loadSite("Second", after) && before.password == after.password && before.user == after.user &&
            profileTransfers(b).speedLimitKB == global && profileTransfers(a).speedLimitKB == 72, "reset");
    choose(b, preset);
    require(selection(1) == 72 && profileTransfers(a).speedLimitKB == 72 &&
            profileTransfers(b).speedLimitKB == 72, "cancel deletion");
    require(selection(2) == global && !s.contains("transferProfiles/" + a + "/selection") &&
            !s.contains("transferProfiles/" + b + "/selection"), "no dangling references");
    for (int i = 0; i < 4; ++i) {
      const auto job = records.value(pendingTransfers[i]);
      require(job.site == (i < 2 ? a : b) && job.settings.speedLimitKB == (i < 2 ? 72 : 83), "snapshot");
    }
    resumeAll->trigger();
    uiCmd.at("waitidle")({});
    qInfo() << "PASS same-host SFTP, queue snapshots, override, reset and deletion";
  };
