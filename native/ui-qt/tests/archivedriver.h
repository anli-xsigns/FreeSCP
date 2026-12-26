  uiCmd["archive-test"]=[&](const QStringList &args) {
    using syncTest::require;
    const bool shell=args.first()=="scp";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.protocol=shell?engine::Protocol::Scp:engine::Protocol::Sftp;
    require(connectWith(o),"resource fixture");
    using namespace serverArchive;
    const int id=engine::activeSessionId();
    const QString root="/home/test";
    const QStringList files{"folder","- $ ' name"};
    QJsonObject q{{"root",root},{"files",QJsonArray::fromStringList(files)},{"target","archive.tar.gz"},{"op","probe"}};
    auto state=[&]{return call(&window,id,q)["state"].toString();};
    if (!shell) {
      require(state().isEmpty(),"SFTP without shell");
      qInfo()<<"PASS no shell";
      return;
    }
    require(state()=="ready","archive support");
    QTimer interact;
    int step=0;
    QObject::connect(&interact,&QTimer::timeout,[&]{
      auto *widget=QApplication::activeModalWidget();
      if (auto *name=qobject_cast<QInputDialog*>(widget)) name->accept();
      if (auto *box=qobject_cast<QMessageBox*>(widget)) {
        require(box->text().contains("folder") && box->text().contains("archive.tar.gz"),"preview");
        box->button(step++==0?QMessageBox::Cancel:QMessageBox::Ok)->click();
      }
    });
    interact.start(20);
    require(!create(&window,id,root,files) && state()=="ready","cancel");
    require(create(&window,id,root,files) && step==2,"publish");
    interact.stop();
    require(state()=="exists","conflict");
    q["op"]="create";
    require(state()=="exists","no overwrite");
    q["target"]="other.tar.gz";
    q["files"]=QJsonArray{"locked"};
    require(state()=="failed","permissions");
    q={{"root",root},{"op","preview"},{"target","extracted"},{"archive","archive.tar.gz"}};
    require(state()=="failed","reject links");
    q["archive"]="clean.tar.gz";
    q["target"]="blocked";
    require(state()=="failed","reject destination link");
    q["target"]="extracted";
    auto preview=call(&window,id,q);
    require(preview["items"].toArray().size()==3 && preview["skips"].toArray().size()==1,"preview conflicts");
    QTimer dialogs;
    int seen=0;
    QObject::connect(&dialogs,&QTimer::timeout,[&] {
      auto *widget=QApplication::activeModalWidget();
      if (auto *name=qobject_cast<QInputDialog*>(widget)) name->accept();
      else if (auto *dlg=qobject_cast<QDialog*>(widget)) {
        if (auto *list=dlg->findChild<QPlainTextEdit*>()) {
          require(list->toPlainText().contains("folder/data"),"contents");
          if (seen++==0) dlg->reject(); else dlg->accept();
        }
      }
    });
    dialogs.start(20);
    require(!extract(&window,id,root,{"clean.tar.gz"}),"cancel preview");
    require(call(&window,id,q)==preview,"preview unchanged");
    require(extract(&window,id,root,{"clean.tar.gz"}) && seen==2,"confirm extraction");
    dialogs.stop();
    qInfo()<<"PASS archive preview cancel conflicts links extraction";
    qInfo()<<"PASS tar.gz preview cancel publish conflicts rights";
  };
