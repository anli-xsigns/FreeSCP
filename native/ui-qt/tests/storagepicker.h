    auto second=o;
    second.password.clear();
    second.port=qEnvironmentVariableIntValue("OTHER_PORT");
    second.remoteDir="/Start";
    second.refreshStorageOnOpen=true;
    const bool reopen=qEnvironmentVariableIsSet("REOPEN");
    if (!reopen) require(saveSite("target",second),"save target");
    require(loadSite("target",second),"stored target");
    second.password=qgetenv("OTHER_PASSWORD").toStdString();
    const QString chosen="/Start/Grüne Filme";
    if (reopen) {
      require(u8(second.storageRoot)==chosen && second.remoteDir=="/Start","persisted choice");
      require(connectWith(second,true) && analyses.size()==1 && analyses.first()->root==chosen,"first scan targets selected folder");
      pumpUntil([&]{return analyses.isEmpty();});
      require(right->path()=="/Start" && right->history->analysis.entries.value(chosen).total==7,"independent start");
      qInfo()<<"PASS selected folder after restart and recursive automatic analysis";
      return;
    }
    o.siteId="foreground";
    o.remoteDir="/Start";
    require(connectWith(o,true) && right->contains("wrong"),"foreground server");
    auto browse=[&](QString action) {
      const int activeId=engine::activeSessionId(),count=engine::sessionCount(),index=curTab;
      const auto before=right->path(),local=left->path();
      auto draft=second;
      if (action=="fail") draft.port=qEnvironmentVariableIntValue("CLOSED_PORT");
      if (action=="cancel" || action=="denied" || action=="fail") draft.storageRoot=chosen.toStdString();
      const auto prior=draft.storageRoot;
      QTimer::singleShot(0,&window,[&] {
        auto *advanced=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        advanced->findChild<QTabWidget*>()->setCurrentIndex(4);
        auto *field=advanced->findChild<QLineEdit*>("storageRoot");
        QTimer::singleShot(0,advanced,[&] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          require(d && d->objectName()=="remoteFolderPicker","picker modal");
          auto *list=d->findChild<QListWidget*>("serverFolders");
          auto *status=d->findChild<QLabel*>("folderStatus");
          auto *path=d->findChild<QLabel*>("folderPath");
          auto *select=d->findChild<QPushButton*>("chooseServerFolder");
          auto ready=[&]{pumpUntil([&]{return status->text()!=FscText::tr("Loading folders…");});};
          auto at=[&](QString dir){ready();require(path->text().endsWith("  ·  "+dir) && list->isEnabled(),"current folder");};
          auto child=[&](QString name){
            auto items=list->findItems(name,Qt::MatchExactly);
            require(items.size()==1,"target child");
            list->itemActivated(items.first());
          };
          auto up=[&]{d->findChild<QPushButton*>("folderUp")->click();};
          ready();
          if (action=="fail") {
            require(!select->isEnabled() && status->text()==FscText::tr("Connection failed"),"connection error");
            d->reject();
            return;
          }
          if (!prior.empty()) {
            at(chosen);
            if (action=="cancel") { d->reject(); return; }
            up();
          }
          at("/Start");
          require(list->count()==2 && list->selectedItems().isEmpty() && !list->item(0)->icon().isNull() && list->findItems("wrong",Qt::MatchExactly).isEmpty() &&
                  list->findItems("file",Qt::MatchExactly).isEmpty(),"only target folders");
          if (action=="denied") {
            child("denied");
            ready();
            require(!select->isEnabled() && !status->text().isEmpty(),"denied folder disabled");
            d->reject();
            return;
          }
          child("Grüne Filme");
          at(chosen);
          up();
          at("/Start");
          d->findChild<QPushButton*>("folderRoot")->click();
          at("/");
          child("Start");
          at("/Start");
          d->grab().save(qEnvironmentVariable("SYNC_ROOT")+"/picker.png");
          list->setCurrentItem(list->findItems("Grüne Filme",Qt::MatchExactly).first());
          select->click();
        });
        advanced->findChild<QPushButton*>("browseStorageRoot")->click();
        const bool pick=action=="select" || action=="reuse";
        require(field->text()==(pick?chosen:u8(prior)),"only explicit choice updates draft");
        engine::ConnectOptions unchanged;
        require(loadSite("target",unchanged) && unchanged.storageRoot.empty(),"no implicit save");
        advanced->accept();
      });
      require(testAdvancedTime(&window,draft),"advanced returned");
      require(activeId==engine::activeSessionId() && count==engine::sessionCount() && curTab==index &&
              right->path()==before && left->path()==local && right->contains("wrong") &&
              analyses.isEmpty() && draft.remoteDir=="/Start","foreground untouched");
      return draft;
    };
    browse("cancel");
    browse("denied");
    browse("fail");
    auto picked=browse("select");
    const int foreground=curTab;
    auto opened=second;
    opened.refreshStorageOnOpen=false;
    require(connectWith(opened,true) && right->navigate("/"),"open second profile");
    const int targetTab=curTab;
    tabBar->setCurrentIndex(foreground);
    browse("reuse");
    tabBar->setCurrentIndex(targetTab);
    require(right->path()=="/","borrowed session directory unchanged");
    picked.password.clear();
    require(saveSite("target",picked),"explicit save");
    qInfo()<<"PASS profile isolation, temporary login, borrowed session, root/up, Unicode, cancel, permissions and connection errors";
