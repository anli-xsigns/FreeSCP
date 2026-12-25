  uiCmd["kerberos-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o, other;
    o.host="localhost";
    o.user="fixture";
    o.keyFile="/unused";
    o.useAgent=true;
    require(!o.kerberos && saveSite("other",o),"default off");
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *box=d->findChild<QCheckBox*>("kerberos");
      require(box && !box->isChecked() && box->isEnabled()==engine::kerberosAvailable(),"ticket availability");
      box->click();
      d->accept();
    });
    require(testAdvancedTime(&window,o) && saveSite("ticket",o),"ticket profile");
    require(loadSite("ticket",o) && o.kerberos==engine::kerberosAvailable() &&
            o.useAgent && o.keyFile=="/unused" && loadSite("other",other) && !other.kerberos,
            "preserve authentication and isolate profiles");
    fprintf(stderr,"PASS Kerberos profile enabled=%d\n",int(o.kerberos));
  };
  uiCmd["agent-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto phase=args.first();
    const auto blob=qEnvironmentVariable("TEST_PUBLIC");
    engine::ConnectOptions o,other;
    o.host="127.0.0.1";
    o.user="test";
    if (phase=="select") require(saveSite("other",o),"second profile");
    else require(loadSite("chosen",o) && u8(o.agentIdentity)==blob &&
                 loadSite("other",other) && other.agentIdentity.empty(),"profile isolation");
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *keys=d->findChild<QComboBox*>("agentKeys");
      auto *refresh=d->findChild<QPushButton*>("agentRefresh");
      require(keys && refresh,"agent controls");
      auto *forward=d->findChild<QCheckBox*>("forwardAgent");
      auto *risk=d->findChild<QLabel*>("forwardRisk");
      require(forward && forward->isEnabled() && forward->isChecked()==(phase=="reorder") &&
              risk && risk->text().contains("signatures") && risk->text().contains("any available key") &&
              !other.forwardAgent,"forwarding consent and persistence");
      if (phase=="select" || phase=="reorder") forward->click();
      refresh->click();
      auto *timer=new QTimer(d);
      QObject::connect(timer,&QTimer::timeout,d,[&,keys,refresh,d,timer] {
        if (!refresh->isEnabled()) return;
        timer->stop();
        const auto index=keys->findData(blob);
        require(index>0 && keys->itemText(index).contains(qEnvironmentVariable("TEST_FP")),"fingerprint");
        if (phase=="missing" || phase=="offline") {
          auto state=d->findChild<QLabel*>("agentState")->text();
          require(state.contains(phase=="missing" ? "missing" : "unavailable") &&
                  keys->currentIndex()==index,"no silent fallback");
          d->reject();
          return;
        }
        require(keys->count()==3 && keys->itemText(index).contains("ssh-ed25519") &&
                keys->itemText(index).contains("duplicate"),"public key list");
        if (phase=="select") keys->setCurrentIndex(index);
        else require(keys->currentIndex()==index,"reordered keys");
        d->accept();
      });
      timer->start(10);
    });
    const bool accepted=testAdvancedTime(&window,o);
    require(accepted==(phase!="missing" && phase!="offline") && u8(o.agentIdentity)==blob,"selection");
    if (accepted) require(saveSite("chosen",o),"save public reference");
    qInfo()<<"PASS agent"<<phase;
  };
