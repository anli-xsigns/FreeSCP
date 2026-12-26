  uiCmd["resources-test"]=[&](const QStringList &args) {
    using syncTest::require;
    const bool shell=args.first()=="scp";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.protocol=shell?engine::Protocol::Scp:engine::Protocol::Sftp;
    require(connectWith(o),"resource fixture");
    serverResources::Page page(engine::activeSessionId(),"fixture");
    int calls=0;
    const auto probe=page.factory;
    page.factory=[&]{++calls;return probe();};
    page.show();
    QApplication::processEvents();
    require(!calls,"no background query");
    auto wait=[&] {
      QElapsedTimer t;
      t.start();
      while (!page.refresh->isEnabled() && t.elapsed()<12000) {
        QApplication::processEvents();
        QThread::msleep(5);
      }
      require(page.refresh->isEnabled(),"completion");
    };
    page.refresh->click();
    wait();
    const auto result=page.text->toPlainText();
    qInfo()<<result.left(220);
    require(calls==1 && result.startsWith("fixture") && result.contains("Operating system:"),"explicit request");
    if (shell)
      require(result.contains("Linux") && result.contains("KiB total") && result.contains("KiB free") &&
              !result.contains("RAM: Not available") && !result.contains("Uptime: Not available"),"server fields");
    else require(result.contains("Not available") && engine::remoteConnected(),"restricted target independent");
    page.factory=[]() ->engine::ResourceProbe {return []{return serverResources::Lines{"CPU 4","UP 120.3","RAM 8192","FS 200 0 /test data"};};};
    page.refresh->click();
    wait();
    const auto known=page.text->toPlainText();
    require(known.contains("CPUs: 4") && known.contains("120 s") && known.contains("8192 KiB") &&
      known.contains("200 KiB total") && known.contains("0 KiB free") && known.contains("Operating system: Not available"),"partial");
    page.factory=[]() ->engine::ResourceProbe {return []{return serverResources::Lines{"OS late"};};};
    page.refresh->click();
    page.cancel->click();
    wait();
    require(page.text->toPlainText()==known,"cancel discards");
    page.refresh->click();
    page.current=[] {return false;};
    wait();
    require(page.text->toPlainText()==known,"tab changed");
    qInfo()<<"PASS explicit resources, partial, zero, cancellation, delayed reply and manual refresh"<<shell;
  };
