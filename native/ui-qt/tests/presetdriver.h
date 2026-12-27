  uiCmd["preset-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    const auto target = root + "/out";
    const auto original = engine::transferSettings();
    auto prompt = [&](const QString & name) {
      QTimer::singleShot(0, &window, [name] {
        auto * entry = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        syncTest::require(entry, "preset name dialog");
        entry->setTextValue(name);
        entry->accept();
      });
    };
    auto change = [&](QString mask, int speed) {
      QTimer::singleShot(0, &window, [mask, speed] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        syncTest::require(d && d->findChild<QLineEdit *>("fileMask"), "preset settings dialog");
        d->findChild<QLineEdit *>("fileMask")->setText(mask);
        d->findChild<QSpinBox *>("jobSpeed")->setValue(speed);
        d->findChild<QCheckBox *>("verifyContent")->setChecked(true);
        d->findChild<QCheckBox *>("preserveTime")->setChecked(false);
        d->findChild<QComboBox *>("resume")->setCurrentIndex(2);
        d->findChild<QRadioButton *>("autoMode")->setChecked(true);
        d->findChild<QLineEdit *>("textMask")->setText("*.txt");
        d->accept();
      });
    };
    auto dialog = [&](QString mode, QString name, QString mask, int speed) {
      engine::TransferSettings selected;
      QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto * list = d->findChild<QComboBox *>("transferPreset");
        require(list && list->currentIndex() == 0, "global default");
        if (mode == "create") {
          QTimer::singleShot(0, &window, [&, name] {
            auto * input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
            require(input, "new preset");
            input->setTextValue(name);
            input->accept();
            change(mask, speed);
          });
          d->findChild<QPushButton *>("newPreset")->click();
        } else {
          list->setCurrentIndex(list->findText(name));
          require(list->currentIndex() > 0, "saved preset");
          if (mode == "rename" || mode == "cancel") {
            prompt(mask);
            d->findChild<QPushButton *>("renamePreset")->click();
          } else if (mode == "edit" || mode == "once") {
            change(mask, speed);
            d->findChild<QPushButton *>(mode == "edit" ? "editPreset" : "adjustOnce")->click();
          } else if (mode == "delete") {
            QTimer::singleShot(0, &window, [] {
              auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
              syncTest::require(box, "delete confirmation");
              box->button(QMessageBox::Yes)->click();
            });
            d->findChild<QPushButton *>("deletePreset")->click();
          }
        }
        if (speed) require(d->findChild<QLabel *>("effectiveSettings")->text().contains(QString::number(speed)), "effective limit");
        if (mode == "cancel") d->reject(); else d->accept();
      });
      const auto path = showCopyDialog(mode == "once" ? "Move" : "Copy", 2, target, selected);
      require(path == (mode == "cancel" ? QString() : target), "copy choices");
      return selected;
    };
    if (args.first() == "create") {
      dialog("create", "Text", "*.txt", 50);
      dialog("create", "Second", "*.bin", 64);
      dialog("rename", "Second", "Data", 0);
      dialog("cancel", "Text", "Lost", 0);
      const auto presets = loadTransferPresets();
      require(presets.size() == 2 && !presetNameError(presets, " text ").isEmpty() &&
              !presetNameError(presets, " ").isEmpty(), "blank and duplicate rejected");
      auto invalid = original;
      invalid.fileMask = "* | * | *";
      QString error;
      require(!validateTransferSettings(invalid, &error) && !error.isEmpty(), "invalid file mask");
    } else {
      auto text = dialog("select", "Text", {}, 50);
      require(text.fileMask == "*.txt" && text.mode == 2 && text.textMask == "*.txt" &&
              !text.preserveTime && text.resume == 2 && text.speedLimitKB == 50, "all persisted values");
      auto data = dialog("once", "Data", "*.bin", 74);
      require(data.speedLimitKB == 74 && dialog("select", "Data", {}, 64).speedLimitKB == 64 &&
              engine::transferSettings().speedLimitKB == original.speedLimitKB, "isolated adjustment");
      pauseAll->trigger();
      submit({root + "/one.txt", root + "/one.bin"}, target, false, false, false, false, 0, &text);
      submit({root + "/two.bin", root + "/two.txt"}, target, false, false, true, false, 0, &data);
      dialog("edit", "Text", "*.other", 37);
      dialog("delete", "Data", {}, 0);
      require(loadTransferPresets().size() == 1 && records[pendingTransfers.first()].settings.verifyContent && records[pendingTransfers.first()].settings.fileMask == "*.txt" &&
              records[pendingTransfers.last()].settings.speedLimitKB == 74, "frozen queue");
      resumeAll->trigger();
      uiCmd.at("waitidle")({});
      int row = 0;
      for (auto expected : {"done", "skipped", "done", "skipped"})
        require(queueModel->item(row++, 6)->text() == expected, "applied masks");
    }
    qInfo() << "PASS preset" << args;
  };
