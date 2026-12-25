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
