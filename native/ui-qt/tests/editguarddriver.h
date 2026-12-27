  uiCmd["draft-test"]=[&](const QStringList &args){
    using syncTest::require;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    portable::root=qEnvironmentVariable("DRAFT_VOLUME",root+"/profile");
    QSettings().setValue("editor/secureDrafts",true);
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    auto draft=[](EditorWindow *ed){
      for (auto child:ed->children()) if (auto session=dynamic_cast<drafts::Session*>(child)) return session;
      return static_cast<drafts::Session*>(nullptr);
    };
    auto original=[](QString path){
      QFile f(path);if (!f.open(QFile::ReadOnly)) return QByteArray();return f.readAll();
    };
    const auto value=QString::fromUtf8("PRIVATE-DRAFT ä\nnext");
    const auto expected=QByteArray("\xef\xbb\xbf")+"PRIVATE-DRAFT ä\r\nnext";
    if (args.first()=="seed") {
      for (auto pane:{left,right}) {
        pane->navigate(pane==right?"/":root+"/local");
        pane->onActivated();pane->selectNames({"note.txt"});editFile(true);
        auto *ed=lastEditor();
        require(ed && draft(ed),"session");
        auto *session=draft(ed);
        ed->setText("first");
        auto delay=session->remaining();
        require(delay>0 && delay<=30000,"first deadline");
        QThread::msleep(30);
        ed->setText(value);
        require(session->remaining()<delay,"continuous typing does not reset deadline");
        session->advance();
        auto path=session->data.file();
        auto saved=original(path);
        require(saved.startsWith("ED1") && !saved.contains("PRIVATE-DRAFT"),"encrypted");
        if (qEnvironmentVariableIsSet("DRAFT_VOLUME")) {
          auto storage=QStorageInfo(drafts::dir());
          require(storage.bytesTotal()>0 && storage.bytesTotal()<=32*1024*1024,"small test volume");
          auto large=session->data;large.text=QString(34*1024*1024,'x');
          require(!large.write() && original(path)==saved,"real volume full");
          qInfo()<<"PASS filesystem capacity"<<storage.bytesTotal()<<"atomic preservation";
        }
        ed->setText("later");
        qputenv("DRAFT_TEST_FULL","1");session->advance();qunsetenv("DRAFT_TEST_FULL");
        require(original(path)==saved && ed->statusBar()->currentMessage().contains("not secured"),"full disk");
        auto key=qgetenv("DRAFT_TEST_KEY");qputenv("DRAFT_TEST_KEY","");session->advance();
        require(original(path)==saved,"protected storage unavailable");
        qputenv("DRAFT_TEST_KEY",key);
      }
      require(drafts::files().size()==2,"two complete drafts");
      QFile flag(root+"/ready");require(flag.open(QFile::WriteOnly),"flag");flag.close();
      for (;;) QThread::msleep(100);
    }
    require(drafts::files().size()==2,"crash");
    drafts::Key key;
    require(key.unlock(false),"key");
    auto file=drafts::files().first();
    auto bytes=original(drafts::dir()+"/"+file);
    auto id=QFileInfo(file).baseName();
    bytes[18]=char(bytes[18]^1);
    require(drafts::crypt(false,key,id,bytes).isEmpty(),"modified envelope");
    portable::root=root+"/other";
    require(drafts::files().isEmpty(),"profile isolation");
    portable::root=qEnvironmentVariable("DRAFT_VOLUME",root+"/profile");
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,&window,[&]{
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      auto *tree=d->findChild<QTreeWidget*>();
      if (!tree) return;
      require(tree->topLevelItemCount()==2,"recovery list");
      for (int width:{520,880}) {
        d->resize(width,350);d->layout()->activate();
        d->grab().save(qEnvironmentVariable("DASH_SHOT")+"/draft"+QString::number(width)+".png");
      }
      d->reject();
    });
    timer.start(10);recoverDrafts();timer.stop();
    for (auto name:drafts::files()) {
      drafts::Record r;r.id=QFileInfo(name).baseName();
      require(r.read(key) && r.text==value && r.when.isValid() && !r.profile.isEmpty(),"complete snapshot");
      auto target=r.remote?root+"/right/note.txt":root+"/local/note.txt";
      auto before=original(target);
      editFile(true,r);
      auto *ed=lastEditor();
      require(ed && ed->isModified() && ed->text()==value && original(target)==before &&
              ed->kind().encoding==editorlogic::Encoding::Utf8Bom && ed->kind().eol==editorlogic::Eol::CrLf,"recovered");
      if (r.remote) {
        QFile flag(root+"/.write-fail");require(flag.open(QFile::WriteOnly),"marker");flag.close();
        require(!ed->save() && ed->isModified() && QFile::exists(r.file()) && original(target)==before,"upload failure");
        flag.remove();
      } else {
        QFile peer(target);
        require(peer.open(QFile::WriteOnly) && peer.write("peer")==4,"peer");peer.close();
        bool conflict=false;
        QTimer cancel;
        QObject::connect(&cancel,&QTimer::timeout,&window,[&]{
          auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          if (box && box->objectName()=="editConflict") {conflict=true;box->reject();}
        });
        cancel.start(10);
        require(!ed->save() && conflict && original(target)=="peer" && QFile::exists(r.file()),"conflict");
        cancel.stop();
        require(peer.open(QFile::WriteOnly) && peer.write(before)==before.size(),"undo peer");peer.close();
      }
      require(ed->save() && !QFile::exists(r.file()) && original(target)==expected,"save and remove");
      ed->close();
    }
    qInfo()<<"PASS encrypted local and SFTP drafts, deadline, restart, disk failure, lock, conflict, retry and format";
  };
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
