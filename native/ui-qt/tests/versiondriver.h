  uiCmd["versions-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    gConfirmOverwrite=false;
    for (auto *panel : {left,right}) {
      bool remote=panel==right;
      auto base=remote ? QString() : root+"/local";
      auto physical=remote ? root+"/right" : base;
      auto key=versions::scope(remote);
      require(!versions::Backup(remote).enabled(),"off by default");
      auto configure=[&]{
        QTimer::singleShot(0,&window,[&] {
          auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          d->findChild<QCheckBox*>()->setChecked(true);
          d->findChild<QLineEdit*>()->setText(base+"/versions");
          d->findChild<QSpinBox*>()->setValue(2);
          d->findChild<QPushButton*>("saveVersions")->click();
          d->accept();
        });
        versions::manage(&window,remote);
      };
      configure();
      auto read=[&](QString path) {
        QFile file(path);
        require(file.open(QIODevice::ReadOnly),"read");
        return file.readAll();
      };
      auto target=base+"/a/file";
      auto file=physical+"/a/file";
      panel->onActivated();
      panel->navigate(base+"/a");
      panel->selectNames({"file"});
      editFile(true);
      auto editor=lastEditor();
      require(editor && editor->text()=="original","open");
      for (QString value : {"one","two","three"}) {
        editor->setText(value);
        require(editor->save(),"versioned save");
      }
      auto list=versions::ids(key);
      require(list.size()==2 && read(file)=="three","retention");
      auto r=versions::Record::read(key,list.first());
      require(r.target==target && r.size==3 && !r.time.isEmpty(),"metadata");
      require(versions::restore(&window,remote,r,base+"/separate") && read(physical+"/separate")=="one","separate");
      require(!versions::restore(&window,remote,r,base+"/separate"),"keep existing");
      QTimer confirm;
      QObject::connect(&confirm,&QTimer::timeout,&window,[&]{
        auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!box) return;
        confirm.stop();
        require(box->defaultButton()==box->button(QMessageBox::Cancel),"restore default");
        box->button(QMessageBox::Yes)->click();
      });
      confirm.start(5);
      require(versions::restore(&window,remote,r,target) && read(file)=="one","restore");
      auto current=versions::Record::read(key,versions::ids(key).last());
      require(current.hash==editguard::digest("three"),"restore backed up prior");
      editor->close();
      auto src=root+(remote ? "/upload/file" : "/copy/file");
      submit({src},base+"/b",false,remote,false);
      uiCmd.at("waitidle")({});
      require(read(physical+"/b/file")=="new" && versions::ids(key).size()==3,"same basename in another folder");
      submit({root+(remote?"/moveRemote/new":"/moveLocal/new")},base+"/b",false,remote,true);
      uiCmd.at("waitidle")({});
      require(read(physical+"/b/new")=="moving" && versions::ids(key).size()==3,"new target no version");
      require(!versions::Backup(remote).take(current.copy),"no recursive version");
      const auto count=versions::ids(key).size();
      gConfirmOverwrite=true;
      QTimer skip;
      QObject::connect(&skip,&QTimer::timeout,&window,[&] {
        auto dialog=QApplication::activeModalWidget();
        if (dialog && dialog->objectName()=="overwrite") dialog->findChild<QPushButton*>("skipButton")->click();
      });
      skip.start(5);
      submit({src},base+"/b",false,remote,false);
      uiCmd.at("waitidle")({});
      skip.stop();
      gConfirmOverwrite=false;
      require(versions::ids(key).size()==count,"skip conflict");
      const auto stored=remote ? root+"/right"+current.copy : current.copy;
      QFile damage(stored);
      const auto original=read(stored);
      require(damage.open(QIODevice::WriteOnly) && damage.write("X")==1,"damage fixture");
      damage.close();
      require(!versions::restore(&window,remote,current,base+"/badcopy") && !QFileInfo::exists(physical+"/badcopy"),"reject damaged version");
      require(damage.open(QIODevice::WriteOnly) && damage.write(original)==original.size(),"restore fixture");
      damage.close();
      QSettings().setValue(key+"directory",base+"/missing");
      panel->navigate(base+"/a");
      panel->selectNames({"file"});
      editFile(true);
      editor=lastEditor();
      editor->setText("blocked");
      require(!editor->save() && read(file)=="one" && editor->isModified(),"backup failure");
      configure();
      if (remote) {
        QFile denied(root+"/.write-fail");
        require(denied.open(QIODevice::WriteOnly),"denied");
        denied.close();
        require(!editor->save() && read(file)=="one","no rights");
        denied.remove();
      }
      require(editor->save(),"successful retry");
      editor->close();
      require(versions::ids(key).size()==3,"retain per path");
    }
    qInfo() << "PASS versions local and SFTP, retention, recovery, conflict, failure, retry and queue";
  };
