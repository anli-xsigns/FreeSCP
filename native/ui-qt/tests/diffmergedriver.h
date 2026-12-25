  uiCmd["diffmerge-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto data=[&](QString path) {
      QFile file(root+path);
      require(file.open(QIODevice::ReadOnly),"read");
      return file.readAll();
    };
    for (QString name : {"change","insert","delete","binary","locked"}) {
      left->navigate(root+"/left");
      right->navigate("/");
      left->selectNames({name});
      right->selectNames({name});
      left->onActivated();
      auto first=data("/left/"+name),second=data("/right/"+name);
      bool tested=false;
      int answer=0;
      QTimer handle;
      QObject::connect(&handle,&QTimer::timeout,&window,[&] {
        auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) return;
        if (box->objectName()=="editConflict") {
          if (++answer==1) box->reject();
          else box->findChild<QPushButton*>("replaceTarget")->click();
        } else box->button(QMessageBox::Cancel)->click();
      });
      handle.start(5);
      QTimer drive;
      QObject::connect(&drive,&QTimer::timeout,&window,[&,name] {
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!d || d->objectName()!="blockComparison") return;
        drive.stop();
        auto button=[&](const char *id){ return d->findChild<QPushButton*>(id); };
        auto click=[&](const char *id){ require(button(id) && button(id)->isEnabled(),id); button(id)->click(); };
        if (name=="locked") {
          require(!button("toRight")->isEnabled(),"read-only");
        } else {
          click("toRight");
          if (name=="change") {
            click("toLeft");
            click("undo");
            require(!button("saveLeft")->isEnabled() && button("saveRight")->isEnabled(),"individual undo");
            click("undo");
            require(!button("saveRight")->isEnabled(),"initial");
            click("redo");
            click("redo");
            require(data("/left/"+name)==first && data("/right/"+name)==second,"not saved");
            d->reject();
            require(d->isVisible(),"close cancellation");
            click("saveLeft");
            require(data("/right/"+name)==second,"save only left");
            QFile peer(root+"/right/"+name);
            require(peer.open(QIODevice::WriteOnly) && peer.write("concurrent")==10,"peer");
            peer.close();
            click("saveRight");
            require(answer==1 && data("/right/"+name)=="concurrent" && button("saveRight")->isEnabled(),"conflict cancelled");
          }
          click("saveRight");
          require(!button("saveRight")->isEnabled(),"saved");
        }
        tested=true;
        d->accept();
      });
      if (name=="binary") {
        // A message-only comparison has no editable dialog.
        require(doCompareFiles().contains("binary"),"binary");
      } else {
        drive.start(5);
        doCompareFiles();
        require(tested,"tested");
      }
    }
    qInfo() << "PASS merge directions, undo, redo, side saves, conflicts and protected targets";
  };
