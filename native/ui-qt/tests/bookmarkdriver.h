  uiCmd["bookmark-test"] = [&](const QStringList & args) {
    using syncTest::require;
    engine::ConnectOptions options;
    options.host="127.0.0.1";
    options.user="test";
    options.port=qgetenv("TEST_PORTS").split(',').first().toInt();
    options.protocol=engine::Protocol::Sftp;
    const bool first=args.first()=="initial";
    QSettings settings;
    if (first) {
      settings.setValue("bookmarks",QStringList{"/global"});
      require(saveSite("First",options) && saveSite("Second",options),"save profiles");
    }
    auto open = [&](QString name) {
      engine::ConnectOptions o;
      require(loadSite(name,o),"load");
      o.password=qgetenv("TEST_PASS").split(',').first().toStdString();
      require(connectWith(o) && !bookmarkScope(right).isEmpty(),"connect saved");
      right->onActivated();
    };
    for (int i : {0,1}) {
      const QString own=i ? "/second" : "/first";
      open(i ? "Second" : first ? "First" : "Moved");
      auto scope=bookmarkScope(right);
      require(bookmarkList(bookmarkScope(left)).isEmpty(),"panel separation");
      QTimer::singleShot(0,&window,[&] {
        auto * d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto * pick=d->findChild<QComboBox *>("bookmarkScope");
        auto * list=d->findChild<QListWidget *>("bookmarks");
        require(pick && pick->count()==2 && list->count()==1 && list->item(0)->text()=="/global","legacy global");
        pick->setCurrentIndex(1);
        if (first) {
          require(!list->count(),"empty profile");
          for (QString path : QStringList{"/common",own}) {
            d->findChild<QLineEdit *>("path")->setText(path);
            d->findChild<QPushButton *>("saveBookmark")->click();
          }
        }
        require(list->count()==2 && list->item(1)->text()==own,"isolated profile");
        list->setCurrentRow(1);
        d->accept();
      });
      doOpenDir();
      require(right->path()==own,"open matching profile");
      auto * menu=window.findChild<QMenu *>("bookmarksRight");
      menu->aboutToShow();
      QStringList paths;
      QAction * common=nullptr;
      for (auto * action : menu->actions()) if (action->data().isValid()) {
        paths << action->data().toString();
        if (paths.last()=="/common") common=action;
      }
      require(paths==QStringList{"/global","/common",own} && common,"matching menu");
      common->trigger();
      require(right->path()=="/common","menu target");
      if (first && !i) {
        require(renameSite("First","Moved"),"rename profile");
        settings.setValue("sites/Moved/folder","Moved folder");
        require(scope==bookmarkScope(right),"same stable id");
      }
    }
    if (!first) {
      deleteSite("Second");
      require(bookmarkScope(right).isEmpty() && bookmarkList()==QStringList{"/global"},"global only");
      require(saveSite("Second",options),"replace");
      open("Second");
      require(bookmarkList(bookmarkScope(right)).isEmpty(),"no inheritance");
    }
  };
