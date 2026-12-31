    const auto phase=args.first().mid(8);
    QSettings prefs;
    const QString root="/scope",start="/scope/sub";
    const auto password=o.password;
    o.password.clear();
    o.remoteDir=start.toStdString();
    if (phase=="seed") {
      prefs.setValue("storage/history",false);
      auto editRefresh=[&](bool accept) {
        QTimer::singleShot(0,&window,[&] {
          auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *toggle=dialog->findChild<QCheckBox*>("refreshStorageOnOpen");
          auto *age=dialog->findChild<QSpinBox*>("storageAgeHours");
          require(toggle && !toggle->isChecked() && toggle->isEnabled() &&
                  age && age->minimum()==1 && age->value()==24 && !age->isEnabled(),"defaults and prerequisite");
          auto *tabs=dialog->findChild<QTabWidget*>();
          tabs->setCurrentIndex(4);
          toggle->click();
          require(age->isEnabled(),"age enabled with option");
          dialog->resize(accept?540:420,520);
          QApplication::processEvents();
          require(toggle->isVisible() && age->isVisible() && !toggle->geometry().intersects(age->geometry()),"visible controls");
          auto *scope=dialog->findChild<QLineEdit*>("storageRoot");
          require(scope && scope->isVisible() && scope->text().isEmpty(),"optional scope");
          if (!accept) { scope->setText("/ignored"); age->setValue(17); dialog->reject(); return; }
          dialog->grab().save(qEnvironmentVariable("SYNC_ROOT")+"/advanced.png");
          dialog->accept();
        });
        require(testAdvancedTime(&window,o)==accept && o.refreshStorageOnOpen==accept &&
                o.storageRoot.empty() && o.storageAgeHours==24 &&
                !prefs.value("storage/history").toBool(),"history remains unchanged");
      };
      editRefresh(false);
      o.storageRoot="relative";
      require(!saveSite("invalid",o),"reject invalid path");
      o.storageRoot.clear();
      editRefresh(true);
      require(saveSite("day",o),"save enabled");
      o.storageRoot="/other";
      o.storageAgeHours=7;
      o.refreshStorageOnOpen=false;
      require(saveSite("other",o),"save disabled");
    }
    engine::ConnectOptions other;
    const bool disabled=phase=="disabled" || phase=="global";
    require(loadSite("day",o) && loadSite("other",other) && o.refreshStorageOnOpen!=disabled && o.storageAgeHours==24 &&
            !other.refreshStorageOnOpen && other.storageAgeHours==7 && other.storageRoot=="/other" &&
            o.siteId!=other.siteId,"separate profile settings");
    const bool fixed=phase.startsWith("fixed") || disabled;
    if (phase=="fixed") {
      o.storageRoot="/var";
      o.remoteDir="/home";
      require(saveSite("day",o) && loadSite("day",o),"save fixed folder");
    }
    require(o.storageRoot==(fixed?"/var":"") && !prefs.value("storage/history").toBool(),"scope after restart");
    if (phase=="global") prefs.setValue("storage/history",true);
    const auto target=u8(o.siteId)+"@"+transfer::endpointId(Endpoint{o.host,o.user,o.port,o.protocol,o.tls,o.ftpExplicitTls});
    storage::History store;
    store.enabledTarget=target;
    const auto key=storage::seriesId(target,root,false);
    auto saved=[&]{return store.restore(target,target,start,false);};
    const auto before=saved();
    const auto stamp=before.measured;
    if (phase!="seed") require(stamp.isValid(),"history after restart");
    const auto age=phase=="early"?86399:phase=="exact"?86400:phase=="recent" || fixed?1:86401;
    storageClock=[=]{return stamp.addSecs(age);};
    if (phase=="off") o.refreshStorageOnOpen=false;
    if (phase=="other") o=other;
    if (phase=="seed") o.remoteDir="/scope";
    if (phase=="fixed-missing") o.storageRoot="/missing";
    if (phase=="fixed-denied") o.storageRoot="/denied";

    o.password=password;
    require(connectWith(o,true),"refresh connection");
    auto owner=right->history;
    auto wait=[&]{pumpUntil([&]{return analyses.isEmpty();});};
    require(left->history->storageHistory.enabledTarget.isEmpty() && left->history->analysis.root.isEmpty(),"local unchanged");
    require(prefs.value("storage/history").toBool()==(phase=="global"),"no global preference change");
    if (phase=="seed") {
      require(analyses.size()==1 && analyses.first()->root==root && !stamp.isValid(),"first analysis automatic");
      wait();
      require(storage::complete(saved()) && saved().entries.value(root).total==3,"saved baseline");
      auto *view=right->view();
      require(!view->isColumnHidden(view->model()->columnCount()-1),"first analysis visible");
    } else if (fixed) {
      const auto oldLocal=left->path();
      require(right->path()=="/home","start directory independent");
      if (phase=="fixed" || phase=="fixed-missing" || phase=="fixed-denied") {
        require(analyses.size()==1 && analyses.first()->root==u8(o.storageRoot),"fixed scope only");
        wait();
        if (phase!="fixed") {
          require(window.statusBar()->currentMessage().contains(u8(o.storageRoot)) && right->navigate("/outside") &&
                  analyses.isEmpty(),"nonmodal error without fallback");
          return;
        }
      } else {
        require(analyses.isEmpty(),"fresh or disabled");
        if (phase=="fixed-again") {
          require(owner->analysis.root=="/var" && owner->analysis.entries.value("/var").historical,"fixed restore");
          o.refreshStorageOnOpen=false;
          o.password.clear();
          require(saveSite("day",o),"disable for next opening");
        }
      }
      require(right->path()=="/home" && left->path()==oldLocal && right->contains("keep"),"unchanged lists");
      const auto previous=store.restore(target,target,"/var",false,true);
      require(previous.entries.value("/var").total==9,"fixed saved");
      if (phase=="fixed-again") {
        require(right->navigate("/var") && !right->view()->isColumnHidden(right->view()->model()->columnCount()-1) &&
                analyses.isEmpty(),"visible on entering scope without another scan");
      }
      if (phase=="disabled") {
        require(owner->analysis.root.isEmpty(),"disabled no implicit history");
        acceptScan("/var");
        wait();
        require(store.restore(target,target,"/var",false,true).measured==previous.measured,"disabled keeps prior data");
      }
    } else if (phase=="other") {
      require(owner->analysis.root.isEmpty() && analyses.isEmpty(),"other profile excluded");
      acceptScan(root);
      wait();
      require(store.series().contains(key),"original series");
      for (const auto &series:store.series()) {
        const auto list=store.read(series);
        require(!list.isEmpty(),"read saved series");
        for (auto v:list) {
          const auto point=v.toObject();
          require(point["target"]==target && (series==key || point["free"].isDouble()),
                  "no history for other profile");
        }
      }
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
