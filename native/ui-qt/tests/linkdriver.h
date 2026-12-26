  uiCmd["link-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto signal=[&](QString name) {
      QFile f(root+"/"+name);
      require(f.open(QIODevice::WriteOnly),"link marker");
    };
    for (auto invalid:{"http://host","sftp://x:secret@host/","ftp://x%3Ap@host/",
                        "ftp://host/%0d%0aDELE","ftp://host:0","sftp://host?cmd=rm","sftp:///"})
      require(!connectionLinks::parse(QUrl(invalid,QUrl::StrictMode)),"reject");
    const auto example=connectionLinks::parse(QUrl("sftp://user@host/a%20b/%C3%A4"));
    require(example && example->port==22 && example->remoteDir==u8"/a b/ä","decode");
    signal("started");
    QFile credentials(root+"/server");
    require(credentials.open(QIODevice::ReadOnly),"fixture");
    const auto password=QString::fromUtf8(credentials.readAll());
    int dialogs=0;
    QTimer respond;
    QObject::connect(&respond,&QTimer::timeout,&window,[&] {
      auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!dialog || dialog->objectName()=="connectWindow") return;
      require(dialog->objectName()=="connectionLink","target preview");
      const auto user=dialog->findChild<QLineEdit*>("linkUser");
      const auto pass=dialog->findChild<QLineEdit*>("linkPassword");
      require(user && pass && pass->text().isEmpty(),"no inline password");
      QString text;
      for (auto label:dialog->findChildren<QLabel*>()) text+=label->text();
      if (++dialogs==1) {
        require(text.contains("SFTP") && user->text()=="test" && text.contains("/a b"),"SFTP");
      } else if (dialogs==2) {
        dialog->reject();
        signal("cancel");
        return;
      } else {
        require(dialogs==3 && text.contains("without encryption") && user->text().isEmpty(),"FTP");
        user->setText("test");
      }
      pass->setText(password);
      dialog->accept();
    });
    respond.start(70);
    QElapsedTimer timeout;
    timeout.start();
    while (timeout.elapsed()<60000) {
      QApplication::processEvents(QEventLoop::AllEvents,40);
      if (tabSessions.size()==1 && right->path()=="/a b" && !QFile::exists(root+"/first")) signal("first");
      if (tabSessions.size()==2 && right->path()=="/ftp folder") break;
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    require(dialogs==3 && tabSessions.size()==2 && !nextJob && right->path()=="/ftp folder","two tabs");
    signal("complete");
  };
