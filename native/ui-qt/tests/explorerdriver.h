  uiCmd["explorer-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const bool initial=args.first()=="initial";
    require(explorer->isChecked()!=initial,"startup preference");
    if (!initial) explorer->setChecked(false);
    splitter->setSizes({450,650});
    QApplication::processEvents();
    const auto before=splitter->sizes();
    auto root=qEnvironmentVariable("SYNC_ROOT");
    QDir().mkpath(root+"/source/sub");
    QDir().mkpath(root+"/destination");
    QFile f(root+"/source/item");
    require(f.open(QIODevice::WriteOnly),"fixture");
    QFile::remove(root+"/chosen/item");
    f.write("test");
    f.close();
    left->navigate(root+"/source");
    right->navigate(root+"/destination");
    left->onActivated();
    explorer->setChecked(true);
    require(!left->isHidden() && right->isHidden() && left->treeVisible(),"left side");
    for(auto *action : bothPanels) require(!action->isEnabled(),"disabled pair action");
    auto tree=left->findChild<QTreeView*>();
    auto verify=[&](QString path) {
      require(tree && tree->currentIndex().data(Qt::UserRole+1).toString()==path &&
              left->path()==path && right->path()==root+"/destination","tree and history");
    };
    verify(root+"/source");
    auto *bar=dynamic_cast<BookmarkBar*>(left->layout()->itemAt(2)->widget());
    require(bar!=nullptr,"bookmark bar");
    bar->visit(root+"/source/sub",bookmarkScope(left));
    verify(root+"/source/sub");
    left->goBack(); verify(root+"/source");
    left->goForward(); verify(root+"/source/sub");
    left->goBack();
    left->selectNames({"item"});
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      require(d && d->findChild<QLabel*>("destinationEndpoint") &&
              d->findChild<QLineEdit*>()->text()==right->path(),"explicit transfer target");
      d->reject();
    });
    doCopy();
    require(nextJob==0,"cancel transfer");
    const auto chosen=root+"/chosen";
    QDir().mkpath(chosen);
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      d->findChild<QLineEdit*>()->setText(chosen);
      d->accept();
    });
    doCopy();
    uiCmd.at("waitidle")({});
    require(QFileInfo::exists(chosen+"/item") && right->path()==root+"/destination","chosen target");
    otherSide->trigger();
    require(right->treeVisible() && left->isHidden() && active==right,"other side");
    explorer->setChecked(false);
    QApplication::processEvents();
    require(!left->isHidden() && !right->isHidden() && !left->treeVisible() && !right->treeVisible() &&
            splitter->sizes()==before && tbCompare->isEnabled(),"commander restoration");
    if (initial) explorer->setChecked(true);
    qInfo()<<"PASS Explorer history, bookmarks, target, splitter and restart"<<initial;
  };
