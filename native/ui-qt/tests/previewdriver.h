  uiCmd["sidebar-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto wait=[](int ms) {
      QEventLoop loop;
      QTimer::singleShot(ms,&loop,&QEventLoop::quit);
      loop.exec();
    };
    auto text=[&] {
      auto *t=previewDock->findChild<QPlainTextEdit*>();
      return t && t->isReadOnly()?t->toPlainText():QString();
    };
    window.resize(1700,900);
    if (args.first()=="restart") {
      wait(300);
      require(previewDock->isVisible() && qAbs(previewDock->width()-QSettings().value("savedWidth").toInt())<5,"restore width");
      previewDock->close();
      return;
    }
    require(!previewDock->isVisible(),"hidden by default");
    require(left->navigate(root+"/right/data"),"local");
    window.activateWindow();
    wait(150);
    left->view()->setFocus();
    left->onActivated();
    left->selectNames({"text.txt"});
    auto *focus=QApplication::focusWidget();
    previewDock->toggleViewAction()->trigger();
    wait(220);
    require(text()=="Grüße" && QApplication::focusWidget()==focus,"local focus");
    left->selectNames({"text.txt","large.txt"});
    wait(130);
    require(text().isEmpty(),"multi");
    left->selectNames({"sub"});
    wait(130);
    require(text().isEmpty(),"directory");
    left->selectNames({"bad.bin"});
    wait(130);
    require(text().isEmpty(),"unsupported");
    previewDock->close();
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.protocol=engine::Protocol::Sftp;
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    right->navigate("/data");
    right->onActivated();
    right->selectNames({"text.txt"});

    wait(650);
    QFile start(root+"/start");
    require(start.open(QIODevice::WriteOnly),"start");
    start.close();
    right->view()->setFocus();
    right->onActivated();
    previewDock->show();
    right->selectNames({"large.txt"});
    wait(70);
    right->selectNames({"text.txt"});
    wait(850);
    require(text()=="Grüße","debounced SFTP");
    QTimer timer;
    bool stopped=false;
    QObject::connect(&timer,&QTimer::timeout,&window,[&]{
      if (QFile::exists(root+"/reading") && !stopped) {
        stopped=true;
        previewDock->findChild<QPushButton*>()->click();
      }
    });
    timer.start(1);
    right->selectNames({"large.txt"});
    wait(1400);
    timer.stop();
    require(stopped && text().isEmpty(),"cancel remote");
    window.resizeDocks({previewDock},{388},Qt::Horizontal);
    wait(200);
    require(qAbs(previewDock->width()-388)<5,"resize");
    require(QSettings().value("previewDock/width").toInt()==388,"persist width");
    QSettings().setValue("savedWidth",previewDock->width());
    qInfo("PASS sidebar");
  };
  uiCmd["preview-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.protocol=engine::Protocol::Sftp;
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    right->navigate("/data");
    right->onActivated();
    right->selectNames({"text.txt"});
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    QFile start(root+"/start");
    require(start.open(QIODevice::WriteOnly),"start");
    start.close();
    auto temps = [] { return QDir(QDir::tempPath()).entryList({"freescp-preview-*"},QDir::Dirs); };
    bool seen = false;
    int mode=0;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,&window,[&] {
      auto dialog = QApplication::activeModalWidget();
      if (!dialog) return;
      if (dialog->objectName()=="preview") {
        require(!mode,"no stale preview");
        auto text=dialog->findChild<QPlainTextEdit*>();
        require(text && text->isReadOnly() && text->toPlainText()=="Grüße","read only");
        auto dirs = temps();
        require(dirs.size()==1,"private staging");
        auto path = QDir::tempPath()+"/"+dirs.first()+"/text.txt";
        require(!(QFileInfo(path).permissions() & QFile::WriteOwner) && !watcher->files().contains(path),"not watched");
        seen=true;
        static_cast<QDialog*>(dialog)->reject();
      } else if (auto progress=qobject_cast<QProgressDialog*>(dialog)) {
        if (!mode || seen || !QFile::exists(root+"/reading")) return;
        seen=true;
        if (mode==1) progress->cancel();
        else right->selectNames({"text.txt"});
      }
    });
    timer.start(0);
    for (; mode<3; ++mode) {
      QFile::remove(root+"/reading");
      seen=false;
      right->selectNames({mode ? "large.txt" : "text.txt"});
      doPreview();
      require(seen && temps().isEmpty(),"preview cleanup");
    }
    qInfo() << "PASS remote preview, cancellation and selection change";
  };
