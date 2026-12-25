  uiCmd["editguard-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto write=[&](QString path,QByteArray value){
      QFile f(path);
      auto time=QFileInfo(path).lastModified();
      require(f.open(QIODevice::WriteOnly) && f.write(value)==value.size() && f.flush(),"write");
      if (time.isValid()) require(f.setFileTime(time,QFileDevice::FileModificationTime),"timestamp");
    };
    auto read=[&](QString path){
      QFile f(path);
      require(f.open(QIODevice::ReadOnly),"read");
      return f.readAll();
    };
    for (auto pane : {left,right}) {
      const auto target=root+(pane==right ? "/right/" : "/local/")+"note.txt";
      pane->navigate(pane==right ? "/" : root+"/local");
      pane->onActivated();
      pane->selectNames({"note.txt"});
      editFile(true);
      auto editor=lastEditor();
      require(editor && editor->text()=="base","start");
      editor->setText("mine");
      write(target,"peer");
      auto choose=[&](QString action,bool changed=false) {
        int calls=0;
        QTimer timer;
        QObject::connect(&timer,&QTimer::timeout,&window,[&] {
          auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          if (!box) return;
          require(box->objectName()=="editConflict" && box->text().contains("note.txt"),"conflict details");
          ++calls;
          if (changed && calls==1) write(target,"more");
          if (action=="cancel" || calls>1) box->reject();
          else box->findChild<QPushButton*>(action)->click();
        });
        timer.start(5);
        auto saved=editor->save();
        require(calls==(changed ? 2 : 1),"decision rechecked");
        return saved;
      };
      require(!choose("cancel") && editor->text()=="mine" && read(target)=="peer","cancel");
      require(!choose("keepCopy") && read(target)=="peer","copy");
      require(!choose("replaceTarget",true) && read(target)=="more","second conflict");
      require(!choose("reloadTarget") && editor->text()=="more" && !editor->isModified(),"reload");
      editor->setText("mine");
      require(editor->save() && read(target)=="mine","baseline after reload");
      require(QFile::remove(target),"external deletion");
      editor->setText("recreated");
      require(choose("replaceTarget") && read(target)=="recreated","create after deletion");
      if (pane==right) {
        editor->setText("retained");
        write(root+"/.read-fail","1");
        require(!choose("cancel") && read(target)=="recreated","unavailable");
        QFile::remove(root+"/.read-fail");
        write(root+"/.write-fail","1");
        require(!editor->save() && editor->isModified() && editor->text()=="retained","failed upload");
        QFile::remove(root+"/.write-fail");
        require(read(target)=="recreated","old target after failed upload");
        write(root+"/.race","1");
        require(!editor->save() && read(target)=="concurrent","late modification during staging");
        require(choose("replaceTarget") && read(target)=="retained","retry after new decision");
      }
      editor->close();
    }
    right->onActivated();
    auto path=fileForOutside("external.txt","Open");
    require(!path.isEmpty(),"working file");
    write(path,"external");
    reupload(path);
    reupload(path);
    uiCmd.at("waitidle")({});
    require(read(root+"/right/external.txt")=="external","single upload");
    write(root+"/right/external.txt","outside");
    QTimer timer;
    bool conflict=false;
    QObject::connect(&timer,&QTimer::timeout,&window,[&] {
      if (auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
        conflict=true;
        box->reject();
      }
    });
    timer.start(5);
    write(path,"edited");
    reupload(path);
    uiCmd.at("waitidle")({});
    require(conflict && read(path)=="edited","watcher conflict");
    qInfo() << "PASS local and SFTP conflicts, second change, reload, recovery, failure, watcher";
  };
