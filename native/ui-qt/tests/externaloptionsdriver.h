  uiCmd["external-options-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    if (args.first()=="create") {
      const auto program=exteditor::quoteIfNeeded((root+"/test editor").toStdString());
      saveEditors({{exteditor::External,program,"*.txt","\"two words\" !.!",false,true},
        {exteditor::External,program,"*.bin","\"two words\" !.!"},
        {exteditor::External,"/opt/Mock.app","*.app","--option",true}});
      qInfo()<<"PASS saved editor options";
      return;
    }
    const auto editors=loadEditors();
    require(editors.size()==3 && editors[0].text && !editors[1].text && editors[2].separate,"options persist");
    std::string program,error;
    std::vector<std::string> params;
    require(exteditor::launch(editors[2],"/a b",true,program,params,&error) &&
      params==std::vector<std::string>{"-n","-a","/opt/Mock.app","/a b","--args","--option"},"mac instance");
    require(!exteditor::launch(editors[2],"/a b",false,program,params,&error),"unsupported");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    right->navigate("/");
    right->onActivated();
    for (int i:{0,1}) {
      const QString name=i?"bin space '& $.bin":"text space '& $.txt";
      editOutside(name,editors[i]);
      QElapsedTimer timeout;
      timeout.start();
      bool done=false;
      while (!done && timeout.elapsed()<8000) {
        QApplication::processEvents();
        QThread::msleep(20);
        QFile remote(root+"/right/"+name);
        done=remote.open(QIODevice::ReadOnly) && remote.readAll()==
          (i?QByteArray("abc\r\nnew\n"):QByteArray("abc\r\nnew\r\n"));
      }
      require(done,"watcher publishes expected bytes");
      uiCmd.at("waitidle")({});
    }
    qInfo()<<"PASS separate instance args, remote text roundtrip and binary preservation";
  };
