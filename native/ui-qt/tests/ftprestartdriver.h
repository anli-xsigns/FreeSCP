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
    require(!engine::parallelSupported(),"one connection");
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
    qInfo()<<"PASS restart"<<args.first();
  };
