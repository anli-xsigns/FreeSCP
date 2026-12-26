  uiCmd["share-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto signal=[&](QString name) {
      QFile f(root+"/"+name);
      require(f.open(QIODevice::WriteOnly),"marker");
    };
    if (!QFile::exists(root+"/server")) return;
    QTemporaryDir fake, output;
    require(fake.isValid() && finderUpload::importShare(fake.path(),output).isEmpty() &&
            QFileInfo::exists(fake.path()),"reject foreign source");
    signal("started");
    if (externalLaunch) signal("early");
    QFile credentials(root+"/server");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    require(credentials.open(QIODevice::ReadOnly),"fixture");
    o.port=credentials.readLine().trimmed().toInt();
    o.password=credentials.readLine().trimmed().toStdString();
    require(connectWith(o),"private SFTP");
    signal("connected");
    int index=0;
    QStringList copies;
    QTimer respond;
    QObject::connect(&respond,&QTimer::timeout,&window,[&] {
      auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!dialog) return;
      require(dialog->objectName()=="finderUpload","shared preview");
      auto *list=dialog->findChild<QListWidget*>();
      require(!nextJob && list && list->count()==index+1,"selection");
      if (!index) {
        copies.append(list->item(0)->text());
        dialog->reject();
        ++index;
        signal("cancelled");
      } else {
        signal("preview");
        if (!QFile::exists(root+"/released")) return;
        for (int row=0;row<2;++row) copies.append(list->item(row)->text());
        auto *buttons=dialog->findChild<QDialogButtonBox*>();
        for (auto *button:buttons->buttons())
          if (buttons->buttonRole(button)==QDialogButtonBox::AcceptRole) { button->click(); break; }
      }
    });
    respond.start(100);
    QElapsedTimer t;
    t.start();
    while (t.elapsed()<70000) {
      QApplication::processEvents(QEventLoop::AllEvents,40);
      if (externalLaunch && !QFile::exists(root+"/received")) signal("received");
      if (nextJob==2 && pendingTransfers.isEmpty() && running.isEmpty() &&
          std::none_of(copies.begin(),copies.end(),[](auto p){return QFile::exists(p);})) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    require(nextJob==2 && statusOf(1)=="done" && statusOf(2)=="done","exact upload");
    for (auto &path:copies) require(!QFileInfo::exists(path),"cleanup");
    signal("complete");
  };
