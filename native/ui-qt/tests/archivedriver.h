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
    const auto protectedFolder=root+"/extracted";
    require(protectedPaths::save(true,protectedFolder,true,false),"protect extraction");
    require(!extract(&window,id,root,{"clean.tar.gz"}) && call(&window,id,q)==preview,
            "protected extraction leaves archive and directory unchanged");
    require(protectedPaths::save(true,protectedFolder,true,true),"unprotect extraction");
    require(extract(&window,id,root,{"clean.tar.gz"}) && seen==3,"confirm extraction");
    dialogs.stop();
    right->selectNames({"large.tar.gz"});
    const auto initial=right->path();
    require(right->selectedItems()==QStringList{"large.tar.gz"},"fixture selection");
    q={{"root",root},{"op","browse"},{"archive","broken.tar.gz"}};
    require(state()=="failed","invalid compression");
    QTimer cancel;
    bool stopped=false;
    QObject::connect(&cancel,&QTimer::timeout,[&]{
      if (auto *dlg=qobject_cast<QProgressDialog*>(QApplication::activeModalWidget())) {
        cancel.stop();
        dlg->findChild<QPushButton*>()->click();
        stopped=true;
      }
    });
    cancel.start(1);
    q["archive"]="large.tar.gz";
    require(state()=="cancelled" && stopped,"cancel index");
    int stage=0;
    QTimer navigate;
    const auto home=qEnvironmentVariable("SYNC_ROOT");
    QObject::connect(&navigate,&QTimer::timeout,[&]{
      auto *widget=QApplication::activeModalWidget();
      if (auto *msg=qobject_cast<QMessageBox*>(widget)) {
        require(stage==2 && msg->text().contains("changed"),"stale list");
        stage++;
        msg->accept();
        return;
      }
      if (!widget || !widget->findChild<QTreeWidget*>()) return;
      auto *tree=widget->findChild<QTreeWidget*>();
      auto edits=widget->findChildren<QLineEdit*>();
      auto buttons=widget->findChildren<QPushButton*>();
      if (stage==0) {
        require(tree->topLevelItemCount()==2,"implicit folders");
        tree->itemActivated(tree->topLevelItem(0),0);
        require(tree->topLevelItemCount()==2001 && edits.first()->text()=="/first","open folder");
        buttons.first()->click();
        require(tree->topLevelItemCount()==2,"back");
        edits.first()->setText("/second");
        edits.first()->returnPressed();
        require(tree->topLevelItemCount()==1 && tree->topLevelItem(0)->text(2)=="7","path bar");
        edits.last()->setText("data");
        require(tree->topLevelItemCount()==2 && tree->topLevelItem(0)->text(0)!=tree->topLevelItem(1)->text(0),"distinct paths");
        edits.last()->setText("second/data");
        require(tree->topLevelItemCount()==1,"path filter");
        QFile signal(home+"/change");
        require(signal.open(QIODevice::WriteOnly),"signal");
        stage=1;
      } else if (stage==1 && QFile::exists(home+"/changed")) {
        stage=2;
        QTimer::singleShot(0,buttons.at(1),&QPushButton::click);
      }
    });
    navigate.start(30);
    browse(&window,id,root,right->selectedItems());
    navigate.stop();
    require(stage==3 && right->path()==initial && right->selectedItems()==QStringList{"large.tar.gz"},"restore context");
    qInfo()<<"PASS archive navigation, filtering, 2002 entries, stale view, cancellation and selection";
    qInfo()<<"PASS archive preview cancel conflicts links extraction";
    qInfo()<<"PASS tar.gz preview cancel publish conflicts rights";
  };
