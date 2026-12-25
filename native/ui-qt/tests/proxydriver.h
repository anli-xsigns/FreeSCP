  uiCmd["proxy-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const bool setup=args.first()=="setup";
    engine::ConnectOptions o;
    const auto path=qEnvironmentVariable("TEST_HELPER");
    if (setup) {
      o.host="localhost";
      o.proxyHost="127.0.0.1";
      o.proxyPort=1080;
      for (int i=0;i<4;i++) {
        o.proxyMethod=i;
        require(saveSite(QString::number(i),o),"legacy proxy");
      }
      o.proxyMethod=5;
      o.proxyProgram=s8(path);
      require(saveSite("import",o),"import");
      QSettings().setValue("sites/import/proxyProgramApproved",true);
    }
    for (int i=0;i<4;i++) {
      require(loadSite(QString::number(i),o) && o.proxyMethod==i &&
              !o.proxyLocalhost && o.proxyExceptions.empty(),"legacy settings unchanged");
    }
    require(loadSite("import",o) && !o.proxyProgramApproved,"import cannot grant execution");
    if (!setup) require(loadSite("local",o) && o.proxyProgramApproved && o.proxyLocalhost &&
                        o.proxyExceptions=="local.test,host2" && u8(o.proxyProgram)==path,"restart");
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *type=d->findChild<QComboBox*>("proxyMethod");
      auto *program=d->findChild<QLineEdit*>("proxyProgram");
      auto *allow=d->findChild<QCheckBox*>("approveProxy");
      require(type && type->currentIndex()==5 && program->isVisible() &&
              program->text()==path && allow->isChecked()!=setup,"local program UI");
      if (!setup) {
        program->setText(path+"new");
        require(!allow->isChecked(),"changed path revokes approval");
        d->reject();
        return;
      }
      type->setCurrentIndex(4);
      require(!program->isVisible(),"telnet");
      type->setCurrentIndex(5);
      d->findChild<QLineEdit*>("proxyExceptions")->setText("local.test,host2");
      d->findChild<QCheckBox*>("proxyLocalhost")->click();
      allow->click();
      d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    });
    require(testAdvancedTime(&window,o)==setup,"dialog");
    if (setup) require(saveSite("local",o),"save");
    qInfo()<<"PASS proxy"<<args;
  };
