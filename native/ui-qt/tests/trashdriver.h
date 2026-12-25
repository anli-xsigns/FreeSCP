  uiCmd["trash-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const bool initial = args.first()=="first";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.protocol=engine::Protocol::Sftp;
    if (initial) require(saveSite("Trash",o),"save");
    require(loadSite("Trash",o),"load");
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"connect");
    right->navigate("/data");
    right->onActivated();
    auto trash=serverTrash();
    require(trash.available(),"SFTP");
    require(!ServerTrash("other","other").enabled(),"profile isolation");
    if (initial) {
      require(!trash.enabled() && !trash.configure("/") && !trash.configure("/missing") &&
              !trash.configure("/link"),"reject unsafe paths");
      QTimer::singleShot(0,&window,[&] {
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && d->findChild<QCheckBox*>(),"settings");
        d->findChild<QCheckBox*>()->setChecked(true);
        d->findChild<QLineEdit*>()->setText("/parent/bin");
        for (auto button : d->findChildren<QPushButton*>())
          if (button->text().contains("save")) button->click();
        d->reject();
      });
      manageTrash();
      require(trash.enabled() && !trash.put("/parent").isEmpty() &&
              !trash.put("/parent/bin").isEmpty() && !trash.put("/parent/bin/untracked").isEmpty(),"protect bin");
      gConfirmDelete=false;
      right->selectNames({"file","folder","denied"});
      doDelete();
      require(trash.ids().size()==2,"partial failure");
      require(trash.configure({}) && trash.protectedPath("/parent") &&
              trash.protectedPath("/parent/bin/untracked") && trash.configure("/parent/bin"),"protect history when disabled");
      require(!ServerTrash(transferSite(),"other").put("/data/denied").isEmpty(),"server isolation");
    } else {
      require(trash.ids().size()==2 && trash.enabled(),"persisted history");
      QString file,folder;
      for (const auto &id : trash.ids()) {
        std::string error;
        (transfer::inspectPath("/parent/bin/"+id,true,error).folder ? folder : file)=id;
      }
      require(!file.isEmpty() && !folder.isEmpty(),"stored types");
      require(!trash.restore(file).isEmpty(),"conflict");
      require(trash.put("/data/file").isEmpty() && trash.ids().size()==3,"same name");
      require(trash.restore(file,"/data/recovered").isEmpty(),"alternate path");
      require(trash.restore(folder).isEmpty(),"original path");
      require(trash.put("/data/extra").isEmpty(),"second item");
      auto purge = [&](bool yes, bool all) {
        QTimer::singleShot(0,&window,[yes] {
          auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->defaultButton()==box->button(QMessageBox::Cancel),"safe default");
          box->button(yes ? QMessageBox::Yes : QMessageBox::Cancel)->click();
        });
        require(trash.purge(&window,all ? trash.ids() : QStringList{trash.ids().first()}).isEmpty(),"purge");
      };
      purge(false,false);
      purge(false,true);
      require(trash.ids().size()==2,"cancel");
      purge(true,false);
      require(trash.ids().size()==1,"permanent");
      purge(true,true);
      require(trash.ids().isEmpty(),"empty");
    }
    qInfo() << "PASS trash" << initial;
  };
