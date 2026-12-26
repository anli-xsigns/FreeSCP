  uiCmd["checksum-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const bool shell=args.first()=="scp";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=shell ? engine::Protocol::Scp : engine::Protocol::Sftp;
    require(connectWith(o),"test connection");
    require(engine::serverSha256Supported()==shell,"server capability");
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    left->navigate(root+"/local");
    right->navigate(shell ? "/home/test" : "/");
    for (bool remote:{false,true}) {
      storage::Progress state;
      const QString path=remote?right->path():left->path();
      const auto sample=storage::measure(path,remote,shell && remote,state);
      const auto candidates=storage::candidates(sample,remote);
      require(candidates.size()==4,"exclude hardlink and singleton sizes");
      for (const auto &file:candidates) require(file.meta.size==3,"logical size buckets");
      for (bool consent:{false,true}) {
        if (!consent && remote && shell) continue;
        bool asked=false,shown=false;
        QTimer responses;
        QObject::connect(&responses,&QTimer::timeout,&window,[&] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          if (!d || qobject_cast<QProgressDialog*>(d)) return;
          if (auto *box=qobject_cast<QMessageBox*>(d)) {
            require(box->text().contains("3 bytes") && !box->text().contains("/large"),"only candidates");
            asked=true;
            box->button(consent?QMessageBox::Yes:QMessageBox::Cancel)->click();
            return;
          }
          auto *list=d->findChild<QListWidget*>();
          require(list && list->count()==(remote?3:2),"matching SHA-256 only");
          for (int i=0;i<list->count();++i) require(!list->item(i)->text().contains("different"),"one differing byte");
          shown=true;
          d->accept();
        });
        responses.start(3);
        auto result=storage::duplicates(&window,sample,remote);
        require(asked==(!remote || !shell) && shown==consent && result.path.isEmpty()!=consent,"duplicate consent and selection");
      }
      qInfo()<<"PASS duplicate candidates, hardlinks, one-byte difference and consent"<<remote<<shell;
    }
    auto test = [&](QString name, QString expected, bool both, int action=0) {
      right->onActivated();
      left->selectNames({name});
      right->selectNames({name});
      bool result=false,asked=false,interrupted=false;
      QTimer timer;
      QObject::connect(&timer,&QTimer::timeout,&window,[&] {
        auto dialog=QApplication::activeModalWidget();
        if (!dialog) return;
        if (auto box=qobject_cast<QMessageBox*>(dialog)) {
          require(box->text().contains("bytes") && box->text().contains("Download")==!shell,"read consent");
          asked=true;
          box->button(action==1 ? QMessageBox::Cancel : QMessageBox::Yes)->click();
        } else if (auto progress=qobject_cast<QProgressDialog*>(dialog)) {
          if (interrupted || action<2) return;
          interrupted=true;
          if (action==2) progress->reject();
          if (action==3) {
            QFile file(root+"/local/"+name);
            require(file.open(QIODevice::Append) && file.write("x")==1,"mutate fixture");
          }
        } else if (dialog->objectName()=="checksumResult") {
          auto output=dialog->findChild<QPlainTextEdit*>();
          auto text=output->toPlainText();
          qInfo() << "checksum" << name << action << text.right(76);
          require(output->isReadOnly() && text.contains(expected) && text.contains(name),"digest result");
          if (expected=="Incomplete") require(!text.contains("Identical") && !text.contains("Different"),"no comparison");
          result=true;
          static_cast<QDialog*>(dialog)->accept();
        }
      });
      timer.start(2);
      doChecksum(both);
      require(result==(action!=1) && asked==(!shell || both),"dialog flow");
    };
    test("empty","e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",false);
    test("abc","ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",false);
    test("large",qEnvironmentVariable("EXPECTED"),false);
    test("large","Identical",true);
    test("changed","Different",true);
    test("large","",true,1);
    test("large","Incomplete",false,2);
    test("large","Incomplete",true,3);
    if (!shell) test("blocked","Incomplete",false);
    qInfo() << "PASS checksums" << shell;
  };
