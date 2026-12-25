  uiCmd["duplicate-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const bool shell=args.first()=="scp";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=shell ? engine::Protocol::Scp : engine::Protocol::Sftp;
    require(connectWith(o),"test connection");
    const bool direct = engine::remoteCapable(engine::Capability::RemoteCopy);
    require(direct == (args.first() != "relay"), "server capability");
    for (bool remote : {false,true}) {
      const QString base = remote ? (shell ? "/home/test" : "/") : qEnvironmentVariable("SYNC_ROOT")+"/local";
      auto src = QDir(base).filePath("data");
      auto *panel = remote ? right : left;
      panel->navigate(base);
      panel->onActivated();
      panel->selectNames({"data"});
      bool inspected = false;
      QTimer::singleShot(0,&window,[&] {
        auto d = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && d->findChild<QLineEdit*>("name")->text()=="data copy","proposal");
        require(d->findChild<QLineEdit*>("target")->text()==base,"target");
        for (auto label : d->findChildren<QLabel*>()) if (label->text().contains(src)) inspected = true;
        d->reject();
      });
      doCopyOrMoveWithin(false);
      require(inspected,"source path");
      auto run = [&](QString dir, QString name) { return duplicateTree(&window,src,dir,name,remote); };
      require(!run(base,"data").isEmpty() && !run(src,"nestedCopy").isEmpty(),"reject overlap");
      QTimer prompt;
      bool accept = false;
      QObject::connect(&prompt,&QTimer::timeout,&window,[&] {
        auto box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!box) return;
        require(box->text().contains("private temporary"),"relay prompt");
        prompt.stop();
        box->button(accept ? QMessageBox::Yes : QMessageBox::Cancel)->click();
      });
      auto consent = [&](bool yes) {
        if (!remote || direct) return;
        accept = yes;
        prompt.start(1);
      };
      if (remote && !direct) {
        consent(false);
        require(run(base,"decline").contains("Cancelled"),"reject relay");
      }
      consent(true);
      QTimer stop;
      QObject::connect(&stop,&QTimer::timeout,&window,[&] {
        for (auto d : window.findChildren<QProgressDialog*>()) if (d->isVisible()) d->cancel();
      });
      stop.start(0);
      auto abort = run(base,"abort");
      stop.stop();
      qInfo() << "abort" << remote << abort;
      require(abort.contains("Cancelled"),"stop");
      if (remote && !direct) {
        consent(true);
        QTimer interrupt;
        QObject::connect(&interrupt,&QTimer::timeout,&window,[&] {
          if (QDir(QDir::tempPath()).entryList({"freescp-duplicate-*"}, QDir::Dirs).isEmpty()) return;
          for (auto d : window.findChildren<QProgressDialog*>()) d->cancel();
        });
        interrupt.start(0);
        require(run(base,"partial").contains("Cancelled"),"stop during relay");
      }
      consent(true);
      const auto result = run(base,"copy");
      qInfo() << "result" << remote << direct << result;
      require(result.contains("loop"),"link reported");
      consent(true);
      QTimer choose;
      QObject::connect(&choose,&QTimer::timeout,&window,[&] {
        auto dialog = QApplication::activeModalWidget();
        if (dialog && dialog->objectName()=="overwrite") dialog->findChild<QPushButton*>("skipButton")->click();
      });
      choose.start(10);
      require(run(base,"existing").contains("Skipped"),"skip");
    }
    qInfo() << "PASS duplicate" << shell << direct;
  };
