  uiCmd["inactive-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto phase=args.first();
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto wait=[&](auto predicate,int limit=5000) {
      QElapsedTimer t; t.start();
      while (!predicate() && t.elapsed()<limit) {
        QEventLoop loop;
        QTimer::singleShot(15,&loop,&QEventLoop::quit);
        loop.exec();
      }
      return predicate();
    };
    auto delay=[&](int ms) { wait([] { return false; },ms); };
    auto configure=[&](bool enabled) {
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d,"settings dialog");
        d->findChild<QCheckBox*>("reopenAutoIdleCheck")->setChecked(true);
        d->findChild<QSpinBox*>("reopenAutoIdle")->setValue(1);
        d->findChild<QCheckBox*>("reopenInactiveTabs")->setChecked(enabled);
        d->accept();
      });
      showPreferences();
      require(reopenInactive==enabled && QSettings().value("endurance/inactiveTabs").toBool()==enabled,
              "saved inactive preference");
    };
    if (phase=="persist") { require(reopenInactive,"restart"); return; }
    require(!reopenInactive,"default off");
    if (phase!="off") configure(true);
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password="fixture";
    o.useAgent=false;
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    require(connectWith(o),"first tab");
    right->navigate("/kept");
    const int i=tabBar->currentIndex(), original=tabSessions[i].sessionId;
    tabBar->setTabText(i,"kept-title");
    tabSessions[i].color="#009900";
    o.port=qEnvironmentVariableIntValue("SECOND_PORT");
    require(connectWith(o),"second tab");
    const int current=engine::activeSessionId();
    right->view()->setFocus();
    delay(800); // allow the foreground free-space probe to finish
    auto *focus=QApplication::focusWidget();
    if (phase=="limit") gReopenTimeoutMs=1800;
    QFile signal(root+"/drop");
    require(signal.open(QIODevice::WriteOnly),"loss signal");
    signal.close();
    require(wait([&] {return tabSessions[i].lost;}),"loss detection");
    if (phase=="lock") {
      QSettings().setValue("security/idleVerifier",u8(engine::masterVerifier("fixture-passphrase")));
      secrets::expire();
      delay(1300);
      require(!attempt && tabSessions[i].lost && engine::activeSessionId()==current,"paused while locked");
      require(secrets::resume("fixture-passphrase"),"resume");
      QFile released(root+"/released");
      require(released.open(QIODevice::WriteOnly),"release signal");
    }
    if (phase=="close") closeTab(i);
    else if (phase=="disable") configure(false);
    else if (phase=="queue") {
      transfer::Job job;
      job.session=original;
      records.insert(90001,job);
      pendingTransfers.append(90001);
      delay(1300);
      pendingTransfers.removeAll(90001);
      records.remove(90001);
    }
    if (phase=="off" || phase=="disable" || phase=="close") {
      delay(1500);
      require(!attempt && (phase=="close" ? engine::sessionIndex(original)<0 : tabSessions[i].lost),"stopped");
    } else if (phase=="key" || phase=="prompt" || phase=="limit") {
      require(wait([&] {return tabSessions[i].retry.paused;}),"automatic pause");
      require(tabSessions[i].lost && !tabBar->tabToolTip(i).isEmpty(),"notice");
      delay(1100);
    } else {
      require(wait([&] {return !tabSessions[i].lost;},7500),"background login");
      require(engine::connectedSession(engine::sessionIndex(original)),"original id");
      require(tabSessions[i].directoryChanged==(phase=="missing"),"directory notice");
      require(tabBar->tabData(i).toStringList().first()==(phase=="missing"?"/":"/kept"),"directory");
    }
    if (phase!="close") require(tabBar->tabText(i)=="kept-title" && tabSessions[i].color=="#009900"
      && tabSessions[i].sessionId==original,"stable order/title/color");
    require(engine::activeSessionId()==current && tabSessions[tabBar->currentIndex()].sessionId==current,
            "foreground session");
    if (phase!="disable" && phase!="close") require(focus==QApplication::focusWidget(),"focus");
    fprintf(stderr,"PASS inactive %s\n",qPrintable(phase));
  };
