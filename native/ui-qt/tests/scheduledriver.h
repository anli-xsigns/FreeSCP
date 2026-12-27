  uiCmd["soak-test"] = [&](const QStringList &args) {
    using syncTest::require;
    using namespace directorySync;
    using scheduled::Plan;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto from=root+"/source",to=root+"/mirror";
    require(QApplication::platformName()=="offscreen" && QFileInfo(root+"/.sync-test").isFile(),"private fixture");
    if (args.first()=="start" || args.first()=="wake") {
      NamedPair pair{from,to,{"local","local"}};
      require(savePair(pair,"Soak"),"save soak pair");
      serverSync::Remote sides[2]{};
      Plan plan;
      plan.minutes=1;
      plan.enabled=true;
      plan.binding=scheduled::bindPair(pair,scheduler.resolve,sides);
      plan.due=scheduler.clock();
      require(plan.save(pair.id),"save schedule");
    }
    const auto pairs=namedPairs();
    require(pairs.size()==1 && pairs.first().name=="Soak","schedule reload");
    const auto id=pairs.first().id;
    require(Plan::load(id).enabled,"schedule armed");
    const auto original=scheduler.run;
    scheduler.run=[&](const NamedPair &pair,serverSync::Remote (&sides)[2]) {
      const auto next=QString::number(Plan::load(id).due);
      QFile f(from+"/"+next);
      require(f.open(QIODevice::WriteOnly|QIODevice::NewOnly) &&
              f.write(next.toUtf8())==next.size(),"duplicate schedule");
      f.close();
      const auto error=original(pair,sides);
      QFile result(to+"/"+next);
      require(error.isEmpty() && result.open(QIODevice::ReadOnly) &&
              result.readAll()==next.toUtf8(),"scheduled sync");
      qInfo("SLOT %s",qPrintable(next));
      return error;
    };
    if (args.first()=="wake") {
      scheduleTimer.stop();
      auto tick=[&]{QMetaObject::invokeMethod(&scheduleTimer,"timeout",Qt::DirectConnection);};
      addLocalTab();left->navigate(root);left->onActivated();left->selectNames({"note.txt"});
      editFile(true);auto *ed=editors.last().data();
      require(ed && ed->text()=="original","editor before sleep");
      pauseAll->trigger();
      submit({root+"/note.txt"},to,false,false,false);
      require(queuePaused && !pendingTransfers.empty(),"manual pause");
      auto index=tabBar->currentIndex();
      networkState.update(true);
      ed->setText("offline edits");
      require(ed->isModified(),"offline editor");
      tick();
      require(QDir(to).entryList(QDir::Files).isEmpty(),"offline hold");
      networkState.update(false);
      for (int cycle=1;cycle<=4;++cycle) {networkState.sample(60000*cycle,false);tick();}
      QEventLoop settle;QTimer::singleShot(2350,&settle,&QEventLoop::quit);settle.exec();
      require(!networkState.waiting() && ed->text()=="offline edits" && tabBar->currentIndex()==index &&
              left->path()==root && queuePaused && !pendingTransfers.empty(),"sleep state retained");
      tick();tick();
      require(QDir(to).entryList(QDir::Files).size()==1 && !QFileInfo::exists(to+"/note.txt"),"single slot");
      scheduler.run=original;
      ed->onSave=[](const QByteArray &){return true;};require(ed->save(),"fixture close");ed->close();
      qInfo()<<"PASS offline edit, tab, path, manual pause, three sleep cycles and single schedule slot";
      return;
    }
    QEventLoop service;
    QTimer heartbeat;
    QObject::connect(&heartbeat,&QTimer::timeout,&service,[&]{
      if (QFileInfo::exists(root+"/stop") && !gTransferRunning.load()) service.quit();
      if (!QFileInfo::exists(root+"/.sync-test")) service.quit();
      if (!gTransferRunning.load()) require(Plan::load(id).enabled,"unplanned pause");
    });
    heartbeat.start(1000);
    QTimer::singleShot(9*3600000,&service,&QEventLoop::quit);
    qInfo("RESIDENT ready");
    scheduler.tick();
    service.exec();
    scheduler.run=original;
    require(!gTransferRunning.load() && running.empty() && pendingTransfers.empty(),"shutdown idle");
    qInfo("RESIDENT stopped");
  };
  uiCmd["portable-test"] = [&](const QStringList &args) {
    using syncTest::require;
    QSettings db;
    const auto id=args.at(1);
    auto label=window.findChild<QLabel*>("portableProfile");
    require(portable::active() && label && label->text().contains(portable::root),"visible profile");
    require(!secrets::keychainAvailable() && !scheduleAgent::installed() &&
            !scheduleAgent::configure(true) && !scheduleAgent::configure(false),"no services");
    engine::ConnectOptions site;
    if (args.first()=="create") {
      require(!db.contains("test/id"),"isolated");
      db.setValue("test/id",id);
      site.host="fixture.invalid";
      site.user="fixture";
      site.password=site.proxyPassword=site.tunnelPassword="secret-marker";
      site.keyFile=s8(portable::root+"/keys/test");
      site.localDir=s8(portable::root+"/data");
      require(saveSite(id,site),"save profile");
      transfer::Job job;
      job.operation="test";
      history.finish(job,id,"done");
    } else {
      require(db.value("test/id")==id && loadSite(id,site) && site.password.empty(),"reload profile");
      require(site.keyFile==s8(portable::root+"/keys/test") &&
              site.localDir==s8(portable::root+"/data"),"relative references");
      require(label->toolTip().contains("/keys/test")==(args.first()=="missing"),"missing key");
    }
    qInfo("PASS portable");
  };
  uiCmd["rules-test"] = [&](const QStringList &args) {
    using syncTest::require;
    scheduleTimer.stop();
    QSettings db;
    const QString key="automation/notificationRules";
    auto emitRun=[](QString id,QString state) {
      automation::Run run("cli","sync","Pair",id);
      run.finish(state);
    };
    auto check=[&](int notices,int tones) {
      require(db.value("test/notice").toInt()==notices && db.value("test/tone").toInt()==tones,"channels");
    };
    if (args.first()=="restart") {
      emitRun("1","changed");
      check(2,3);
      require(automation::runs().size()==7,"run history");
      qInfo("PASS disabled after restart");
      return;
    }
    QTimer::singleShot(0,[]{
      auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      syncTest::require(dialog!=nullptr,"rule editor");
      dialog->reject();
    });
    webhooks::configureRules(&window);
    require(!db.contains(key),"cancel");
    check(0,0);
    QJsonArray rules;
    auto add=[&](QString profile,QString event,bool notice,int tone,bool enabled=true) {
      rules.append(QJsonObject{{"profile",profile},{"event",event},{"notice",notice},{"tone",tone},{"enabled",enabled}});
    };
    add("*","success",true,0);
    add("syncProfiles/1","success",true,0);
    add("syncProfiles/1","failure",false,1);
    add("syncProfiles/1","conflict",true,2);
    add("syncProfiles/1","locked",false,1);
    db.setValue(key,QJsonDocument(rules).toJson());
    emitRun("1","completed"); check(1,0);
    emitRun("2","failed"); check(1,0);
    emitRun("1","failed"); check(1,1);
    emitRun("1","stale"); check(2,2);
    emitRun("1","locked"); check(2,3);
    emitRun("2","conflict"); check(2,3);
    rules=QJsonArray();
    add("*","success",true,1,false);
    db.setValue(key,QJsonDocument(rules).toJson());
    qInfo("PASS cancel, events and overlap");
  };
  uiCmd["automation-test"] = [&](const QStringList &args) {
    using syncTest::require;
    scheduleTimer.stop();
    if (args.first()=="restart") {
      const auto rows=automation::runs();
      require(rows.size()==4,"four distinct runs");
      int interrupted=0;
      for (const auto &row:rows) {
        if (row["status"]=="interrupted") ++interrupted;
        require(!QJsonDocument(row).toJson().contains("fixture-secret"),"redaction");
      }
      require(interrupted==1,"abandoned run detected");
      qInfo("PASS interrupted, redacted and persisted");
      return;
    }
    const auto orphan=QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSettings().setValue(automation::key(orphan),QJsonDocument(QJsonObject{
      {"id",orphan},{"profile","orphan"},{"status","running"},{"source","service"},{"kind","schedule"},
      {"start",QDateTime::currentMSecsSinceEpoch()}}).toJson());
    scheduled::Plan schedule;
    schedule.binding=QByteArray(64,'a');
    schedule.enabled=true;
    schedule.due=QDateTime::currentSecsSinceEpoch()+120;
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    require(schedule.save(id) && automation::toggle(id,false) && !scheduled::Plan::load(id).enabled,"pause");
    require(automation::toggle(id,true) && scheduled::Plan::load(id).enabled,"resume");
    automation::Run done("app","workflow","token=fixture-secret","token=fixture-secret");
    done.finish("completed");
    automation::Run one("service","schedule","One","1");
    automation::Run two("cli","sync","Two","2");
    QTimer::singleShot(0,&window,[&] {
      auto *d=QApplication::activeModalWidget();
      auto *table=d->findChild<QTableWidget*>();
      auto *profile=d->findChild<QLineEdit*>("runProfile");
      auto *status=d->findChild<QComboBox*>("runStatus");
      require(table && table->rowCount()==4 && profile && status,"overview rows");
      status->setCurrentIndex(status->findData("running"));
      require(table->rowCount()==2,"running filter");
      auto *from=d->findChildren<QDateEdit*>().first();
      from->setDate(QDate::currentDate().addDays(1));
      require(table->rowCount()==0,"date filter");
      from->setDate(QDate::currentDate());
      profile->setText("one");
      require(table->rowCount()==1 && table->item(0,0)->text()=="One","profile filter");
      d->findChild<QPushButton*>("stopRun")->click();
      require(one.cancelled() && !two.cancelled(),"only selected job");
      qobject_cast<QDialog*>(d)->accept();
    });
    automation::show(&window,[](QString){});
    two.finish("completed");
    one.finish("cancelled");
    qInfo("PASS typed filters and selective cancellation");
  };
  uiCmd["schedule-test"] = [&](const QStringList &args) {
    using namespace directorySync;
    using syncTest::require;
    using scheduled::Plan;
    scheduleTimer.stop();
#ifdef Q_OS_MACOS
    if (args.first()=="create") {
      using macServices::LoginStatus;
      auto state=LoginStatus::On;
      int changes=0;
      QTimer::singleShot(0,&window,[&] {
        auto *dlg=QApplication::activeModalWidget();
        auto *enable=dlg->findChild<QPushButton*>("loginEnable");
        auto *disable=dlg->findChild<QPushButton*>("loginDisable");
        require(!enable->isEnabled() && disable->isEnabled(),"installed");
        state=LoginStatus::Approval;
        QTimer::singleShot(2500,dlg,[&,dlg,enable,disable] {
          require(!enable->isEnabled() && disable->isEnabled() &&
            dlg->findChild<QLabel*>("loginStatus")->text().contains("approval"),"external disable");
          dlg->close();
        });
      });
      macServices::loginDialog(&window,[&]{return state;},[&](bool){++changes;return true;});
      require(!changes,"no automatic re-registration");
      qInfo()<<"PASS simulated external disable and approval without registration";
    }
#endif
    using namespace eventSounds;
    QList<int> calls;
    sounds.output=[&](int tone){calls<<tone;return tone==1;};
    const auto reset=qScopeGuard([&]{sounds.output=[](int){return false;};});
    if (args.first()=="create") {
      for (auto event:{Success,Failure,Change}) sounds.signal(event,0);
      require(calls.empty(),"silent defaults");
      QTimer::singleShot(0,&window,[&]{
        auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto choices=dlg->findChildren<QComboBox*>();
        require(choices.size()==3,"three sound preferences");
        choices[0]->setCurrentIndex(1);
        choices[1]->setCurrentIndex(2);
        for (auto *button:dlg->findChildren<QPushButton*>()) if (button->text()=="Preview") { button->click();break; }
        dlg->accept();
      });
      sounds.settings(&window);
      require(calls==QList<int>{1},"single preview");
    } else {
      sounds.signal(Success,0);
      sounds.signal(Success,2999);
      sounds.signal(Failure,10);
      sounds.signal(Change,11);
      sounds.signal(Success,3000);
      require(calls==QList<int>({1,2,1}),"restart, independent, muted, failed output and cooldown");
      QSettings().setValue(key(Change),2);
      sounds.signal(Change,3001);
      require(calls.last()==2,"watch change");
      QSettings().setValue(key(Change),0);
      qInfo()<<"PASS event sounds preview, cooldown, missing output and persisted preferences";
    }
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto a=root+"/local",b=root+"/second";
    qint64 now=1800000000;
    scheduler.clock=[&]{ return now; };
    auto file=[](const QString &path,QByteArray data) {
      QFile f(path);
      require(f.open(QIODevice::WriteOnly) && f.write(data)==data.size(),"fixture");
    };
    Plan calendar;
    calendar.mode=1;
    calendar.zone="Europe/Berlin";
    calendar.time=QTime(2,30);
    auto midnight=[&](QDate day){return QDateTime(day,QTime(0,0),QTimeZone(calendar.zone)).toSecsSinceEpoch();};
    const auto autumn=calendar.next(midnight({2026,10,25}));
    require(calendar.next(autumn)>autumn+80000,"fall fold runs once");
    const auto spring=calendar.next(midnight({2026,3,29}));
    require(spring==midnight({2026,3,29})+7200 && calendar.next(spring)>midnight({2026,3,30}),"spring gap");
    calendar.mode=2;
    calendar.days=1;
    require(calendar.next(midnight({2026,10,25}))==midnight({2026,10,26})+9000,"Mondays");
    auto arm=[&](const NamedPair &pair) {
      serverSync::Remote sides[2]{};
      Plan plan;
      plan.minutes=1;
      plan.binding=scheduled::bindPair(pair,scheduler.resolve,sides);
      require(!plan.binding.isEmpty(),"binding");
      plan.enabled=true;
      plan.due=now;
      require(plan.save(pair.id),"activation");
    };
    if (args.first()=="create") {
      NamedPair p{a,b,{"local","local"}};
      p.options.exclusions=QStringList{"*.log"};
      require(savePair(p,"local") && !Plan::load(p.id).enabled,"off by default");
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *enabled=d->findChild<QCheckBox*>("scheduleEnabled");
        require(!enabled->isChecked(),"schedule opt in");
        enabled->click();
        QTimer::singleShot(0,d,[] {
          auto *question=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          syncTest::require(question && question->text().contains("*.log"),"confirm rules");
          question->button(QMessageBox::Yes)->click();
        });
        d->findChild<QPushButton*>()->click();
      });
      scheduled::configure(&window,scheduler);
      require(Plan::load(p.id).enabled,"confirmed");
      file(a+"/first","one");
      file(a+"/ignored.log","skip");
      arm(p);
      int count=0;
      const auto original=scheduler.run;
      scheduler.run=[&](const NamedPair &entry,serverSync::Remote (&sides)[2]) {
        ++count;
        scheduler.tick();
        return original(entry,sides);
      };
      scheduler.tick();
      scheduler.tick();
      require(count==1 && QFileInfo::exists(b+"/first") && !QFileInfo::exists(b+"/ignored.log"),"once only");
      scheduler.run=original;
      file(a+"/first","two longer");
      now+=60;
      scheduler.tick();
      require(QFileInfo(b+"/first").size()==10,"safe update");
      now+=600;
      scheduler.tick();
      require(Plan::load(p.id).status.contains("Missed") && Plan::load(p.id).due==now+60,"missed");
      const auto prior=syncLog::ids().size();
      file(a+"/manual.txt","private content");
      QTimer::singleShot(0,&window,[&] {
        auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        dlg->findChild<QPushButton*>("syncCompare")->click();
        require(syncLog::ids().size()==prior,"preview only");
        auto *apply=dlg->findChild<QPushButton*>("syncApply");
        require(apply->isEnabled(),"manual action");
        apply->click();
      });
      showDialog(&window,a,b,true,Profile::local(a,b),"Local");
      require(QFileInfo::exists(b+"/manual.txt") && syncLog::ids().size()==prior+1,"applied manual");
      QFile::remove(a+"/manual.txt");
      QFile::remove(b+"/manual.txt");
      qInfo()<<"PASS activation, exclusion, overlap, update, clock and sleep";
      return;
    }
    auto p=namedPairs().first();
    auto plan=Plan::load(p.id);
    if (args.first()=="paused") {
      require(!plan.enabled,"paused after restart");
      bool manual=false,conflict=false,cancel=false,listing=false;
      for (const auto &id:syncLog::ids()) {
        const auto r=syncLog::read(id);
        const auto day=QDate::currentDate();
        if (r["source"].toInt()==syncLog::Manual)
          manual=syncLog::matches(r,day.addDays(-1),day,{},syncLog::Done,"MANUAL.txt");
        conflict|=syncLog::matches(r,day.addDays(-1),day,"local",syncLog::Conflict,"first");
        cancel|=r["result"].toInt()==syncLog::Cancelled;
        listing|=r["result"].toInt()==syncLog::Listing;
        require(!syncLog::matches(r,day.addDays(1),day.addDays(2),{},-1,{}),"date");
        require(!QJsonDocument(r).toJson().contains("private content"),"no contents");
      }
      require(manual && conflict && cancel && listing,"restart, triggers, outcomes and filters");
      QTimer::singleShot(0,&window,[&] {
        auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *query=dlg->findChild<QLineEdit*>(QString(),Qt::FindDirectChildrenOnly);
        query->setText("manual.txt");
        require(dlg->findChild<QTableWidget*>("syncRuns")->rowCount()==1 &&
          dlg->findChild<QTableWidget*>("syncDetails")->rowCount()>0,"visible filter and details");
        dlg->reject();
      });
      syncLog::show(&window);
      syncLog::Run secret(syncLog::Watch,"sftp://user:secret@host/x","/path?token=secret");
      secret.add("token=secret",1,syncLog::Skipped);
      secret.save();
      require(!QJsonDocument(secret.data).toJson().contains("secret"),"redaction");
      QSettings s;
      {
        QCoreApplication::processEvents();
        const auto restore=syncLog::finished;
        QStringList delivered;
        syncLog::finished=[&](QString id){delivered<<id;};
        syncLog::Run pending(syncLog::Schedule,"private-root","private-host");
        pending.add("private",1,syncLog::Done);
        pending.add("conflict",2,syncLog::Conflict);
        auto target=pending.save();
        require(pending.save()==target,"one id");
        syncLog::Run retry(syncLog::Watch,"a","b");
        retry.add("private",1,syncLog::Failed);
        retry.save(true);
        QCoreApplication::processEvents();
        syncLog::finished=restore;
        require(delivered==QStringList{target},"one event, no retry");
        auto review=syncAlerts::summarize(pending.data);
        require(!review.enabled() && review.key=="decision" && !review.body.contains("private") &&
                !review.title.contains("private") && review.body.contains("Decisions: 1"),"safe counts");
        s.setValue("syncAlerts/decision",true);
        require(review.enabled() && !syncAlerts::summarize(retry.data).enabled(),"separate choices");
        require(syncAlerts::summarize({{"result",int(syncLog::Done)},{"rows",QJsonArray{QJsonArray{"x",1,int(syncLog::Done)}}}}).key=="success","success");
#ifdef Q_OS_MACOS
        require(notices::checkSyncRequest(target,review.title,review.body),"native sync request");
        notices::postSync(target,review.title,review.body);
        require(syncLog::read(target)==pending.data,"unavailable service keeps status");
        qInfo()<<"PASS native synchronization request, no notification service";
#endif
        s.remove("syncAlerts");
        require(syncAlerts::summarize(retry.data).key=="error" && syncAlerts::summarize(secret.data).key.isEmpty(),"error and quiet");
        QTimer::singleShot(0,&window,[&] {
          auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *runs=dlg->findChild<QTableWidget*>("syncRuns");
          auto *details=dlg->findChild<QTableWidget*>("syncDetails");
          require(runs->item(runs->currentRow(),0)->data(Qt::UserRole)==target && details->currentRow()==1,"exact pending decision");
          dlg->reject();
        });
        openSyncRun(target);
        s.remove(syncLog::key(target));
        s.remove(syncLog::key(retry.saved));
        qInfo()<<"PASS synchronization notification choices, delivery, retry, privacy, decision click";
      }
      auto snapshot=[&] {
        QVariantMap values;
        for (const auto &k:s.allKeys()) if (!k.startsWith("syncRuns/")) values.insert(k,s.value(k));
        return values;
      };
      const auto before=snapshot();
      syncLog::trim(2);
      require(syncLog::ids().size()==2,"retention");
      s.remove(syncLog::key(syncLog::ids().first()));
      require(syncLog::ids().size()==1,"individual deletion");
      syncLog::trim(0);
      require(syncLog::ids().isEmpty() && before==snapshot() && QFileInfo::exists(b+"/first"),"clear isolated");
      qInfo()<<"PASS log restart, retention, redaction, file search, preview and isolation";
      qInfo()<<"PASS pause persists";
      return;
    }
    require(plan.enabled && plan.due==now+720,"persist time");
    now=plan.due;
    file(a+"/aaa","no write");
    file(b+"/first","independent");
    scheduler.tick();
    require(!Plan::load(p.id).enabled && !QFileInfo::exists(b+"/aaa"),"conflict stops all");
    p.options.deleteOneWay=true;
    require(savePair(p,p.name),"edit");
    file(b+"/extra","keep");
    file(b+"/first","two longer");
    arm(p);
    scheduler.tick();
    require(!Plan::load(p.id).enabled && !QFileInfo::exists(b+"/aaa") && QFileInfo::exists(b+"/extra"),"delete");
    arm(p);
    p.options.deleteOneWay=false;
    require(savePair(p,p.name),"changed rules");
    scheduler.tick();
    require(!Plan::load(p.id).enabled && !QFileInfo::exists(b+"/aaa"),"changed profile");
    arm(p);
    auto original=scheduler.run;
    scheduler.run=[](const NamedPair &pair,serverSync::Remote (&sides)[2]) {
      return scheduled::execute(pair,sides,[]{return true;});
    };
    scheduler.tick();
    scheduler.run=original;
    require(!Plan::load(p.id).enabled && !QFileInfo::exists(b+"/aaa"),"cancel");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password="fixture";
    require(connectWith(o),"SFTP");
    const auto data=tabBar->tabData(curTab).toStringList();
    NamedPair remote{a,"/safe",{"local",data.value(2)+"@"+data.value(3)}};
    require(savePair(remote,"sftp"),"save sftp");
    arm(remote);
    QSettings().setValue("security/idleVerifier",u8(engine::masterVerifier("fixture-passphrase")));
    secrets::expire();
    scheduler.tick();
    require(Plan::load(remote.id).due==now && !QFileInfo::exists(root+"/right/safe/aaa"),"locked schedule");
    std::string listingError;
    engine::listRemoteDir("/safe",&listingError);
    require(listingError.empty() && secrets::resume("fixture-passphrase"),"active session and resume");
    scheduler.tick();
    require(Plan::load(remote.id).enabled && QFileInfo::exists(root+"/right/safe/aaa"),"sftp upload");
    remote.right="/blocked";
    require(savePair(remote,"sftp"),"edit path");
    arm(remote);
    scheduler.tick();
    require(!Plan::load(remote.id).enabled,"incomplete list");
    arm(remote);
    auto altered=Plan::load(remote.id);
    altered.binding=QByteArray(64,'f');
    require(altered.save(remote.id),"pin change");
    scheduler.tick();
    require(!Plan::load(remote.id).enabled,"changed identity");
    qInfo()<<"PASS restart, conflict, deletion, rebinding, cancellation, SFTP and incomplete list";
  };
