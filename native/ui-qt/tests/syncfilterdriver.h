  uiCmd["filters-test"] = [&](const QStringList &args) {
    using syncTest::require;
    using namespace directorySync;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto first=root+"/local", second=root+"/second";
    const bool fresh=args.first()=="create";
    const auto profile=Profile::local(first,second);
    if (fresh) QSettings().setValue(profile.key+"/exclude","legacy.tmp");
    QTimer::singleShot(0,&window,[&] {
      auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *bar=static_cast<ProfileBar*>(dialog->findChild<QComboBox*>("syncProfiles")->parentWidget());
      auto *field=dialog->findChild<QLineEdit*>("syncExclude");
      auto manage=[&](QString phase) {
        QTimer::singleShot(0,dialog,[&] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *list=d->findChild<QComboBox*>("filterList");
          auto *name=d->findChild<QLineEdit*>("filterName");
          auto *rules=d->findChild<QPlainTextEdit*>("filterRules");
          auto *result=d->findChild<QPlainTextEdit*>("filterResult");
          auto click=[&](QString action){ d->findChild<QPushButton*>("filter-"+action)->click(); };
          if (phase=="create") {
            require(rules->toPlainText()=="legacy.tmp","upgrade");
            name->setText("Shared");
            rules->setPlainText("*.log\n./../bad");
            click("save");
            require(result->toPlainText().contains("Line 2"),"line feedback");
            rules->setPlainText("*.log\nnode_modules/\n./sub/.keep");
            click("sample");
            auto examples=result->toPlainText();
            require(examples.contains("file.log  ←  *.log") && examples.contains("node_modules/  ←  node_modules/") &&
                    examples.contains("sub/.keep  ←  ./sub/.keep") && !examples.contains("other/.keep"),"actual sample");
            click("save");
          } else if (phase=="copy") {
            click("copy");
            name->setText("Other");
            click("save");
          } else {
            list->setCurrentIndex(list->findText("Shared"));
            rules->appendPlainText("*.bak");
            QTimer::singleShot(0,d,[&] {
              auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
              require(box && box->informativeText().contains("One") && box->informativeText().contains("Two"),
                      "show both dependants");
              box->button(phase=="cancel"?QMessageBox::Cancel:QMessageBox::Yes)->click();
            });
            click(phase=="remove"?"delete":"save");
            if (phase=="cancel") d->reject();
          }
        });
        dialog->findChild<QPushButton*>("syncFilters")->click();
      };
      if (fresh) {
        manage("create");
        auto firstPair=bar->current(),secondPair=firstPair;
        require(!firstPair.filterId.isEmpty() && savePair(firstPair,"One") && savePair(secondPair,"Two"),"shared profiles");
        manage("copy");
      } else {
        const auto before=namedPairs();
        require(before.size()==2 && before.first().filterId==before.last().filterId,"links after restart");
        bar->load(before.first());
        const auto frozen=bar->current();
        manage("cancel");
        require(namedPairs().first().scope()==frozen.scope() && namedPairs().last().filterId==frozen.filterId,"cancel");
        manage("edit");
        for (const auto &p : namedPairs())
          require(p.options.exclusions.contains("*.bak") && p.revision!=frozen.revision,"update shared");
        require(!frozen.options.exclusions.contains("*.bak") && field->text().contains("*.bak"),"frozen snapshot");
        manage("remove");
        for (const auto &p : namedPairs())
          require(p.filterId.isEmpty() && p.options.exclusions.contains("*.bak"),"detached rules");
        QSettings settings;
        settings.beginGroup("syncFilters");
        require(settings.childGroups().size()==1,"independent copy");
      }
      dialog->reject();
    });
    showDialog(&window,first,second,true,profile,"Local");
    qInfo()<<"PASS filters"<<args.first();
  };
