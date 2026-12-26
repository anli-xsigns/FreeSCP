  uiCmd["terminal-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.protocol=engine::Protocol::Sftp;
    o.useAgent=false;
    require(connectWith(o),"terminal SFTP");
    auto wait=[&](auto predicate,const char *message) {
      QElapsedTimer timer;
      timer.start();
      while (!predicate() && timer.elapsed()<6000) {
        QApplication::processEvents();
        QThread::msleep(5);
      }
      if (!predicate() && embedded) {
        auto text=embedded->screen->toPlainText().replace(u8(o.password),"[redacted]");
        qInfo()<<embedded->status->text()<<text.right(250);
      }
      require(predicate(),message);
    };
    auto login=[&](int prompts) {
      integratedTerminal();
      require(embedded && embedded->running(),"ssh running");
      for (int i=0;i<prompts;++i) {
        wait([&]{return embedded->screen->toPlainText().count("password:",Qt::CaseInsensitive)>i;},"SSH password prompt");
        embedded->screen->send(QByteArray::fromStdString(o.password)+"\r");
      }
    };
    auto ready=[&] {
      wait([&]{return embedded->screen->toPlainText().contains("READY>");},"interactive ready");
      require(!embedded->screen->toPlainText().contains(u8(o.password)),"no echo");
    };
    engine::credentialsLocked=true;
    integratedTerminal();
    require(!embedded,"locked");
    engine::credentialsLocked=false;
    login(0);
    embedded->stop();
    require(!embedded->running(),"cancel terminal");
    login(1);
    ready();
    auto *screen=embedded->screen;
    require(screen->toPlainText().contains("Grüße 界") && screen->toPlainText().contains("1X3"),"cursor and unicode");
    embedded->resize(1010,610);
    wait([&]{return screen->toPlainText().contains("RESIZED");},"PTY resize");
    screen->send("x");
    wait([&]{return screen->toPlainText().contains("ACTIVE");},"program running");
    screen->send(QByteArray(1,3));
    wait([&]{return screen->toPlainText().contains("INTERRUPTED");},"interrupt");
    screen->send("!");
    wait([&]{return !embedded->running();},"transport loss");
    connOpts.tunnel=true;
    connOpts.tunnelUser="test";
    connOpts.tunnelHost="127.0.0.1";
    connOpts.tunnelPort=qEnvironmentVariableIntValue("JUMP_PORT");
    login(2);
    ready();
    embedded->stop();
    require(!embedded->running() && engine::remoteConnected(),"SFTP independent");
    std::string error;
    const auto files=engine::listRemoteDir("/",&error,true);
    require(error.empty() && !files.empty(),"SFTP after shell closure");
    connOpts.tunnel=false;
    connPort=qEnvironmentVariableIntValue("NO_SHELL");
    login(1);
    wait([&]{return !embedded->running();},"SFTP-only shell denied");
    require(!embedded->screen->toPlainText().contains("READY>"),"no local fallback");
    connPort=o.port;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    require(QFile::rename(root+"/known_hosts",root+"/good") && QFile::rename(root+"/wrong",root+"/known_hosts"),"change test key");
    login(0);
    wait([&]{return !embedded->running();},"changed key denied");
    require(embedded->screen->toPlainText().contains("HOST IDENTIFICATION HAS CHANGED"),"known host rejection");
    delete embedded.data();
    qInfo()<<"PASS terminal interactive Unicode cursor resize interrupt lock disconnect SFTP-only changed key";
  };
