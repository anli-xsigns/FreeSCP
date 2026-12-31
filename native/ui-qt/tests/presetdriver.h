  uiCmd["mask-editor-test"]=[&](const QStringList &){
    using syncTest::require;
    const QString sample="*.txt; *.md | intern.txt; Archiv/";
    std::vector<engine::DirEntry> files;
    for (auto name:{"one.txt","two.md","intern.txt","third.log","Archiv","folder"}) {
      engine::DirEntry f;
      f.name=name;f.isDir=files.size()>=4;
      files.push_back(f);
    }
    auto matches=[&](QString mask,bool colors){
      std::vector<bool> hits;
      if (colors) {
        for (auto i:engine::firstMatchingMasks({mask.toStdString()},"/test",files)) hits.push_back(i==0);
      } else require(engine::matchFileMask(mask.toStdString(),files,hits),"match mask");
      return hits;
    };
    auto exercise=[&](bool colors) {
      auto *parent=QApplication::activeModalWidget();
      const auto name=colors?QStringLiteral("colorMask"):QStringLiteral("fileMask");
      auto *field=parent->findChild<QLineEdit*>(name);
      auto *button=parent->findChild<QPushButton*>(name+"Edit");
      require(field && button,"edit button");
      const auto expected=matches(sample,colors);
      require(expected[0] && expected[1] && !expected[2] && !expected[3] && !expected[4],"fixture");
      auto open=[&](int step) {
        QTimer::singleShot(0,parent,[&,step]{
          auto *editor=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          if (auto *msg=qobject_cast<QMessageBox*>(editor)) {
            require(step==3 && !msg->text().isEmpty(),"unexpected parse failure");
            msg->accept();
            return;
          }
          require(editor && editor->objectName()=="maskEditor" && step!=3,"four lists");
          auto *in=editor->findChild<QPlainTextEdit*>("includeFiles");
          auto *out=editor->findChild<QPlainTextEdit*>("excludeFiles");
          auto *omit=editor->findChild<QPlainTextEdit*>("excludeDirectories");
          auto *dirs=editor->findChild<QPlainTextEdit*>("includeDirectories");
          auto *ok=editor->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
          require(in && out && omit && dirs,"fields");
          if (step==0) {
            require(in->toPlainText().isEmpty() && omit->toPlainText().isEmpty(),"empty mask");
            in->setPlainText("*.txt\n*.md");
            out->setPlainText("intern.txt");
            omit->setPlainText("Archiv");
          } else {
            require(in->toPlainText()=="*.txt\n*.md" && out->toPlainText()=="intern.txt" &&
                    omit->toPlainText()=="Archiv","decomposed");
          }
          if (step==2) {
            in->setPlainText("bad/");
            require(!ok->isEnabled(),"lossy change");
            editor->reject();
          } else {
            require(ok->isEnabled(),"valid mask");
            ok->click();
          }
        });
        button->click();
      };
      field->clear();
      open(0);
      require(matches(field->text(),colors)==expected,"composed");
      open(1);
      require(matches(field->text(),colors)==expected,"reopened");
      field->setText(sample);field->textEdited(sample);
      open(2);
      require(field->text()==sample,"cancel");
      field->setText("* | * | *");open(3);
      require(field->text()=="* | * | *","invalid unchanged");
      field->setText(sample);field->textEdited(sample);
      parent->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    };
    engine::TransferSettings settings;
    QTimer::singleShot(0,&window,[&]{exercise(false);});
    require(showTransferSettingsDialog(&window,settings) && settings.fileMask==sample.toStdString(),"transfer accepted");
    fileColors::Rules rules{{"*.log",1}};
    QTimer::singleShot(0,&window,[&]{exercise(true);});
    fileColors::edit(&window,rules);
    require(rules[0].mask==sample,"color accepted");
    qInfo()<<"PASS four lists, empty, actual transfer and label matches, reopen, cancel and invalid mask";
  };
  uiCmd["preset-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    const auto target = root + "/out";
    const auto original = engine::transferSettings();
    if (args.first()=="layout") {
      auto id=[] {return QUuid::createUuid().toString(QUuid::WithoutBraces);};
      const auto site=id(), first=id(), second=id(), extra=id();
      auto slow=original,fast=original;
      slow.speedLimitKB=47; slow.verifyContent=false;
      fast.speedLimitKB=83; fast.verifyContent=true;
      QString longName(150,'W');
      require(saveTransferPresets({{first,{"Fotos und Dokumente",slow}},
                                   {second,{"Backup",fast}},{extra,{longName,slow}}}),"fixtures");
      auto inspect=[&](QDialog *d) {
        auto *list=d->findChild<QComboBox*>("transferPreset");
        require(list && list->width()>=d->width()-65 &&
                list->width()>=list->fontMetrics().horizontalAdvance(list->currentText())+40,
                "full width and readable selection");
        qInfo()<<"preset"<<list->currentText()<<list->width()<<d->devicePixelRatioF();
        return list;
      };
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *list=inspect(d);
        require(list->currentIndex()==0,"global");
        require(d->grab().save(root+"/global.png"),"global image");
        list->setCurrentIndex(list->findData(extra));
        require(list->toolTip().contains(longName) && list->accessibleDescription()==longName,"full name");
        d->reject();
      });
      engine::TransferSettings chosen;
      require(showCopyDialog(FscText::tr("Copy"),left,right,{"example"},target,chosen,false).isEmpty(),"cancel");
      const auto key="transferProfiles/"+site+"/selection";
      for (QString selection:{QString("custom"),first}) {
        QSettings().setValue(key,selection);
        TransferChoice choice;
        choice.site=site;
        QDialog d(&window);
        d.setMinimumWidth(410);
        choice.addControls(&d,new QVBoxLayout(&d));
        d.show();
        auto *list=inspect(&d);
        auto *summary=d.findChild<QLabel*>("effectiveSettings");
        auto *verify=d.findChild<QCheckBox*>("verifyJob");
        require(list->currentData()==selection,"profile selection");
        for (auto name:{"editPreset","renamePreset","deletePreset"})
          require(d.findChild<QPushButton*>(name)->isEnabled()==(selection==first),"management");
        if (selection==first) require(summary->text().contains("47"),"initial summary");
        list->setCurrentIndex(list->findData(second));
        require(summary->text().contains("83") && verify->isChecked() && choice.settings.speedLimitKB==83,"switch");
        verify->click();
        require(!choice.settings.verifyContent && loadTransferPresets().value(second).settings.verifyContent,"once");
        list->setCurrentIndex(list->findData(first));
        require(summary->text().contains("47") && !verify->isChecked(),"switch back");
        require(QSettings().value(key)==selection,"unchanged default");
      }
      qInfo()<<"PASS preset layout and effective settings";
      return;
    }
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
      const auto path = showCopyDialog(mode == "once" ? "Move" : "Copy",left,right,{"one","two"},target,selected,mode=="once");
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
