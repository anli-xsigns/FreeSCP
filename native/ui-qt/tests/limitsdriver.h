// Runs only in test_sync_ui with isolated settings and loopback credentials.
  uiCmd["limits-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    const auto ports = qEnvironmentVariable("TEST_PORTS").split(',');
    Endpoint a{"LOCALHOST.", "first", 0};
    Endpoint b{"localhost", "second", 22};
    require(transfer::serverKey(a) == transfer::serverKey(b), "normalized effective port");
    b.protocol = engine::Protocol::Scp;
    require(transfer::serverKey(a) != transfer::serverKey(b), "different protocol");
    a.host = "127.0.0.1";
    a.port = ports.first().toInt();
    const auto server = transfer::serverKey(a);
    if (args.first() == "set") {
      using Stats=transfer::Statistics;
      Stats stats;
      {
        using Model=transfer::QueueEstimate;
        Model eta;
        constexpr qint64 mib=1048576;
        QList<Model::Task> pair{{1,"host",100*mib,Model::Running,2},{2,"host",100*mib,Model::Running,2}};
        require(eta.calculate(pair,2).seconds<0,"warm-up");
        for (int i=0;i<=5;++i) for (int id:{1,2}) eta.sample(id,i*2*mib,i*1000);
        require(eta.calculate(pair,2).seconds==50,"parallel time");
        pair[1].state=Model::Ready;
        require(eta.calculate(pair,1).seconds==100,"global serialization");
        pair[1].cap=1;
        require(eta.calculate(pair,2).seconds==100,"server serialization");
        pair[1].state=Model::Paused;
        auto paused=eta.calculate(pair,2);
        require(paused.seconds==50 && paused.paused==1,"paused excluded");
        pair[0].maxBytes=mib;
        require(eta.calculate(pair,2).seconds==100,"live cap");
        pair[0].maxBytes=0;
        eta.sample(1,30*mib,6000);
        require(eta.calculate(pair,2).seconds==50,"single spike");
        for (int i=1;i<=3;++i) eta.sample(1,(30+i*4)*mib,(6+i)*1000);
        require(eta.calculate(pair,2).seconds==25,"sustained change");
        eta.reset(1);
        pair[1].state=Model::Approval;
        pair.append(Model::Task{3,"host",-1,Model::Scheduled,2});
        auto excluded=eta.calculate(pair,2);
        require(excluded.seconds<0 && excluded.unknown==1 && excluded.scheduled==1 &&
                excluded.approval==1 && eta.calculate({},2).seconds<0,"resume, unknown, scheduled, empty");
        qInfo()<<"PASS queue ETA: 50 parallel, 100 serial, pause, caps, spikes, sustained rates and unknown";
      }
      constexpr qint64 unit=1048576;
      for (int i:{2,3}) {
        stats.start(i,i,true,false,0);
        stats.update(i,i*unit,0);
        stats.update(i,i*unit,0);
      }
      require(stats.view(0,1).samples.first()[0].bytes==5*unit &&
              stats.view(2,1).total[0].bytes==2*unit,"absolute samples and sessions");
      stats.pause(2,true,1);
      stats.tick(2);
      stats.finish(2,-1,true,3);
      stats.finish(3,3*unit,false,3);
      stats.start(2,2,true,true,5);
      stats.update(2,2*unit,5);
      stats.finish(2,2*unit,false,5);
      stats.start(6,2,false,false,5);
      stats.update(6,unit,5);
      stats.finish(6,unit,false,5);
      const auto view=stats.view(0,6);
      require(view.total[0].bytes==7*unit && view.total[0].retry==2*unit &&
              view.total[0].completed==5*unit && view.total[1].completed==unit &&
              view.missing==1 && view.samples[2][0].flags==Stats::Paused &&
              (view.samples[3][0].flags&Stats::Disconnected),"retry, pause, loss and gap");
      stats.tick(126);
      require(stats.sessions().isEmpty(),"bounded samples");
      qInfo()<<"PASS 2+3 MiB/s, duplicates, retries, pause, loss, gaps and expiry";
      transfer::Adaptive control;
      require(!control.enabled && control.effective(server,3)==3,"opt in");
      control.enable(true);
      auto feed=[&](int tick,int jobs,int bytes,bool waiting=true) {
        control.sample(server,3,jobs,waiting,bytes,tick*2000);
      };
      for (int i=0;i<=3;++i) feed(i,1,1000);
      require(control.effective(server,3)==2 && control.effective(server,1)==1,"bounded trial");
      for (int i=4;i<=6;++i) feed(i,2,i==5?900:1600);
      require(control.states[server].reason==transfer::Adaptive::Gain,"sustained increase");
      for (int i=7;i<=12;++i) feed(i,2,1700);
      require(control.effective(server,3)==3,"stepwise");
      for (int i=13;i<=15;++i) feed(i,3,1710,false);
      require(control.effective(server,3)==2 && control.states[server].reason==transfer::Adaptive::Flat,"flat trial");
      for (int i=16;i<=20;++i) feed(i,2,2000);
      control.overload(server,"421 Too many connections",41000);
      require(control.effective(server,3)==2,"single signal");
      control.overload(server,"429 Too many requests",42000);
      require(control.effective(server,3)==1 && control.effective("other",4)==1 &&
              !control.states.contains("other"),"isolated pressure");
      control.enable(false);
      require(control.effective(server,3)==3,"restore");
      qInfo()<<"PASS adaptive clock: trial, throughput, cooldown, pressure and manual restore";
      require(!gLimits.save(0, server, 1) && !gLimits.save(10, server, 1) &&
              !gLimits.save(2, server, -1) && !gLimits.save(2, server, 10), "limits range");
      require(gLimits.save(3, server, 1), "store limits");
      bandwidth.save(1000, "profile-A", 0, 600);
      if (qEnvironmentVariableIsSet("TEST_RATE_WINDOWS")) {
        transfer::RateSchedule calendar;
        calendar.windows={{"Sun","",64,1380,60,900,true},{"A","profile-A",1,0,60,240,true}};
        require(calendar.save(),"save rate schedule");
        const QTimeZone zone("Europe/Berlin");
        calendar.windows={{"DST","",64,135,165,120,true}};
        auto test=[&](QString utc,bool expected) {
          const auto date=QDateTime::fromString(utc,Qt::ISODate).toTimeZone(zone);
          calendar.update(date,true);
          require((!calendar.caps.isEmpty())==expected,"DST");
        };
        test("2026-03-29T00:59:00Z",false);
        test("2026-03-29T01:01:00Z",false);
        test("2026-10-25T00:20:00Z",true);
        test("2026-10-25T00:55:00Z",false);
        test("2026-10-25T01:20:00Z",true);
        qInfo()<<"PASS missing and repeated local hour";
      }
    } else if (args.first() == "rates") {
      require(bandwidth.global == 1000 && bandwidth.connection("profile-A", 0) == 600, "saved rates");
      gLimits.save(3, server, 0);
      auto settings = engine::transferSettings();
      settings.resume = 2;
      engine::setTransferSettings(settings);
      pauseAll->trigger();
      for (const QString user : {"a", "b"}) {
        engine::ConnectOptions o;
        o.host = a.host;
        o.port = ports.at(user == "b").toInt();
        o.user = user.toStdString();
        o.password = "test-" + o.user;
        o.remoteDir = "/";
        o.siteId = ("profile-" + user.toUpper()).toStdString();
        require(connectWith(o), "rate fixture login");
        if (user == "a") submit({root + "/a1", root + "/a2"}, "/", false, true, false);
        else submit({root + "/b1"}, "/", false, true, false);
      }
      tabBar->setCurrentIndex(tabBar->currentIndex() - 1);
      queueView->selectRow(0);
      const auto id = queueModel->item(0, 0)->data().toULongLong();
      auto adjust = [&](int job, int total, int profile) {
        QTimer::singleShot(0, [&] {
          auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
          require(d, "speed dialog");
          d->findChild<QSpinBox *>("jobKB")->setValue(job);
          d->findChild<QSpinBox *>("totalKB")->setValue(total);
          d->findChild<QSpinBox *>("profileKB")->setValue(profile);
          d->accept();
        });
        limitsButton->click();
        require(records.value(id).settings.speedLimitKB == job && records.value(id).settings.resume == 2 &&
                records.value(id + 1).settings.speedLimitKB == 0, "stable job and settings");
      };
      auto sleep = [](int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, Qt::PreciseTimer, &loop, &QEventLoop::quit);
        loop.exec();
      };
      auto measure = [&](int ms) {
        sleep(2500);
        const QStringList files{root + "/A/a1", root + "/A/a2", root + "/B/b1"};
        QVector<double> kb;
        QElapsedTimer clock;
        clock.start();
        for (const auto & f : files) kb.append(-double(QFileInfo(f).size()));
        sleep(ms);
        const auto elapsed = clock.elapsed();
        for (int i = 0; i < files.size(); ++i)
          kb[i] = (kb[i] + QFileInfo(files.at(i)).size()) * 1000.0 / (1024 * elapsed);
        qInfo() << "Measured KB/s" << elapsed << kb;
        return kb;
      };
      if (qEnvironmentVariableIsSet("TEST_RATE_WINDOWS")) {
        rateNow=[] {return QDateTime(QDate(2026,12,27),QTime(22,0));};
        refreshRates(true);
      }
      adjust(200, 1000, 600);
      resumeAll->trigger();
      require(running.size() == 3, "three active jobs");
      const auto rates = measure(30000);
      require(rates[0] > 120 && rates[0] <= 220 && rates[1] > 200 && rates[2] > 200 &&
              rates[0] + rates[1] <= 660 && rates[0] + rates[1] + rates[2] <= 1100, "combined rates");
      if (qEnvironmentVariableIsSet("TEST_RATE_WINDOWS")) {
        auto &schedule=bandwidth.schedule;
        require(schedule.windows.size()==2,"time windows after restart");
        auto at=[&](int minutes) {
          const auto date=QDateTime(QDate(2026,12,27),QTime(22,0)).addSecs(minutes*60);
          rateNow=[date]{return date;};
          refreshRates(false);
        };
        at(60);
        require(schedule.caps.value("")==900 && schedule.next.time()==QTime(0,0),"Sunday evening");
        at(130);
        require(schedule.caps.value("")==900 && schedule.caps.value("profile-A")==240 &&
                rateSummary->text().contains("Sun") && !schedule.summary().isEmpty(),"overnight and overlap");
        require(running.size()==3 && records[id].rate->load()<=120*1024,"live cap");
        auto limited=measure(6000);
        require(limited[0]+limited[1]<310 && limited[0]+limited[1]>130,"scheduled rate");
        schedule.windows[1].enabled=false;
        refreshRates(true);
        require(schedule.caps.value("")==900 && schedule.caps.size()==1,"disable only profile");
        at(600);
        require(schedule.caps.isEmpty() && schedule.next.isValid(),"wake after boundary");
        schedule.windows.clear();
        require(schedule.save(),"remove schedules");
        refreshRates(true);
        require(bandwidth.global==1000 && bandwidth.connection("profile-A",0)==600,"manual unaffected");
        qInfo()<<"PASS measured rate, overnight, week boundary, overlap, wake and removal";
      }
      adjust(100, 1000, 600);
      const auto lower = measure(6000);
      require(lower[0] < 135 && lower[0] > 50, "live decrease");
      adjust(600, 0, 0);
      const auto higher = measure(6000);
      require(higher[0] > 350 && higher[0] < 760, "live increase");
      adjust(0, 0, 0);
      const auto remaining = QFileInfo(root + "/a1").size() - QFileInfo(root + "/A/a1").size();
      QElapsedTimer finish;
      finish.start();
      while (gTransferRunning.load() && finish.elapsed() < 12000) sleep(40);
      qInfo() << "Unlimited bytes and ms" << remaining << finish.elapsed();
      require(!gTransferRunning.load() && remaining > 0 &&
              remaining > finish.elapsed() * 800 && queueModel->rowCount() == 3, "live unlimited");
    } else if (args.first() == "reset") {
      require(gLimits.global == 2 && !gLimits.perServer(server), "reset persists");
    } else {
      bandwidth.save(0, "profile-A", 0, 0);
      require(gLimits.global == 3 && gLimits.perServer(server) == 1, "loaded limits");
      auto configure = [&](int global, int local) {
        QTimer::singleShot(0, [&] {
          auto * dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
          require(dialog, "limit dialog");
          dialog->findChild<QSpinBox *>("globalLimit")->setValue(global);
          dialog->findChild<QSpinBox *>("serverLimit")->setValue(local);
          dialog->accept();
        });
        limitsButton->click();
      };
      auto state = [&](int row) { return queueModel->item(row, 6)->text(); };
      auto until = [&](auto predicate) {
        QElapsedTimer timer;
        timer.start();
        while (!predicate() && timer.elapsed() < 22000) {
          QEventLoop loop;
          QTimer::singleShot(20, &loop, &QEventLoop::quit);
          loop.exec();
        }
        require(predicate(), "slot timeout");
      };
      auto throttled = engine::transferSettings();
      throttled.resume = 2;
      throttled.speedLimitKB = 256;
      engine::setTransferSettings(throttled);
      pauseAll->trigger();
      for (const QString user : {"a1", "a2", "b"}) {
        engine::ConnectOptions o;
        o.host = a.host;
        o.port = ports.at(user == "b").toInt();
        o.user = user.toStdString();
        o.password = "test-" + o.user;
        o.remoteDir = "/";
        require(saveSite(user, o) && loadSite(user, o), "profile");
        o.password = "test-" + o.user;
        require(connectWith(o), "loopback login");
        if (user != "b") submit({root + "/" + user}, "/", false, true, false);
        else submit({root + "/b1", root + "/b2", root + "/b3"}, "/", false, true, false);
      }
      const int serverB = tabBar->currentIndex();
      if (args.first() == "close") {
        auto choose = [&](int count, QString choice) {
          QTimer::singleShot(0, [count, choice] {
            auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            syncTest::require(box && box->text().endsWith(": " + QString::number(count)) &&
                              box->defaultButton() == box->escapeButton(), "combined count and default");
            if (choice.isEmpty()) { box->close(); return; }
            for (auto * button : box->buttons()) if (button->text() == choice) { button->click(); return; }
            qFatal("missing transfer choice");
          });
        };
        const int first = serverB - 2;
        const int id = tabSessions[first].sessionId;
        choose(5, {});
        QList<int> all;
        for (int i = 0; i <= serverB; ++i) all.append(i);
        closeTabs(all);
        require(tabBar->count() == all.size() && pendingTransfers.size() == 5, "dismiss keeps paused queue");
        configure(2, 0);
        resumeAll->trigger();
        until([&] { return QFileInfo(root + "/A/a1").size() > 65536; });
        queueView->selectRow(2);
        pauseSelected->trigger();
        until([&] { return state(2) == "paused"; });
        tabBar->setCurrentIndex(first);
        choose(1, "Cancel transfers and close");
        doDisconnect();
        until([&] { return state(0) == "cancelled" && engine::sessionIndex(id) < 0; });
        require(state(2) == "paused" && state(1) == "active" && state(4) == "waiting", "other sessions intact");
        const auto order = pendingTransfers;
        all.removeLast();
        choose(4, "Continue in background");
        closeTabs(all);
        require(!tabBar->count() && queueDock->isVisible() && pendingTransfers == order &&
                state(2) == "paused", "last close keeps order and queue");
        queueView->selectRow(2);
        resumeSelected->trigger();
        until([&] { return !gTransferRunning.load() && !engine::sessionCount(); });
        for (int i = 1; i < 5; ++i) require(state(i) == "done", "completed hidden job");
        qInfo("PASS close last, resume, cancellation and session release");
        return;
      }
      const auto second=records.value(pendingTransfers[2]).server;
      adaptive.enable(true);
      for (int i=0;i<=6;++i) adaptive.sample(second,3,i<=3?1:2,true,i<=3?1000:1600,i*2000);
      require(adaptive.effective(second,3)==2,"second server gain");
      resumeAll->trigger();
      sampleSlots();
      require(slotSummary->text().contains(second) && slotSummary->text().contains("Throughput increased"),"queue reason");
      adaptive.overload(second,"server busy",14000);
      adaptive.overload(second,"503 unavailable",16000);
      dispatch();
      require(running.size()==3 && adaptive.effective(second,3)==1 && state(4)=="waiting","active jobs finish");
      adaptive.enable(false);
      require(manualSlots(server)==1 && manualSlots(second)==3,"manual settings untouched");
      require(state(0) == "active" && state(1) == "waiting" && state(2) == "active" &&
              state(3) == "active" && state(4) == "waiting", "global three and server one");
      until([&] { return QFileInfo(root + "/B/b2").size() > 65536 && QFileInfo(root + "/A/a1").size() > 65536; });
      configure(2, 0);
      require(running.size() == 3, "no interruption on reduction");
      require(queueModel->item(2, 1)->text() == "b1", "pause correct file");
      queueView->selectRow(2);
      pauseSelected->trigger();
      until([&] { return state(2) == "paused"; });
      require(state(4) == "waiting", "lowered global limit");
      configure(3, 0);
      require(state(4) == "active", "raise starts next");
      resumeSelected->trigger();
      require(state(2) == "waiting" && parked.size() == 1, "resume respects occupied slots");
      until([&] { return !gTransferRunning.load(); });
      for (int i = 0; i < 5; ++i) require(state(i) == "done", "all completed");
      tabBar->setCurrentIndex(serverB - 1);
      configure(2, 0);
      require(!gLimits.perServer(server), "remove server limit");
      require(summary->text().isEmpty() && omitted->isHidden(),"hide estimate after last job");
      const auto allTraffic=traffic.view(0,tickSecond()+1);
      require(allTraffic.total[0].completed==5*1048576 && allTraffic.total[0].bytes==5*1048576,
              "observed payload matches servers");
      statsButton->click();
      auto *filter=window.findChild<QComboBox*>("statsSession");
      auto *legend=window.findChild<QLabel*>("statsLegend");
      require(filter && legend && filter->count()==4,"three session filters");
      filter->setCurrentIndex(1);
      require(legend->text().contains("MiB/s") && legend->text().contains("dashed"),"accessible text");
      filter->window()->close();
      qInfo()<<"PASS live stats, 5 MiB and three session filters";
    }
    QSettings().sync();
    qInfo() << "PASS limits" << args.first();
  };
