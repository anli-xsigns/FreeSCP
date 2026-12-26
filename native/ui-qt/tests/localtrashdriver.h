  uiCmd["local-trash-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    require(QFileInfo(root+"/.sync-test").isFile(),"isolated profile");
    const auto dir=root+"/data";
    require(QDir().mkdir(dir) && QDir().mkdir(dir+"/folder"),"fixtures");
    auto create=[&](QString name){
      QFile f(dir+"/"+name);
      require(f.open(QIODevice::NewOnly|QIODevice::WriteOnly) && f.write("abc")==3,"fixture");
    };
    create("folder/child");
    create("single");
    create("finder-217.txt");
    create("target");
    require(QFile::link(dir+"/target",dir+"/link"),"link");
    left->navigate(dir);
    left->onActivated();
    left->selectNames({"single"});
    gConfirmDelete=true;
    doDelete();
    gConfirmDelete=false;
    deletePermanently();
    require(QFile::exists(dir+"/single"),"cancel and separate permanent confirmation");
    left->selectNames({"single","folder"});
    doDelete();
    require(!QFile::exists(dir+"/single") && !QFile::exists(dir+"/folder") &&
            !left->entryNamed("single") && undoAction->isEnabled(),"trashed");
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *rows=d->findChild<QTreeWidget*>();
      require(rows && rows->topLevelItemCount()==2,"receipts");
      for (int i=0;i<2;++i) {
        const auto path=rows->topLevelItem(i)->text(0);
        qInfo()<<"trash receipt"<<path;
        require(QFile::exists(path),"present in trash");
      }
      d->findChild<QPushButton*>("undoFiles")->click();
      d->reject();
    });
    undoAction->trigger();
    require(QFile::exists(dir+"/single") && QFile::exists(dir+"/folder/child"),"FreeSCP restore");
    left->selectNames({"single"});
    QFile fixture(dir);
    auto permissions=fixture.permissions();
    require(fixture.setPermissions(QFile::ReadOwner|QFile::ExeOwner),"restrict test folder");
    doDelete();
    require(fixture.setPermissions(permissions) && QFile::exists(dir+"/single"),"permission failure retains file");
    left->selectNames({"link","finder-217.txt"});
    doDelete();
    require(!QFileInfo(dir+"/link").isSymLink() && QFile::exists(dir+"/target") &&
            !QFile::exists(dir+"/finder-217.txt"),"link itself only");
    qInfo()<<"PASS local trash, links, cancellation and FreeSCP restore";
  };
