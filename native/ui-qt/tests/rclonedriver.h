  uiCmd["rclone-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto phase=args.first();
    if (phase=="missing") {
      require(!cloudstorage::available(),"missing component");
      return;
    }
    if (phase=="oauth" || phase=="cancel") {
      bool started=false,cancelled=false;
      QTimer poll;
      QObject::connect(&poll,&QTimer::timeout,&window,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!d) return;
        auto *list=d->findChild<QListWidget*>("cloudServices");
        if (started) {
          if (!list && phase=="cancel" && !cancelled) { cancelled=true;d->reject(); }
          return;
        }
        if (!list) return;
        started=true;
        require(list->count()==2,"two providers");
        list->setCurrentRow(0);
        auto *secret=d->findChild<QLineEdit*>("cloud_client_secret");
        require(secret && secret->echoMode()==QLineEdit::Password,"masked secret");
        secret->setText("test-only-value");
        list->setCurrentRow(1);
        secret=d->findChild<QLineEdit*>("cloud_client_secret");
        require(secret && secret->text().isEmpty(),"no provider crossover");
        d->findChild<QLineEdit*>("cloudName")->setText("demo");
        auto *button=d->findChild<QPushButton*>("dialogOk");
        poll.stop();
        if (phase=="cancel") QTimer::singleShot(650,d,[&]{
          auto *waiting=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          require(waiting && !waiting->findChild<QListWidget*>("cloudServices"),"OAuth wait");
          cancelled=true; waiting->reject();
        });
        button->click();
        if (phase=="cancel") d->reject();
      });
      poll.start(15);
      const auto name=cloudstorage::add(&window);
      require(started && (phase=="cancel" ? cancelled && name.isEmpty() : name=="demo"),"OAuth outcome");
      return;
    }
    engine::ConnectOptions profile;
    if (phase=="save") {
      profile.host="native.test";profile.user="native";profile.password="native-only";
      require(saveSite("Native",engine::ConnectOptions{profile}),"save native");
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d,"login");
        d->findChild<QComboBox*>("loginProtocol")->setCurrentIndex(5);
        auto *cloud=d->findChild<QComboBox*>("cloud");
        require(cloud && cloud->isVisible() && cloud->findData("dav")>=0,"storage selection");
        cloud->setCurrentIndex(cloud->findData("dav"));
        cloud->activated(cloud->currentIndex());
        d->accept();
      });
      const auto result=showLoginDialog(&window,&profile);
      require(result.ok && result.o.user.empty() && result.o.password.empty() && result.o.keyFile.empty() &&
        result.o.protocol==engine::Protocol::Rclone && result.o.host=="dav" && saveSite("Dav",result.o),"save cloud");
    } else {
      require(loadSite("Native",profile) && profile.protocol==engine::Protocol::Sftp && profile.host=="native.test","native unchanged");
      require(loadSite("Dav",profile) && profile.protocol==engine::Protocol::Rclone && profile.host=="dav","cloud restart");
      require(connectWith(profile),"reopen WebDAV");
    }
  };
