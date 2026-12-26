  uiCmd["names-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    engine::TransferSettings s;
    s.namePolicy=1;
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    require(saveTransferPresets({{id,{"Windows",s}}}) &&
      loadTransferPresets().value(id).settings.namePolicy==1,"saved rule");
    auto mac=s;
    mac.namePolicy=2;
    mac.nameReplacement=1;
    QStringList reasons;
    require(destinationNames::convert("valid?.txt",mac,reasons)=="valid?.txt" &&
      destinationNames::convert("one:two",mac,reasons)=="one-two","mac");
    int reviews=0,conflicts=0;
    QMap<QString,QString> paths;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      if (d->objectName()=="overwrite") {
        ++conflicts;
        d->findChild<QPushButton*>("skipButton")->click();
        return;
      }
      auto *table=d->findChild<QTableWidget*>("destinationNames");
      if (!table) return;
      ++reviews;
      if (reviews==1) { d->reject(); return; }
      bool unique=false;
      for (int i=0;i<table->rowCount();++i) {
        auto *item=table->item(i,0);
        const auto target=table->item(i,1)->text();
        const auto why=table->item(i,2)->text();
        if (item->text().endsWith("/skip?")) item->setCheckState(Qt::Unchecked);
        else paths.insert(item->text(),target);
        unique|=why.contains("collision");
        require(!target.contains('?') && !target.contains(':') && !target.contains("/../"),"safe paths");
      }
      require(unique,"duplicate replacement");
      d->accept();
    });
    timer.start(20);
    for (int mode:{0,1,2,3}) {
      const bool down=mode==3,up=mode==2;
      const QString target=up?"/dest":down?root+"/download":root+"/out";
      paths.clear();
      submit({down?"/remote?":root+"/tree?"},target,down,up,false,false,0,&s);
      uiCmd.at("waitidle")({});
      require(reviews==mode+1,"one review");
      if (mode==0) {
        require(!QFileInfo::exists(target+"/tree_"),"cancel creates nothing");
        require(QDir().mkpath(target+"/tree_"),"existing fixture");
        QFile old(target+"/tree_/_CON.txt");
        require(old.open(QIODevice::WriteOnly) && old.write("keep")==4,"existing bytes");
        continue;
      }
      for (auto it=paths.cbegin();it!=paths.cend();++it) {
        const auto from=(down?root+"/right":QString())+it.key();
        const auto to=(up?root+"/right":QString())+it.value();
        if (QFileInfo(from).isDir()) {require(QFileInfo(to).isDir(),"directory");continue;}
        QFile a(from),b(to);
        qInfo()<<from<<to;
        require(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly),"visible target");
        require(b.readAll()==((mode==1 && to.endsWith("/_CON.txt"))?QByteArray("keep"):a.readAll()),"bytes");
      }
    }
    require(conflicts==1,"existing destination reviewed");
    qInfo()<<"PASS name preview and path agreement";
  };
