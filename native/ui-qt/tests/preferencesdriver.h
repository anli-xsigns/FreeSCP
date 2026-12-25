  uiCmd["preferences-test"] = [&](const QStringList &args) {
    using syncTest::require;
    bool initial=args.first()=="initial";
    const auto before=QSettings().value("prefs/appearance");
    auto exercise=[&](bool accept) {
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d!=nullptr,"preferences");
        auto *tabs=d->findChild<QTabWidget*>();
        auto *search=d->findChild<QLineEdit*>("settingsSearch");
        auto *results=d->findChild<QListWidget*>("settingsResults");
        auto *mode=d->findChild<QComboBox*>("appearance");
        require(mode->currentIndex()==(initial?0:2),"existing profile");
        require(tabs->count()>=10 && results->count()==tabs->count(),"all categories");
        auto find=[&](QString term) {
          search->setText(term);
          require(results->count()>0,"search");
          results->setCurrentRow(0);
          QApplication::processEvents();
        };
        find("pPeArAn");
        require(mode->isVisible() && mode->findChild<QFrame*>("settingHighlight"),"focus and highlight");
        mode->setCurrentIndex(initial ? 2 : 1);
        find("SECuri");
        require(d->findChild<QLineEdit*>("agentSocket")->isVisible(),"category");
        find("parallel tran");
        require(d->findChild<QSpinBox*>("globalLimit")->isVisible(),"form field");
        search->setText("no_such_option");
        require(!results->count() && d->findChild<QLabel*>("settingsEmpty")->isVisible(),"no matches");
        search->clear();
        require(results->count()==tabs->count() && mode->currentIndex()==(initial?2:1),"retained draft");
        auto *table=d->findChild<QTableWidget*>("comparisonTools");
        d->findChild<QPushButton*>("addTool")->click();
        d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        require(d->isVisible() && table->isVisible() && table->currentColumn()==0,"validation");
        table->removeRow(table->currentRow());
        if (accept) d->accept(); else d->reject();
      });
      showPreferences();
    };
    exercise(false);
    require(QSettings().value("prefs/appearance")==before,"discard");
    exercise(true);
    require(QSettings().value("prefs/appearance").toInt()==(initial?2:1),"save");
    qInfo()<<"PASS categories, search, focus, drafts, validation and restart"<<initial;
  };
