  uiCmd["service-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto signal=[&](QString name) {
      QFile f(root+"/"+name);
      require(f.open(QIODevice::WriteOnly),"service fixture");
    };
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    signal("started");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    QFile credentials(root+"/server");
    require(credentials.open(QIODevice::ReadOnly),"fixture");
    o.port=credentials.readLine().trimmed().toInt();
    o.password=credentials.readLine().trimmed().toStdString();
    if (!connectWith(o)) {signal("failed"); require(false,"private SFTP");}
    signal("connected");
    int dialogs=0;
    QTimer respond;
    QObject::connect(&respond,&QTimer::timeout,&window,[&] {
      auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!dialog) return;

      if (auto *message=qobject_cast<QMessageBox*>(dialog)) {
        require(message->text().contains("existing.txt"),"conflict");
        signal("conflict");
        message->button(QMessageBox::Ok)->click();
        return;
      }
      require(dialog->objectName()=="finderUpload","preview");
      auto *list=dialog->findChild<QListWidget*>();

      require(!nextJob && list && dialog->findChild<QLineEdit*>()->text()=="/","before upload");
      if (++dialogs==1) {
        require(list->count()==1,"one file");
        dialog->reject();
        signal("cancelled");
      } else {
        require(dialogs==2 && list->count()==4,"selection");
        require(list->findItems("Skipped",Qt::MatchStartsWith).size()==1,"unreadable");
        auto *buttons=dialog->findChild<QDialogButtonBox*>();
        for (auto *button:buttons->buttons())
          if (buttons->buttonRole(button)==QDialogButtonBox::AcceptRole) { button->click(); break; }
      }
    });
    respond.start(80);
    QElapsedTimer timeout;
    timeout.start();
    while (timeout.elapsed()<45000) {
      QApplication::processEvents(QEventLoop::AllEvents,40);
      if (externalLaunch && !QFile::exists(root+"/received")) signal("received");
      if (nextJob==2 && running.isEmpty() && pendingTransfers.isEmpty()) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    require(dialogs==2 && nextJob==2 && statusOf(1)=="done" && statusOf(2)=="done","exactly once");
    signal("complete");
  };
