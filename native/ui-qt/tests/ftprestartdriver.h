  uiCmd["ftp-restart-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.protocol=engine::Protocol::Ftp;
    o.tls=args.first()=="ftps";
    o.user="test";
    o.password="test";
    require(connectWith(o),"FTP connection");
    require(engine::parallelSupported(),"parallel capable");
    if (args.size()>1) {
      const auto mode=args.at(1);
      const bool down=mode=="down" || mode=="cancel";
      const bool single=mode=="global" || mode=="server" || mode=="reject" || mode=="cert";
      require(gLimits.save(mode=="global"?1:2,transfer::serverKey(tabSessions[tabBar->currentIndex()].endpoint),
                           mode=="server"?1:2),"limits");
      auto state=[&](int i){return queueModel->item(i,6)->text();};
      auto until=[&](auto predicate) {
        QElapsedTimer timer;
        timer.start();
        while (!predicate() && timer.elapsed()<20000) {
          QEventLoop loop;
          QTimer::singleShot(20,&loop,&QEventLoop::quit);
          loop.exec();
        }
        qInfo()<<"queue"<<state(0)<<state(1);
        require(predicate(),"FTP queue timeout");
      };
      pauseAll->trigger();
      auto settings=engine::transferSettings();
      settings.resume=2;
      settings.speedLimitKB=512;
      for (const QString dir:{"/a","/b"}) {
        auto local=root+"/local"+dir;
        submit({(down?dir:local)+"/same"},down?local:dir,down,!down,false,false,0,&settings);
      }
      require(pendingTransfers.size()==2,"two jobs");
      resumeAll->trigger();
      qInfo()<<"started"<<state(0)<<state(1);
      require(state(0)=="active" && state(1)==(single?"waiting":"active"),"slot assignment");
      if (mode=="up" || mode=="cancel") {
        auto bytes=[&](QString dir){return QFileInfo(root+(down?"/local":"/right")+dir+"/same").size();};
        until([&]{return bytes("/a")>0 && bytes("/b")>0;});
        queueView->selectRow(0);
        pauseSelected->trigger();
        until([&]{return state(0)=="paused";});
        const auto previous=bytes("/b");
        until([&]{return bytes("/b")>previous;});
        if (mode=="cancel") cancelSelected->trigger();
        else resumeSelected->trigger();
      }
      until([&]{return !gTransferRunning.load();});
      require(state(1)=="done" && (mode=="cancel"?state(0)!="done":state(0)=="done"),"queue outcome");
      return;
    }
    for (const auto &name:QStringList{"up","down","bad","denied","again"}) {
      const auto local=root+"/local/"+name,remote="/"+name;
      transfer::Job job;
      job.source=name=="down"?remote:local;
      job.destination=name=="down"?local:remote;
      job.upload=name!="down";
      job.download=!job.upload;
      job.pause->ftp=true;
      job.session=engine::activeSessionId();
      job.size=524288;
      job.ftpOffset=65536;
      if (job.upload) job.modified=QFileInfo(local).lastModified().toMSecsSinceEpoch();
      else for (const auto &e:engine::listRemoteDir("/",nullptr,true))
        if (QString::fromStdString(e.name)==name) job.modified=e.mtimeSecs;
      if (name=="up") {
        --job.modified;
        require(job.execute(0,[]{return false;}).startsWith("failed"),"changed source");
        ++job.modified;
      }
      const auto run=[&] {
        const auto status=job.execute(0,[]{return false;});
        qInfo()<<name<<job.ftpOffset<<status;
        return status;
      };
      auto status=run();
      if (name=="again") {
        require(status.startsWith("failed"),"second interruption");
        job.ftpOffset=QFileInfo(root+"/right/again").size();
        require(job.ftpOffset>65536 && job.ftpOffset<job.size,"retained partial");
        if (!engine::remoteConnected() || engine::sessionLost()) require(connectShowing(o,true).ok,"reconnect");
        status=run();
      }
      require((name=="bad" || name=="denied")?status.startsWith("failed"):status=="done","resume outcome");
    }
    auto duplicate=[&](QString name,qint64 available=-1) {
      return duplicateTree(&window,"/up","/",name,true,true,available);
    };
    require(!duplicate("up").isEmpty(),"same path");
    require(duplicate("too-small",10).contains("space"),"low space");
    bool accept=false;
    int prompts=0;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      if (d->objectName()=="ftpDuplicate") {
        auto *box=qobject_cast<QMessageBox*>(d);
        require(box->text().contains("524288") && box->text().contains("/copy"),"target and space");
        ++prompts;
        box->button(accept?QMessageBox::Yes:QMessageBox::Cancel)->click();
      } else if (d->objectName()=="overwrite") d->findChild<QPushButton*>("skipButton")->click();
    });
    timer.start(20);
    require(!duplicate("copy").isEmpty(),"declined");
    accept=true;
    auto result=duplicate("copy");
    qInfo()<<"copy"<<result;
    require(result.isEmpty(),"verified single file");
    require(!duplicate("copy").isEmpty(),"skip");
    require(!duplicate("copy-denied").isEmpty(),"refusal");
    timer.stop();
    require(prompts==3,"three confirmations");
    qInfo()<<"PASS duplicate"<<args.first();
    qInfo()<<"PASS restart"<<args.first();
  };
