  uiCmd["connection-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto sites=savedSiteNames();
    const auto recent=recentSites::ids();
    const int count=engine::sessionCount();
    const int tabs=tabBar->count();
    engine::ConnectOptions options;
    options.host="127.0.0.1";
    options.protocol=engine::Protocol::Ftp;
    options.user="test";
    options.timeout=5;
    options.port=1;
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      require(d,"login dialog");
      auto *port=d->findChild<QSpinBox*>("loginPort");
      auto *password=d->findChild<QLineEdit*>("loginPassword");
      auto *start=d->findChild<QPushButton*>("testConnection");
      require(start && port && password,"test controls");
      auto run=[&](const char *key,connectionTest::Result expected) {
        port->setValue(qEnvironmentVariableIntValue(key));
        password->setText(expected==connectionTest::Authentication?"invalid-fixture":"fixture-only");
        password->setModified(true);
        require(start->isEnabled(),"test enabled");
        QTimer inspect;
        bool done=false,stopped=false;
        QObject::connect(&inspect,&QTimer::timeout,[&] {
          auto *test=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          if (!test || test->objectName()!="connectionTest") return;
          auto *button=test->findChild<QPushButton*>();
          if (expected==connectionTest::Cancelled && !stopped) { button->click(); stopped=true; }
          if (!test->property("outcome").isValid()) return;
          const auto actual=test->property("outcome").toInt();
          qInfo()<<"test result"<<key<<actual;
          require(actual==expected,"connection outcome");
          auto text=test->findChild<QLabel*>()->text();
          require(!text.contains("fixture"),"private error");
          done=true;
          button->click();
        });
        inspect.start(100);
        start->click();
        inspect.stop();
        require(done && engine::sessionCount()==count && tabBar->count()==tabs &&
                !nextJob && recentSites::ids()==recent && savedSiteNames()==sites,"no side effects");
      };
      run("TEST_FTP",connectionTest::Success);
      run("TEST_FTP",connectionTest::Authentication);
      run("TEST_STALL",connectionTest::Cancelled);
      run("TEST_STALL",connectionTest::Timeout);
      d->findChild<QComboBox*>("loginProtocol")->setCurrentIndex(0);
      run("TEST_SFTP",connectionTest::Trust);
      d->reject();
    });
    require(!showLoginDialog(&window,&options).ok,"no real login");
    qInfo("PASS isolated connection tests, auth, timeout, cancel, unknown identity");
  };
