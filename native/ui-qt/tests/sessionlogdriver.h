  uiCmd["session-logs-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto directory=root+"/output";
    auto &writer=sessionLogs::writer();
    auto set=[&](int level,QString dir,int keep=3) {
      sessionLogs::Options options{level,1,keep,dir};
      options.save();
      return writer.configure(options);
    };
    const auto phase=args.first();
    if (phase=="create") {
      QSettings().setValue("syncRuns/limit",17);
      require(set(0,directory),"off");
      engine::logLine("connect(SECRET_OFF)");
      require(!QFile::exists(writer.path()),"off creates no file");
      require(set(1,directory),"standard");
      engine::logLine("  info: SECRET_STANDARD");
      engine::logLine("connect(SECRET_STANDARD)");
      QFile file(writer.path());
      require(file.open(QIODevice::ReadOnly),"log");
      const auto content=file.readAll();
      require(content.contains("connection started") && !content.contains("progress"),"standard filters");
      require(set(2,directory),"diagnostic");
    } else {
      const auto options=sessionLogs::Options::load();
      require(options.level==2 && options.kib==1 && options.keep==3 &&
        options.directory==directory && !writer.error(),"retained options");
    }
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"real SFTP session");
    const auto secret="SECRET_MARKER token=abcd https://username:password@host/key -----BEGIN PRIVATE KEY-----";
    for (int i=0;i<140;++i) {
      engine::logLine(std::string("  info: ")+secret);
      engine::logLine(o.password);
    }
    log("FAILED: "+QString::fromUtf8(secret));
    require(!logView->toPlainText().contains("SECRET") && !writer.error(),"sanitized");
    const QDir folder(QFileInfo(writer.path()).path());
    require(folder.entryList({"session.log*"},QDir::Files).size()==3,"rotation count");
    if (phase=="restart") {
      int handles[2]={engine::openParallelConnection(),engine::openParallelConnection()};
      require(handles[0]>0 && handles[1]>0,"parallel sessions");
      bool sent[2]={};
      std::atomic<int> ready{0};
      std::atomic<bool> resume{false};
      std::thread uploads[2];
      writer.failReopen=true;
      for (int i=0;i<2;++i) {
        engine::setProgressSinkVia(handles[i],[&,started=false](const engine::TransferProgress &) mutable {
          if (!started) {
            started=true;
            ++ready;
            while (!resume.load()) std::this_thread::sleep_for(std::chrono::milliseconds(5));
          }
          return false;
        });
        uploads[i]=std::thread([&,i]{
          sent[i]=engine::uploadVia(handles[i],(root+"/upload"+QString::number(i)).toStdString(),"/");
        });
      }
      QElapsedTimer timer; timer.start();
      while (ready<2 && timer.elapsed()<5000) QCoreApplication::processEvents(QEventLoop::AllEvents,10);
      const bool simultaneous=ready==2;
      for (int i=0;i<50 && !writer.error();++i) engine::logLine("  info: progress");
      resume=true;
      for (auto &t:uploads) t.join();
      engine::closeParallelConnections();
      writer.failReopen=false;
      require(simultaneous && sent[0] && sent[1] && writer.error() && QDir().rmdir(writer.path()),"reopen during parallel upload");
      require(set(2,directory),"reopen after repair");
      engine::logLine("  info: repaired");
      require(!writer.error() && QFileInfo(writer.path()).size()>0,"writable again");
      require(set(1,directory,1),"shrink");
      require(folder.entryList({"session.log*"},QDir::Files).size()==1,"cleanup");
      QFile unrelated(folder.filePath("session.log.9"));
      require(unrelated.open(QIODevice::WriteOnly) && unrelated.write("foreign")==7,"foreign fixture");
      unrelated.close();
      unrelated.setPermissions(QFile::ReadOwner|QFile::WriteOwner);
      require(!set(2,directory,1) && unrelated.size()==7,"protect unrelated generation");
      require(unrelated.remove(),"fixture cleanup");
      require(!set(2,root+"/blocked") && writer.error(),"unwritable");
      std::string error;
      engine::listRemoteDir("/",&error,true);
      require(error.empty() && engine::remoteConnected(),"still usable");
      require(QSettings().value("syncRuns/limit").toInt()==17,"independent store");
    }
    qInfo()<<"PASS session logging"<<phase;
  };
