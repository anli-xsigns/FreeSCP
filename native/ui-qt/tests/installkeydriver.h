  uiCmd["install-key"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto path=root+"/new.pub";
    const auto key=installKey::read(path);
    require(!key.line.isEmpty() && key.fingerprint==qEnvironmentVariable("EXPECTED_FP"),"public key");
    for (const auto file:{"/new","/bad","/multiple"})
      require(installKey::read(root+file).line.isEmpty(),"invalid key rejected");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=engine::Protocol::Scp;
    require(connectWith(o),"test connection");
    const auto id=engine::activeSessionId();
    const auto mode=args.first();
    if (mode=="unsafe") {
      require(installKey::request(id).isEmpty(),"unsafe path");
      return;
    }
    bool seen=false;
    QTimer confirm;
    QObject::connect(&confirm,&QTimer::timeout,&window,[&] {
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!box) return;
      confirm.stop();
      require(box->text().contains("127.0.0.1:"),"preview host");
      require(box->text().contains("/home/test/.ssh/authorized_keys"),"preview path");
      require(box->text().contains(key.fingerprint),"preview fingerprint");
      seen=true;
      if (mode=="switch") engine::closeSession(engine::activeSession());
      if (mode=="race") require(engine::runCommand(id,"/",{"/bin/sh","-c","echo '# changed' >> /home/test/.ssh/authorized_keys"}).code==0,"concurrent edit");
      box->button(mode=="cancel"?QMessageBox::Cancel:QMessageBox::Yes)->click();
    });
    confirm.start(10);
    const auto message=installKey::install(&window,id,path);
    require(seen,"confirmation shown");
    if (mode=="cancel") require(message.isEmpty(),"cancel");
    else if (mode=="install") require(message==FscText::tr("Public key installed."),"installed");
    else if (mode=="duplicate") require(message==FscText::tr("Public key already present."),"duplicate");
    else require(message==FscText::tr("Installation could not be confirmed. Check the session, file and permissions."),"failed closed");
  };
