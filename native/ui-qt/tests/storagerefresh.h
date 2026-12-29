    const auto phase=args.first().mid(8);
    QSettings prefs;
    const QString root="/scope",start="/scope/sub";
    const auto password=o.password;
    o.password.clear();
    o.remoteDir=start.toStdString();
    if (phase=="seed") {
      prefs.setValue("storage/history",false);
      auto editRefresh=[&](bool enabled) {
        QTimer::singleShot(0,&window,[&] {
          auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *toggle=dialog->findChild<QCheckBox*>("refreshStorageOnOpen");
          auto *age=dialog->findChild<QSpinBox*>("storageAgeHours");
          require(toggle && !toggle->isChecked() && toggle->isEnabled()==enabled &&
                  age && age->minimum()==1 && age->value()==24 && !age->isEnabled(),"defaults and prerequisite");
          auto *tabs=dialog->findChild<QTabWidget*>();
          tabs->setCurrentIndex(4);
          toggle->click();
          require(age->isEnabled()==enabled,"age enabled with option");
          dialog->resize(enabled?540:420,520);
          QApplication::processEvents();
          require(toggle->isVisible() && age->isVisible() && !toggle->geometry().intersects(age->geometry()),"visible controls");
          if (enabled) dialog->grab().save(qEnvironmentVariable("SYNC_ROOT")+"/advanced.png");
          dialog->accept();
        });
        require(testAdvancedTime(&window,o) && o.refreshStorageOnOpen==enabled &&
                prefs.value("storage/history").toBool()==enabled,"history remains unchanged");
      };
      editRefresh(false);
      prefs.setValue("storage/history",true);
      editRefresh(true);
      require(saveSite("day",o),"save enabled");
      o.storageAgeHours=7;
      o.refreshStorageOnOpen=false;
      require(saveSite("other",o),"save disabled");
    }
    engine::ConnectOptions other;
    require(loadSite("day",o) && loadSite("other",other) && o.refreshStorageOnOpen && o.storageAgeHours==24 &&
            !other.refreshStorageOnOpen && other.storageAgeHours==7 && o.siteId!=other.siteId,"separate profile settings");
    const auto target=u8(o.siteId)+"@"+transfer::endpointId(Endpoint{o.host,o.user,o.port,o.protocol,o.tls,o.ftpExplicitTls});
    storage::History store;
    const auto key=storage::seriesId(target,root,false);
    auto saved=[&]{return store.restore(target,target,start,false);};
    const auto before=saved();
    const auto stamp=before.measured;
    if (phase!="seed") require(stamp.isValid(),"history after restart");
    const auto age=phase=="early"?86399:phase=="exact"?86400:phase=="recent"?1:86401;
    storageClock=[=]{return stamp.addSecs(age);};
    if (phase=="off") o.refreshStorageOnOpen=false;
    if (phase=="other") { o=other; o.refreshStorageOnOpen=true; }
    if (phase=="outside") o.remoteDir="/outside";
    if (phase=="disabled") prefs.setValue("storage/history",false);
    o.password=password;
    require(connectWith(o,true),"refresh connection");
    auto owner=right->history;
    auto wait=[&]{pumpUntil([&]{return analyses.isEmpty();});};
    if (phase=="seed") {
      require(analyses.isEmpty(),"first analysis manual");
      acceptScan(root);
      wait();
      require(storage::complete(saved()),"saved baseline");
    } else if (phase=="success" || phase=="cancel" || phase=="error" || phase=="close") {
      require(analyses.size()==1 && owner->measurement && analyses.first()->root==root && !gTransferRunning &&
              right->path()==start && owner->analysis.entries.value(start).historical &&
              owner->analysis.entries.value(start).measured==before.entries.value(start).measured,"one original root and dated values");
      if (phase=="cancel") window.findChild<QPushButton*>("cancelStorage")->click();
      if (phase=="close") { addLocalTab(); closeTab(curTab-1); }
      if (phase=="success") {
        const auto job=analyses.first();
        const int tab=curTab;
        require(right->navigate("/outside") && connectWith(o,true),"navigate and second open");
        require(analyses.size()==1 && analyses.first()==job && !right->history->measurement,"coalesced");
        tabBar->setCurrentIndex(tab);
        require(right->history==owner && analyses.size()==1,"return to owner");
      }
      wait();
      if (phase=="success")
        require(storage::complete(saved()) && saved().measured>stamp && store.read(key).size()==2 &&
                !owner->analysis.entries.value(start).historical && owner->analysis.entries.value(root).total==12,"successful refresh persisted");
      else require(saved().measured==stamp && store.read(key).size()==1 &&
                   (phase=="close" || (owner->analysis.measured==stamp && owner->analysis.entries.value(start).historical)),
                   "preserve successful snapshot");
    } else {
      require(analyses.isEmpty() && !owner->measurement,"no automatic scan");
      if (phase=="recent") {
        require(owner->analysis.measured==stamp && owner->analysis.entries.value(root).total==12,"fresh after restart");
        acceptScan(root);
        const auto manual=owner->measurement;
        storageClock=[=]{return stamp.addDays(2);};
        refreshOpenedStorage(o);
        require(analyses.size()==1 && manual && owner->measurement==manual,"manual priority");
        wait();
      }
    }
    qInfo()<<"PASS storage refresh"<<phase<<"age seconds"<<age<<"root"<<root;
