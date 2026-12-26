  uiCmd["shortcut-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    require(root=="/private/tmp/fixture/profile" && QFileInfo(root+"/.sync-test").isFile(),"guest only");
    auto mark=[root](const QString &name) {
      QFile f(root+"/"+name);
      syncTest::require(f.open(QIODevice::WriteOnly),"marker");
    };
    if (!QFile::exists(root+"/initialized")) {
      QFile server(root+"/server");
      require(server.open(QIODevice::ReadOnly),"server");
      engine::ConnectOptions o;
      o.host="127.0.0.1";
      o.user="test";
      o.port=server.readLine().trimmed().toInt();
      o.password=server.readLine().trimmed().toStdString();
      require(saveSite("Fixture",o),"site");
      directorySync::NamedPair pair{root+"/left",root+"/target",{"local","local"},{}};
      require(directorySync::savePair(pair,"Mirror"),"pair");
      QSettings().sync();
      mark("initialized");
    }
    auto *tick=new QTimer(&window);
    QObject::connect(tick,&QTimer::timeout,&window,[&,root,mark] {
      if (QFile::exists(root+"/quit")) { app.exit(0); return; }
      if (QFile::exists(root+"/lock")) { engine::credentialsLocked=true; mark("locked"); }
      if (QFile::exists(root+"/forget")) { QSettings().remove("syncProfiles"); mark("deleted"); }
      if (engine::remoteConnected()) mark("connected");
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d || d==gConnectWindow || qobject_cast<QProgressDialog*>(d)) return;
      require(nextJob==0,"unexpected transfer");
      if (d->objectName()=="finderUpload") {
        auto *list=d->findChild<QListWidget*>();
        require(list && list->count()==1 && list->item(0)->text()==root+"/file.txt","upload target");
        mark("upload");
      } else if (d->findChild<QPushButton*>("syncCompare") && d->windowTitle().contains("Mirror")) {
        mark("sync");
      } else {
        QFile detail(root+"/unexpected");
        if (detail.open(QIODevice::Append))
          detail.write(QByteArray(d->metaObject()->className())+" "+d->windowTitle().toUtf8()+"\n");
      }
      d->reject();
    });
    tick->start(100);
    mark("started");
  };
