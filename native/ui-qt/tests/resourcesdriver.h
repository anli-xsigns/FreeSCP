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
    if (args.contains("capture")) {
      require(!engine::logProbe(engine::activeSessionId(),"/stream"),"no trace copy");
      qInfo()<<"PASS live log unavailable during packet recording";
      return;
    }
    if (args.contains("log")) {
      const auto home=qEnvironmentVariable("SYNC_ROOT");
      auto mark=[&](QString step) {QFile signal(home+"/"+step);require(signal.open(QIODevice::WriteOnly),"log signal");};
      auto wait=[&](auto predicate,const char *message) {
        QElapsedTimer timer;
        timer.start();
        while (!predicate() && timer.elapsed()<11000) {
          QApplication::processEvents();
          QThread::msleep(8);
        }
        require(predicate(),message);
      };
      const QString path=shell?"/home/test/stream":"/stream";
      liveLog::Viewer log(&window,engine::activeSessionId(),path);
      log.show();
      auto text=[&]{return log.output->toPlainText();};
      wait([&]{return text().contains("initial-end") || !log.pause->isEnabled();},"initial tail");
      qInfo()<<"tail"<<log.status->text()<<log.buffer.data.size()<<log.buffer.next;
      require(text().contains("initial-end") && !text().contains("initial-start") && log.buffer.data.size()==65536,"bounded tail");
      log.pause->click();
      mark("pause");
      wait([&]{return QFileInfo::exists(home+"/resume");},"paused probe");
      require(!text().contains("line-1"),"pause");
      log.pause->click();
      require(log.status->text().contains("missing"),"resume warning");
      wait([&]{return text().contains("line-1");},"append");
      mark("split");
      wait([&]{return text().contains("line-2");},"UTF-8 completion");
      require(text().count("line-1")==1 && text().endsWith("line-1 €\nline-2\n"),"ordered UTF-8 exactly once");
      log.filter->setText("line-");
      require(text()=="line-1 €\nline-2","filter");
      log.search->setText("line-");
      for (QString label:{"Next","Next","Previous"})
        for (auto *b:log.findChildren<QPushButton*>()) if (b->text()==label) b->click();
      require(log.output->textCursor().selectedText()=="line-" && log.output->textCursor().selectionStart()==0,"find both ways");
      log.filter->clear();
      mark("rotate");
      wait([&]{return text().contains("rotated-end");},"rotation");
      require(log.status->text().contains("rotated") && !text().contains("line-2"),"rotation marked");
      mark("shorten");
      wait([&]{return text()=="short\n";},"truncate");
      require(log.status->text().contains("truncated"),"truncate marked");
      log.reject();
      mark("closed");
      wait([&]{return QFileInfo::exists(home+"/done");},"closed");
      liveLog::Viewer denied(&window,engine::activeSessionId(),path+"-missing");
      denied.show();
      wait([&]{return !denied.pause->isEnabled();},"no access");
      denied.reject();
      qInfo()<<"PASS live log bounded tail pause split Unicode filter find rotation truncate missing close"<<shell;
      return;
    }
    if (shell) {
      serverResources::Series series(engine::activeSessionId());
      series.show();
      QApplication::processEvents();
      int calls=0;
      auto original=series.factory;
      series.factory=[&]{++calls;return original();};
      auto wait=[&] {
        QElapsedTimer t;
        t.start();
        while (!series.table->rowCount() && t.elapsed()<9000) {QApplication::processEvents();QThread::msleep(5);}
        require(series.table->rowCount()>0,"resource sample");
      };
      require(calls==0 && !series.table->rowCount(),"no automatic monitoring");
      series.start->click();
      wait();
      require(series.table->item(0,2)->text()!="—" && series.table->item(0,3)->text()!="—","memory and load");
      series.stop->click();
      const auto time=QDateTime::fromSecsSinceEpoch(1700000000);
      series.clock=[&]{return time;};
      series.factory=[&]() ->engine::ResourceProbe {
        ++calls;
        return []{return serverResources::Lines{"TICKS 1000 500","MEM 1000 250","LOAD 2.50"};};
      };
      series.start->click();
      wait();
      series.seconds->setValue(10);
      series.record({"TICKS 1100 525","MEM 1000 250","LOAD 2.5"},time.addSecs(10));
      require(series.table->item(1,0)->text()==time.addSecs(10).toString(Qt::ISODate) &&
              series.table->item(1,1)->text()=="75.00" && series.table->item(1,2)->text()=="75.00" &&
              series.table->item(1,3)->text()=="2.50","time and percentages");
      series.pause->click();
      series.sample();
      require(calls==2,"paused");
      series.pause->click();
      series.sample();
      require(calls==3 && series.table->item(2,1)->text()=="—","no overlap and gap");
      series.stop->click();
      series.sample();
      require(calls==3,"stopped");
      for (int i=0;i<135;++i) series.record({},time.addSecs(i));
      require(series.table->rowCount()==120,"bounded load series");
      series.connected=[]{return false;};
      series.start->click();
      require(calls==3 && series.start->isEnabled(),"disconnect");
      series.hide();
      qInfo()<<"PASS on-demand load samples, simulated time, missing values, pause, stop, overlap guard, retention, disconnect"<<calls;
    }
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
    {
      using namespace serverResources;
      const auto session=engine::activeSessionId();
      const auto measured=cache.value(session).measured;
      openDashboard();
      QApplication::processEvents();
      auto *tree=dashboard->findChild<QTreeWidget*>("dashboardMetrics");
      require(tree && tree->topLevelItemCount()==5 && dashboard->page && dashboard->live,"dashboard bound");
      const auto os=tree->topLevelItem(0)->text(1);
      require(os.contains(shell?"Linux":"Not available") && cache.value(session).measured==measured &&
              dashboard->live->start->isEnabled(),"cached only");
      int reads=0;
      auto &dash=*dashboard;
      dash.page->factory=[&]{++reads;return engine::resourceProbe(session);};
      dash.page->refresh->click();
      QElapsedTimer until;
      until.start();
      while (!dash.page->refresh->isEnabled() && until.elapsed()<12000) {
        QApplication::processEvents();
        QThread::msleep(5);
      }
      dash.sync();
      require(reads==1 && dash.page->refresh->isEnabled() && tree->topLevelItem(0)->text(1)==os,"manual refresh");
      auto *disk=tree->topLevelItem(4);
      tree->itemClicked(disk,1);
      require(disk->isExpanded() && disk->childCount()>0,"storage details");
      dash.live->factory=[]()->engine::ResourceProbe{return []{return Lines{"TICKS 1000 250","MEM 1000 500","LOAD 1.2"};};};
      dash.live->start->click();
      until.restart();
      while (!dash.live->table->rowCount() && until.elapsed()<2000) {QApplication::processEvents();QThread::msleep(5);}
      const auto now=QDateTime::currentDateTime();
      dash.live->record({"TICKS 1100 275","MEM 1000 350","LOAD 1.1"},now);
      dash.sync();
      require(tree->topLevelItem(2)->text(2)=="75.0 %" && tree->topLevelItem(3)->text(2)=="65.0 %","current values");
      require(stamp(now.addSecs(-121),now).contains("Out of date"),"stale");
      auto path=qEnvironmentVariable("DASH_SHOT");
      if (shell && !path.isEmpty()) {
        cache[session].lines={"OS Linux 6.8.0","CPU 4","RAM 8388608","UP 14597","FS 10240000 3400000 /","FS 220000 184000 /boot"};
        cache[session].measured=now.addSecs(-2);
        dash.sync();
        for (int width:{640,430}) {
          dash.resize(width,580);
          QApplication::processEvents();
          require(dash.grab().save(path+"/"+QString::number(width)+".png"),"dashboard screenshot");
        }
      }
      dash.close();
      require(dash.live->start->isEnabled(),"close halts sampling");
      Target selected{session,{},"a@one"};
      Dashboard switched(&window,[&]{return selected;});
      switched.show();
      switched.page->factory=[]()->engine::ResourceProbe{return []{QThread::msleep(80);return Lines{"OS wrong"};};};
      switched.page->refresh->click();
      selected={session+50000,{},"b@two"};
      switched.sync();
      uiCmd.at("wait")({"220"});
      auto *other=switched.findChild<QTreeWidget*>("dashboardMetrics");
      require(other->topLevelItem(0)->text(1)=="Not available" &&
              !serverResources::summary(cache.value(session).lines).contains("wrong"),"session isolation");
      selected={};
      switched.sync();
      require(!switched.live && !other->isVisible(),"disconnect clears values");
      qInfo()<<"PASS dashboard cache, refresh, detail, live, stale, switch, delayed reply, disconnect and close";
    }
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
