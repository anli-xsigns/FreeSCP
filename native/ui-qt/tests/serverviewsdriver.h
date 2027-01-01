  uiCmd["server-view-test"]=[&](const QStringList &args) {
    using syncTest::require;
    using namespace serverResources;
    QList<int> ids;
    for (int i=0;i<((args.first()=="logs" || args.first()=="cron" || args.first()=="mounts")?1:3);++i) {
      engine::ConnectOptions o;
      o.host="127.0.0.1";
      o.port=qgetenv("TEST_PORTS").split(',')[i].toInt();
      o.password=qgetenv("TEST_PASS").split(',')[i].toStdString();
      o.user=args.first()=="logs" || ((i==0 && args.first()=="actions") || (i<2 && args.first()=="containers"))?"root":"test";
      if ((o.user=="root" || args.first()=="cron") && i==0) o.siteId="test-admin";
      o.protocol=i==2 || args.first()=="config"?engine::Protocol::Sftp:engine::Protocol::Scp;
      require(connectWith(o),"comparison endpoint");
      ids<<visibleSession();
      tabBar->setTabText(tabBar->currentIndex(),"Same");
    }
    auto waitFor=[&](auto predicate,const char *message) {
      QElapsedTimer t;
      t.start();
      while (!predicate() && t.elapsed()<((args.first()=="containers" || args.first()=="logs")?105000:40000)) {QApplication::processEvents();QThread::msleep(8);}
      require(predicate(),message);
    };
    auto selectSession=[&](int index) {
      for (int i=0;i<int(tabSessions.size());++i)
        if (tabSessions[i].sessionId==ids[index]) tabBar->setCurrentIndex(i);
      require(visibleSession()==ids[index],"selected session");
    };
    if (args.first()=="config") {
      using namespace serverConfig;
      const auto root=qEnvironmentVariable("SYNC_ROOT");
      QFile ready(root+"/ready");
      require(ready.open(QIODevice::WriteOnly),"ready");
      ready.close();
      waitFor([&]{return QFileInfo::exists(root+"/down");},"offline fixture");
      std::atomic<bool> stop{false};
      QList<serverConfig::Target> targets;
      for (auto id:ids) for (auto source:serverSources()) if (source.id==id)
        targets.append(serverConfig::target(source,true,true,stop));
      require(targets.size()==3 && targets[0].name!=targets[1].name,"same names");
      const QString base="/home/test/";
      QStringList paths;
      for (auto name:{"equal","changed","absent","locked","hidden","link","binary","blocked/file"}) paths<<base+name;
      require(!allowed("/tmp/id_rsa") && !allowed("/tmp/key.pem") && !allowed("/.ssh/config") &&
              !allowed("/some/../config") && !allowed("/tmp/host.key"),"reject private and ambiguous paths");
      auto future=std::async(std::launch::async,[&]{return serverConfig::run(targets,paths,true,true,stop);});
      waitFor([&]{return future.wait_for(std::chrono::seconds(0))==std::future_status::ready;},"read snapshots");
      const auto rows=future.get();
      auto find=[&](int i,QString item){
        for (auto row:rows) if (row.server==targets[i].name && row.item.endsWith(item)) return row;
        qInfo()<<"missing row"<<item;
        require(false,"comparison row");
        return serverConfig::Row{};
      };
      for (auto row:rows) require(!row.details.contains("markerZ") && !row.details.contains("PRIVATE KEY"),"redaction");
      auto delta=find(1,base+"changed");
      require(delta.state==Different && delta.details.contains("- 1  port=10") &&
        delta.details.contains("+ 1  port=11") && delta.details.contains("••••"),"line numbers and secrets");
      require(find(1,base+"equal").state==Same && find(1,base+"absent").state==Missing,"missing and equal");
      for (auto name:{"locked","hidden","link","binary","blocked/file"})
        require(find(1,base+name).state==Unreadable,"unreadable");
      require(find(2,base+"equal").state==Offline,"offline");
      require(find(1,FscText::tr("Operating system")).state==Different,"OS");
      require(find(1,"sample.service").state==Different,"service");
      engine::interruptStorage(stop);
      require(serverConfig::run(targets,paths,true,true,stop).isEmpty(),"cancelled");
      require(multiline({"password: |","  markerZ"}),"multi-line secret");
      QTimer interact;
      int stage=0;
      QObject::connect(&interact,&QTimer::timeout,[&]{
        auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!dlg) return;
        auto *input=dlg->findChild<QPlainTextEdit*>("configPaths");
        if (!input) return;
        if (!stage) {
          input->setPlainText(base+"changed");
          dlg->findChild<QListWidget*>()->item(1)->setCheckState(Qt::Checked);
          ++stage;
          for (auto *b:dlg->findChildren<QPushButton*>()) if (b->text()==FscText::tr("Compare")) b->click();
        } else {
          auto *tree=dlg->findChild<QTreeWidget*>();
          if (!tree->topLevelItemCount()) return;
          auto *detail=dlg->findChild<QPlainTextEdit*>("configDetails");
          auto text=detail->toPlainText();
          require(text.contains(targets[0].name) && text.contains(targets[1].name) &&
            text.contains(base+"changed") && text.contains("••••") && !text.contains("markerZ"),"UI reference and masking");
          input->clear();
          require(detail->toPlainText().isEmpty() && !tree->topLevelItemCount(),"clear stale results");
          ++stage;
          dlg->reject();
        }
      });
      interact.start(40);
      serverConfig::show(&window,serverSources(),ids[0]);
      interact.stop();
      require(stage==2,"comparison dialog");
      qInfo()<<"PASS config duplicate labels, states, masked differences, OS, services, cancellation";
      return;
    }
    if (args.first()=="alerts") {
      using namespace serverAlerts;
      selectSession(0);
      openAlerts();
      auto *a=monitors[ids[0]].data();
      require(a && a->rules.isEmpty(),"off by default");
      QStringList received;
      auto local=[&](QString text,Done done){received<<text;done(false);};
      a->deliver=local;
      Rule memory{Memory,0,0,{},true,true,true};
      a->change(-1,memory);
      a->begin();
      waitFor([&]{return received.size()==1;},"live isolated load");
      require(a->log->toPlainText().contains(FscText::tr("Desktop notification failed.")) &&
              !received.first().contains("test@") && !received.first().contains(qgetenv("TEST_PASS").split(',').first()),"channel failure and privacy");
      a->halt();
      Monitor restored(&window,ids[0],tabSessions[tabBar->currentIndex()].siteId+"@"+
          transfer::endpointId(tabSessions[tabBar->currentIndex()].endpoint),"isolated",[]{return false;});
      require(restored.rules.size()==1 && restored.rules.first().encode()==memory.encode(),"saved rule");
      selectSession(1);
      openAlerts();
      auto *b=monitors[ids[1]].data();
      require(b && b->rules.isEmpty(),"same title separate rules");
      b->deliver=local;
      const auto t=QDateTime::fromSecsSinceEpoch(1700000000);
      memory.threshold=80; memory.seconds=20;
      b->change(-1,memory);
      auto load=[&](int seconds,int free) {
        b->acceptSample(View::Load,{"MEM 100 "+std::to_string(free)},t.addSecs(seconds),t.addSecs(seconds));
      };
      load(0,1);load(10,60);load(20,5);load(30,5);
      require(received.size()==1,"short spike");
      load(40,10);load(50,10);
      require(received.size()==2,"exactly one warning");
      b->acceptSample(View::Load,{},t.addSecs(60),t.addSecs(60));
      b->acceptSample(View::Load,{"MEM 100 95"},t.addSecs(70),t.addSecs(110));
      require(received.size()==2 && b->states.first().warned,"no stale recovery");
      load(120,50);load(130,50);load(140,0);load(160,1);
      require(received.size()==4,"recovery once and next incident");
      memory.enabled=false;
      b->change(0,memory);
      load(180,0);load(200,0);
      require(received.size()==4,"disabled");
      b->change(0,{Service,0,0,"fixture.service",true,true,true});
      auto service=[&](int elapsed,std::string state) {
        auto at=t.addSecs(elapsed);
        b->acceptSample(View::Services,{"fixture.service loaded "+state+" dead private-description","FSC_UNITS","FSC_END"},at,at);
      };
      service(0,"failed");service(1,"inactive");service(2,"reloading");
      b->acceptSample(View::Services,{"FSC_UNITS","FSC_END"},t.addSecs(3),t.addSecs(3));
      require(received.size()==5 && !received.last().contains("private"),"known service incident");
      service(4,"active");
      require(received.size()==6 && received.last().contains("fixture.service"),"service recovery");
      b->change(0,{Free,5,0,{},true,false,true});
      b->acceptSample(View::Mounts,{R"({"filesystems":[{"target":"/","fstype":"ext4","maj:min":"1:0"}]})","FSC_MOUNTS",
         R"({"filesystems":[{"target":"/","fstype":"ext4","maj:min":"1:0","size":100,"avail":5}]})","FSC_END"},t,t);
      require(received.size()==7,"minimum free");
      b->change(0,{Cpu,80,0,{},true,false,true});
      b->acceptSample(View::Load,{"TICKS 100 50"},t,t);
      b->acceptSample(View::Load,{"TICKS 200 55"},t.addSecs(10),t.addSecs(10));
      require(received.size()==8,"CPU delta");
      b->change(0,{},true);
      require(b->rules.isEmpty(),"delete rule");
      b->close();a->close();
      qInfo("PASS server alerts, isolated measurement and local receiver");
      return;
    }
    if (args.first()=="layout") {
      Target selected{ids[0],"test-layout-a","a@one"};
      const QString other="test-layout-b";
      const QString marker=qEnvironmentVariable("SYNC_ROOT")+"/saved";
      const bool restart=QFileInfo::exists(marker);
      if (!restart) {
        LayoutEditor a(&window,selected.site,panelIds());
        a.list->setCurrentRow(2);
        a.moveRow(-1);
        a.moveRow(-1);
        require(a.selection().first()=="processes" && a.saveView("Test view"),"name and reorder");
        a.accept();
        LayoutEditor b(&window,other,profileLayout(other));
        b.views->setCurrentIndex(b.views->findText("Test view"));
        b.views->activated(b.views->currentIndex());
        require(a.selection()==b.selection(),"assign");
        b.list->item(2)->setCheckState(Qt::Unchecked);
        b.accept();
        QFile flag(marker);
        require(flag.open(QIODevice::WriteOnly),"restart marker");
        QSettings().sync();
        qInfo()<<"PASS saved two dashboard profiles";
        return;
      }
      require(profileLayout(selected.site).size()==7 && profileLayout(other).size()==6 &&
        !profileLayout(other).contains("load"),"independent layout after restart");
      selectSession(0);
      Dashboard dash(&window,[&]{return selected;});
      dash.show();
      auto panel=[&](QString key) {
        return dynamic_cast<PanelSummary*>(dash.findChild<QWidget*>("summary-"+key));
      };
      require(panel("processes")->value->text()=="No measurement yet" && dash.live->start->isEnabled(),"idle");
      panel("processes")->refresh->click();
      panel("containers")->refresh->click();
      waitFor([&]{return panel("processes")->refresh->isEnabled() && panel("containers")->refresh->isEnabled();},"read sections");
      qInfo()<<panel("processes")->value->text()<<panel("containers")->value->text();
      require(panel("processes")->value->text().startsWith("Entries:") && panel("containers")->value->text()=="Not available","independent capability");
      auto *scroll=dash.findChild<QScrollArea*>();
      auto path=qEnvironmentVariable("DASH_SHOT");
      for (int width:{780,410}) {
        dash.resize(width,520);
        QApplication::processEvents();
        scroll->ensureWidgetVisible(panel("mounts"));
        QApplication::processEvents();
        require(scroll->verticalScrollBar()->value()>0,"scrollable");
        if (!path.isEmpty()) dash.grab().save(path+"/profile"+QString::number(width)+".png");
      }
      selectSession(2);
      selected={ids[2],other,"b@two"};
      dash.sync();
      QApplication::sendPostedEvents(nullptr,QEvent::DeferredDelete);
      require(!dash.live->isVisible() && panel("processes")->value->text()=="No measurement yet","hidden and no extra reads");
      panel("processes")->refresh->click();
      waitFor([&]{return panel("processes")->refresh->isEnabled();},"restricted");
      require(panel("processes")->value->text()=="Not available","restricted server");
      LayoutEditor reset(&window,other,profileLayout(other));
      reset.buttons->button(QDialogButtonBox::Reset)->click();
      require(profileLayout(other)==profileLayout({}) && profileLayout("test-layout-a").size()==7,"local reset");
      auto stored=QSettings().value("dashboard/views").toMap();
      require(stored.size()==1 && stored.value("Test view").toStringList().size()==7,"layout only");
      dash.close();
      qInfo()<<"PASS dashboard restart, independent profile override, order, unavailable, scroll, idle and reset";
      return;
    }
    if (args.first()=="mounts") {
      const QString parent="/mnt/test data",nested=parent+"/nest";
      require(right->navigate(nested+"/child"),"fixture path");
      require(!Mount{nested,{},{},{}}.covers(nested+"ed"),"directory boundary");
      Mounts view(&window,dashboardTarget,[&]{return right->path();},[&](QString path){
        QString error;
        return right->navigate(path,&error);
      });
      view.show();
      auto ready=[&]{
        waitFor([&]{return view.refresh->isEnabled();},"mounts");
        qInfo()<<view.status->text();
      };
      ready();
      auto find=[&](QString path) {
        auto rows=view.table->findItems(path,Qt::MatchExactly);
        require(rows.size()==1,"mount path");
        return rows.first();
      };
      require(view.table->currentItem()==find(nested) && find(nested)->font(0).bold(),"longest mount");
      require(find(nested)->text(1)=="tmpfs" && find(nested)->text(2)!="Unknown" &&
              find("/mnt/ro")->text(5)=="Read-only","stats and ro");
      auto path=qEnvironmentVariable("DASH_SHOT");
      if (!path.isEmpty()) {
        view.grab().save(path+"/mounts.png");
        view.resize(570,380);
        view.grab().save(path+"/mount-small.png");
      }
      view.table->setCurrentItem(find("/mnt/deny"));
      view.open->click();
      require(view.isVisible() && right->path()==nested+"/child","denied still here");
      const auto home=qEnvironmentVariable("SYNC_ROOT");
      QFile flag(home+"/delay");
      require(flag.open(QIODevice::WriteOnly),"slow probe");
      waitFor([&]{return QFileInfo::exists(home+"/ready");},"delay enabled");
      view.refresh->click();
      view.stop->click();
      require(view.refresh->isEnabled() && view.status->text()=="Stopped","cancel");
      view.refresh->click();
      ready();
      require(find(nested)->text(2)=="Unknown" && view.status->text().contains("unavailable"),"timed out");
      view.table->setCurrentItem(find(parent));
      view.open->click();
      require(!view.isVisible() && right->path()==parent,"open in same pane");
      qInfo()<<"PASS nested tmpfs, spaces, prefix, read-only, access denied, cancellation, timeout and open";
      return;
    }
    if (args.first()=="cron") {
      require(CronLine::valid("*/5 2 1,3 * 0-4") && !CronLine::valid("* 24 * * *") &&
        !CronLine::valid("1-0 * * * *") && !CronLine::valid("*/0 * * * *"),"cron syntax");
      Cron view(&window,dashboardTarget());
      view.show();
      auto ready=[&]{
        waitFor([&]{return view.refresh->isEnabled();},"crontab response");
        qInfo()<<view.status->text();
      };
      auto select=[&](int row){view.table->setCurrentItem(view.table->topLevelItem(row));};
      auto change=[&](QPushButton *button,bool accept=true) {
        require(button->isEnabled(),"command enabled");
        QTimer::singleShot(0,&view,[&]{
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->text().contains("test@127.0.0.1:") && box->text().contains(button->text()) &&
            box->text().contains(button==view.remove?"- ":"+ "),"diff");
          box->button(accept?QMessageBox::Ok:QMessageBox::Cancel)->click();
        });
        button->click();
        ready();
      };
      auto external=[&](QString name) {
        auto home=qEnvironmentVariable("SYNC_ROOT");
        QFile flag(home+"/"+name);
        require(flag.open(QIODevice::WriteOnly),"stage");
        waitFor([&]{return QFileInfo::exists(home+"/"+name+".done");},"stage done");
      };
      ready();
      require(view.status->text().contains("Empty"),"empty");
      external("seed");
      view.refresh->click();
      ready();
      require(view.table->topLevelItemCount()==4,"all entries");
      select(2);
      require(!view.edit->isEnabled(),"special read only");
      select(3);
      auto path=qEnvironmentVariable("DASH_SHOT");
      if (!path.isEmpty()) {
        view.grab().save(path+"/cron.png");
        view.resize(520,380);
        view.grab().save(path+"/cron-small.png");
      }
      view.schedule->setText("99 * * * *");
      view.edit->click();
      require(view.status->text().contains("Check"),"invalid");
      view.schedule->setText("@weekly");
      view.command->setText("echo 'do not execute' > /tmp/forbidden");
      require(production::set("test-admin",true),"production");
      view.add->click();
      require(view.status->text().contains("blocked"),"lock");
      production::grant("test-admin",ids[0],10);
      change(view.add,false);
      require(view.table->topLevelItemCount()==4,"cancel");
      change(view.add);
      require(view.table->topLevelItemCount()==5,"added");
      select(4);
      view.schedule->setText("0 3 * * 1");
      change(view.edit);
      select(4);
      require(view.schedule->text()=="0 3 * * 1","edited");
      change(view.toggle);
      select(4);
      require(view.table->currentItem()->text(2)=="Disabled","disabled");
      change(view.toggle);
      select(4);
      require(view.table->currentItem()->text(2)=="Enabled","enabled");
      change(view.remove);
      require(view.table->topLevelItemCount()==4,"removed");
      select(3);
      external("race");
      change(view.remove);
      require(view.status->text().contains("changed"),"conflict");
      view.refresh->click();
      ready();
      select(3);
      external("deny");
      change(view.remove);
      require(!view.add->isEnabled(),"denied");
      view.refresh->click();
      ready();
      require(view.status->text().contains("Cannot read"),"read failure");
      external("missing");
      view.refresh->click();
      ready();
      require(view.status->text().contains("Requires"),"unsupported");
      view.close();
      qInfo()<<"PASS own cron preview, cancel, lock, edit, add, disable, enable, remove, conflict, denied, missing";
      return;
    }
    if (args.first()=="logs") {
      openContainers();
      auto &view=*containers;
      waitFor([&]{return view.refresh->isEnabled();},"Docker log list");
      auto rows=view.table->findItems("twin",Qt::MatchExactly);
      require(rows.size()==1,"source");
      auto id=rows.first()->toolTip(1);
      view.table->setCurrentItem(rows.first());
      auto signal=[](QString step) {
        QFile file(qEnvironmentVariable("SYNC_ROOT")+"/"+step);
        syncTest::require(file.open(QIODevice::WriteOnly),"control");
      };
      QTimer::singleShot(0,&view,[&] {
        auto *v=dynamic_cast<liveLog::Viewer*>(QApplication::activeModalWidget());
        require(v,"viewer");
        auto content=[&]{return v->output->toPlainText();};
        waitFor([&]{return content().contains("hello") || !v->pause->isEnabled();},"first log");
        qInfo()<<v->status->text();
        require(content().contains("hello"),"initial tail");
        bool source=false;
        for (auto label:v->findChildren<QLabel*>()) source|=label->text().contains(id) && label->text().contains("twin");
        require(source,"visible identity");
        v->pause->click();
        signal("emit");
        waitFor([&]{return QFileInfo::exists(qEnvironmentVariable("SYNC_ROOT")+"/emitted");},"fixture stream");
        require(!content().contains("alpha"),"pause");
        v->pause->click();
        waitFor([&]{return content().contains("omega");},"log update");
        require(content().contains(QString::fromUtf8("alpha\nGrüße 🌍\nomega")) && content().count("alpha")==1,"order and unicode");
        v->filter->setText("alpha");
        require(content()=="alpha","filter");
        v->filter->clear();
        v->search->setText("omega");
        for (auto b:v->findChildren<QPushButton*>()) if (b->text()=="Next") b->click();
        require(v->output->textCursor().selectedText()=="omega","find");
        const auto path=qEnvironmentVariable("DASH_SHOT");
        if (!path.isEmpty()) {
          v->grab().save(path+"/logs.png");
          v->resize(540,370);
          v->grab().save(path+"/small.png");
        }
        signal("restart");
        waitFor([&]{return content().count("hello")>=2 || !v->pause->isEnabled();},"restart");
        qInfo()<<"restart"<<content().count("hello")<<v->status->text()<<v->pause->isEnabled();
        require(content().count("hello")==2 && v->status->text().contains("missing"),"restart gap");
        signal("drop");
        waitFor([&]{return !v->pause->isEnabled();},"disconnection");
        require(v->status->text().contains("missing"),"gap warning");
        v->reject();
      });
      view.findChild<QPushButton*>("containerLogs")->click();
      view.close();
      qInfo()<<"PASS container logs, pause, multiline UTF-8, filter, find, restart, connection loss";
      return;
    }
    if (args.first()=="containers") {
      selectSession(0);
      openContainers();
      auto &view=*containers;
      auto *table=view.table;
      auto *outcome=view.findChild<QLabel*>("serverOutcome");
      auto ready=[&]{waitFor([&]{return view.refresh->isEnabled();},"docker list");};
      auto findRow=[&](QString name) {
        auto rows=table->findItems(name,Qt::MatchExactly);
        require(rows.size()==1,"expected container");
        return rows.first();
      };
      ready();
      qInfo()<<view.status->text();
      const auto id=findRow("twin")->toolTip(1);
      const auto other=findRow("parked")->toolTip(1);
      require(id.size()==64 && other!=id && findRow("parked")->isHidden() &&
              findRow("twin")->text(2)=="fixture:local" && !findRow("twin")->text(4).isEmpty(),"container fields");
      view.stopped->setChecked(true);
      require(!findRow("parked")->isHidden(),"show stopped");
      auto path=qEnvironmentVariable("DASH_SHOT");
      if (!path.isEmpty()) {
        view.grab().save(path+"/containers.png");
        view.resize(580,400);
        view.grab().save(path+"/narrow.png");
      }
      auto action=[&](QString button,QString mode) {
        table->setCurrentItem(findRow("twin"));
        auto *b=view.findChild<QPushButton*>(button);
        waitFor([&]{return b->isEnabled();},"enabled docker action");
        if (mode!="locked") QTimer::singleShot(0,&view,[&] {
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->text().contains(id) && box->text().contains("twin") &&
                  box->text().contains("@127.0.0.1:") && box->text().contains(b->text()),"full container confirmation");
          box->button(mode=="cancel"?QMessageBox::Cancel:QMessageBox::Ok)->click();
        });
        b->click();
        ready();
        qInfo()<<button<<mode<<outcome->text();
        if (mode=="ok") require(outcome->text().contains("verified") && findRow("twin")->toolTip(1)==id &&
             findRow("twin")->text(3)==(button=="serverStop"?"exited":"running"),"container result");
      };
      require(production::set("test-admin",true),"production");
      auto serviceAction=[&](QString button,QString mode) {
        view.compose->setChecked(true);
        table->setCurrentItem(findRow("svc-a"));
        auto *b=view.findChild<QPushButton*>(button);
        waitFor([&]{return b->isEnabled();},"enabled service action");
        if (mode!="locked") QTimer::singleShot(0,&view,[&]{
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->text().contains("sample/web") && box->text().contains("svc-a") &&
                  box->text().contains("svc-b") && box->text().contains("@127.0.0.1:") &&
                  !box->text().contains("twin"),"service confirmation");
          box->button(mode=="cancel"?QMessageBox::Cancel:QMessageBox::Ok)->click();
        });
        b->click();
        ready();
        qInfo()<<"compose"<<mode<<outcome->text();
        if (mode=="ok") {
          auto state=button=="serverStop"?"exited":"running";
          require(outcome->text().contains("verified") && findRow("svc-a")->text(3)==state &&
              findRow("svc-b")->text(3)==state && findRow("twin")->text(3)=="running","both replicas only");
        }
        view.compose->setChecked(false);
      };
      const auto firstWeb=findRow("svc-a")->toolTip(1);
      require(findRow("svc-a")->text(6)=="sample/web" && findRow("twin")->text(6).isEmpty(),"compose labels");
      serviceAction("serverStop","locked");
      require(outcome->text().contains("locked"),"service lock");
      action("serverStop","locked");
      require(outcome->text().contains("locked"),"production locked");
      production::grant("test-admin",ids[0],10);
      serviceAction("serverStop","cancel");
      serviceAction("serverStop","ok");
      selectSession(1);
      view.sync();view.refresh->click();ready();
      require(findRow("svc-a")->toolTip(1)!=firstWeb && findRow("svc-a")->text(6)=="sample/web" &&
              findRow("svc-a")->text(3)=="running","other Compose project untouched");
      selectSession(0);
      view.sync();view.refresh->click();ready();
      serviceAction("serverStart","ok");
      serviceAction("serverRestart","ok");
      table->setCurrentItem(findRow("svc-a"));
      QTimer::singleShot(0,&view,[&]{
        auto *v=dynamic_cast<liveLog::Viewer*>(QApplication::activeModalWidget());
        require(v,"compose container logs");
        waitFor([&]{return v->output->toPlainText().contains("compose-ready") || !v->pause->isEnabled();},"service log");
        require(v->output->toPlainText().contains("compose-ready"),"log text");
        v->reject();
      });
      view.findChild<QPushButton*>("containerLogs")->click();
      action("serverStop","cancel");
      action("serverStop","ok");
      auto switchTo=[&](int i){selectSession(i);view.sync();view.refresh->click();ready();};
      switchTo(1);
      require(findRow("twin")->toolTip(1)!=id && findRow("twin")->text(3)=="running","other server intact");
      switchTo(0);
      action("serverStart","ok");
      action("serverRestart","ok");
      view.discardActionReply=true;
      action("serverRestart","lost");
      require(outcome->text().contains("unknown") && !table->topLevelItemCount(),"unknown result");
      view.discardActionReply=false;
      view.refresh->click();
      ready();
      const auto home=qEnvironmentVariable("SYNC_ROOT");
      QFile signal(home+"/change");
      require(signal.open(QIODevice::WriteOnly),"fixture change");
      waitFor([&]{return QFileInfo::exists(home+"/changed");},"external rename");
      serviceAction("serverStop","changed");
      require(findRow("changed-a")->text(3)=="running" && findRow("svc-b")->text(3)=="running","no action after change");
      QFile swap(home+"/swap");
      require(swap.open(QIODevice::WriteOnly),"fixture swap");
      waitFor([&]{return QFileInfo::exists(home+"/swapped");},"external swap");
      action("serverStop","changed");
      require(outcome->text().contains("target changed") && findRow("original")->text(3)=="running" &&
              findRow("twin")->toolTip(1)==other && findRow("twin")->text(3)=="created","replacement untouched");
      switchTo(2);
      require(!table->topLevelItemCount() && view.status->text().contains("Docker"),"shell unavailable");
      view.close();
      qInfo()<<"PASS two Docker servers, IDs, lock, cancel, stop, start, restart, unknown, replacement and unavailable";
      return;
    }
    if (args.first()=="actions") {
      selectSession(0);
      openServices();
      auto &view=*services;
      auto *table=view.table;
      auto *outcome=view.findChild<QLabel*>("serverOutcome");
      const auto name=QString("fixture-worker.service");
      auto pick=[&](QString button) {
        waitFor([&]{return view.refresh->isEnabled();},"refresh");
        auto rows=table->findItems(name,Qt::MatchExactly);
        require(rows.size()==1,"service loaded");
        table->setCurrentItem(rows.first());
        auto *b=view.findChild<QPushButton*>(button);
        waitFor([&]{return b->isEnabled();},"enabled");
        return b;
      };
      auto action=[&](QString button,QString mode) {
        auto *b=pick(button);
        auto label=b->text();
        if (mode!="locked") QTimer::singleShot(0,&view,[&,label] {
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->text().contains(name) && box->text().contains("@127.0.0.1:") &&
                  box->text().contains(label) && box->text().contains("Current state") &&
                  box->defaultButton()==box->button(QMessageBox::Cancel),"action confirmation");
          if (mode=="expire") production::grant("test-admin",ids[0],1,production::now()-61000);
          if (mode=="switch") selectSession(1);
          box->button(mode=="cancel"?QMessageBox::Cancel:QMessageBox::Ok)->click();
        });
        b->click();
        if (mode=="switch") {view.sync();return;}
        waitFor([&]{return view.refresh->isEnabled();},"verification");
        qInfo()<<button<<mode<<outcome->text()<<view.units[name].state;
        if (mode=="ok") require(outcome->text().contains("Action verified.") &&
          view.units[name].autostart=="disabled" && view.units["fixture-ssh.service"].state=="active" &&
          (button=="serverStop"?view.units[name].state!="active":view.units[name].state=="active"),"verified with original autostart");
        if (mode=="denied") require(outcome->text().contains("failed") && view.units[name].state=="active","unprivileged");
      };
      require(production::set("test-admin",true),"mark");
      action("serverStop","locked");
      require(outcome->text().contains("locked"),"production locked");
      production::grant("test-admin",ids[0],10);
      action("serverStop","cancel");
      action("serverStop","expire");
      require(outcome->text().contains("blocked"),"expired");
      production::grant("test-admin",ids[0],10);
      action("serverStop","ok");
      action("serverStart","ok");
      action("serverRestart","ok");
      view.discardActionReply=true;
      action("serverRestart","lost");
      require(outcome->text().contains("unknown") && !table->topLevelItemCount(),"missing remote outcome");
      view.discardActionReply=false;
      view.refresh->click();
      action("serverStop","switch");
      view.refresh->click();
      action("serverStop","denied");
      require(!engine::changeService(ids[1],{"bad;echo.service","active","running"},engine::ServerAction::Stop,[]{return false;}),"invalid service");
      view.close();
      qInfo()<<"PASS guest start stop restart, identity, autostart, switch, cancel, expired and denied";
      return;
    }
    if (args.first()=="services") {
      selectSession(0);
      openServices();
      auto &view=*services;
      auto *table=view.table;
      waitFor([&]{return view.refresh->isEnabled();},"service list");
      qInfo()<<view.status->text();
      for (const auto &unit:view.units) if (unit.name.startsWith("fixture"))
        qInfo()<<unit.name<<unit.state<<unit.sub<<unit.autostart;
      view.name->setText("fixture-");
      auto visible=[&](QString name) {
        auto found=table->findItems("fixture-"+name+".service",Qt::MatchExactly);
        return found.size()==1 && !found.first()->isHidden();
      };
      view.state->setCurrentIndex(1);
      require(visible("worker") && !visible("broken") && view.units["fixture-worker.service"].autostart=="disabled","active without autostart");
      view.state->setCurrentIndex(2);
      require(visible("idle") && !visible("worker"),"inactive");
      view.state->setCurrentIndex(3);
      require(visible("broken") && !visible("idle"),"failed");
      view.state->setCurrentIndex(0);
      auto path=qEnvironmentVariable("DASH_SHOT");
      if (!path.isEmpty()) view.grab().save(path+"/services.png");
      const auto home=qEnvironmentVariable("SYNC_ROOT");
      QFile signal(home+"/change");
      require(signal.open(QIODevice::WriteOnly),"fixture change");
      waitFor([&]{return QFileInfo::exists(home+"/changed");},"external change");
      view.refresh->click();
      waitFor([&]{return view.refresh->isEnabled();},"service refresh");
      require(visible("worker") && view.units["fixture-worker.service"].state!="active","same server changed");
      for (int index:{1,2}) {
        selectSession(index);
        view.sync();
        require(!table->topLevelItemCount(),"clear on switch");
        view.refresh->click();
        waitFor([&]{return view.refresh->isEnabled();},"unavailable");
        require(!table->topLevelItemCount() && view.status->text().contains("No services"),"unsupported");
      }
      view.close();
      qInfo()<<"PASS service status and enablement, filters, refresh, no systemd and no shell";
      return;
    }
    if (args.first()=="processes") {
      selectSession(0);
      openProcesses();
      auto &view=*processes;
      auto *table=view.table;
      waitFor([&]{return view.refresh->isEnabled();},"process read");
      require(table->topLevelItemCount()==2 && table->topLevelItem(0)->text(0)=="42","CPU order");
      table->sortItems(5,Qt::DescendingOrder);
      require(table->topLevelItem(0)->text(0)=="27","resident memory order");
      view.user->setText("api");
      require(!table->topLevelItem(0)->isHidden() && table->topLevelItem(1)->isHidden(),"user");
      view.user->clear();
      view.program->setText("HTTP");
      require(table->topLevelItem(0)->isHidden() && !table->topLevelItem(1)->isHidden(),"program");
      view.program->clear();
      view.refresh->click();
      waitFor([&]{return view.refresh->isEnabled();},"process refresh");
      require(table->topLevelItem(0)->text(0)=="54" && table->topLevelItem(0)->text(2)=="queue worker","new PID");
      view.live->click();
      waitFor([&]{return view.refresh->isEnabled();},"live processes");
      const auto shots=qEnvironmentVariable("DASH_SHOT");
      if (!shots.isEmpty()) view.grab().save(shots+"/processes.png");
      view.refresh->click();
      selectSession(2);
      view.sync();
      require(!view.live->isChecked() && !table->topLevelItemCount(),"switch and invalidate");
      view.refresh->click();
      waitFor([&]{return view.refresh->isEnabled();},"SFTP restricted");
      require(view.status->text().contains("No process data") && !table->topLevelItemCount(),"no shell");
      selectSession(0);
      view.sync();
      view.live->click();
      view.close();
      require(!view.live->isChecked() && engine::remoteConnected(),"stop on close");
      qInfo()<<"PASS read-only processes numeric order, scoped filters, PID changes, live, stale and SFTP-only";
      return;
    }
    if (args.first()=="storagecompare") {
      openStorageComparison();
      auto &view=*storageComparison;
      require(view.servers->count()==3,"storage targets");
      for (auto source:serverSources()) {
        if (source.id==ids[0]) storage::configure(source.storageKey,"/home/test/right/x",storage::Metric::Free,1048576,true);
        if (source.id==ids[1]) storage::configure(source.storageKey,"/home/test/right",storage::Metric::Blocks,1,true);
      }
      bool conflict=false;
      view.factory=[&](int id,auto)->engine::ResourceProbe {
        return [id,ids,conflict] {
          if (id==ids[2]) return Lines{};
          QJsonArray entries;
          int avail=id==ids[0]?1048576:3145728;
          for (auto path:{"/home/test/right","/home/test"}) {
            entries.append(QJsonObject{{"target",path},{"fstype","ext4"},{"maj:min","8:1"},
                           {"size",4194304},{"used",4194304-avail},{"avail",avail}});
            if (conflict) avail+=100;
          }
          auto json=QJsonDocument(QJsonObject{{"filesystems",entries}}).toJson(QJsonDocument::Compact).toStdString();
          return Lines{json,"FSC_MOUNTS",json,"FSC_END"};
        };
      };
      auto refresh=[&] {
        view.refresh->click();
        waitFor([&]{return view.jobs.empty();},"measurements");
      };
      for (int i=0;i<2;++i) view.servers->item(i)->setCheckState(Qt::Checked);
      refresh();
      auto *table=view.table;
      auto row=[&](int server) -> QTreeWidgetItem* {
        for (int i=0;i<table->topLevelItemCount();++i) {
          auto *r=table->topLevelItem(i);
          if (r->data(0,Qt::UserRole).toInt()==ids[server] && (server==2 || r->text(1)=="/home/test/right")) return r;
        }
        require(false,"storage row");return nullptr;
      };
      require(table->topLevelItemCount()==4 && view.totals->text().contains(Mount::space(1048576)) &&
              view.totals->text().contains(Mount::space(3145728)),"dedup");
      require(row(0)->text(3)=="75.0%" && row(0)->text(5)=="Low space" && row(1)->text(5)=="No threshold","comparable");
      table->sortItems(4,Qt::DescendingOrder);
      require(table->topLevelItem(0)->data(0,Qt::UserRole).toInt()==ids[1],"numeric free");
      view.warnings->click();
      require(!row(0)->isHidden() && row(1)->isHidden(),"warning filter");
      view.warnings->click();
      view.maxFree->setValue(2);
      require(!row(0)->isHidden() && row(1)->isHidden(),"free filter");
      view.maxFree->setValue(0);
      table->setCurrentItem(row(1));
      view.open->click();
      require(visibleSession()==ids[1] && right->path()=="/home/test/right","open target");
      auto path=qEnvironmentVariable("DASH_SHOT");
      if (!path.isEmpty()) {
        view.grab().save(path+"/storage.png");
        view.resize(610,420);
        view.grab().save(path+"/small.png");
      }
      view.measured[ids[0]]=QDateTime::currentDateTime().addSecs(-121);
      view.sync();
      require(row(0)->text(5)=="Out of date" && row(0)->text(4)=="Unknown","stale");
      conflict=true;
      view.servers->item(2)->setCheckState(Qt::Checked);
      refresh();
      require(row(2)->text(5)=="Read failed" && row(2)->text(4)=="Unknown" &&
              view.totals->text().count("Incomplete or ambiguous")==3,"failed and ambiguous");
      view.close();
      qInfo()<<"PASS storage selection, dedup, sorting, filters, threshold, open, stale, failed and conflict";
      return;
    }
    if (args.first()=="compare") {
      openComparison();
      auto &view=*comparison;
      auto *table=view.tree;
      require(table->topLevelItemCount()==3 && view.jobs.isEmpty(),"three idle rows");
      auto row=[&](int index)->QTreeWidgetItem*{
        for (int r=0;r<table->topLevelItemCount();++r)
          if (table->topLevelItem(r)->data(0,Qt::UserRole).toInt()==ids[index]) return table->topLevelItem(r);
        return nullptr;
      };
      for (int i=0;i<3;++i) row(i)->setCheckState(0,Qt::Checked);
      view.sync();
      view.selected->click();
      waitFor([&]{return view.jobs.isEmpty();},"all responses");
      for (int i=0;i<3;++i) qInfo()<<i<<row(i)->text(2)<<row(i)->text(3)<<row(i)->text(4)<<row(i)->text(5);
      require(row(0)->data(5,Qt::UserRole+1).toDouble()==100 &&
              row(1)->data(5,Qt::UserRole+1).toDouble()==1000 &&
              row(2)->text(2)=="Read failed","isolated measurement and failure");
      table->sortItems(5,Qt::DescendingOrder);
      require(table->topLevelItem(0)==row(1),"numeric order");
      view.filter->setText(row(1)->text(1));
      require(row(0)->isHidden() && !row(1)->isHidden(),"target filter");
      view.filter->clear();
      table->setCurrentItem(row(1));
      view.sync();
      view.open->click();
      require(visibleSession()==ids[1] && dashboard && dashboard->isVisible(),"correct dashboard");
      dashboard->close();
      const auto shots=qEnvironmentVariable("DASH_SHOT");
      if (!shots.isEmpty()) view.grab().save(shots+"/comparison.png");
      int calls=0;
      view.factory=[&](int id,auto cancel)->engine::ResourceProbe {
        ++calls;
        return [id,slow=ids[0],cancel] {
          if (id==slow) for (int i=0;i<250 && !cancel();++i) QThread::msleep(10);
          return Lines{"FS 500 42 /"};
        };
      };
      engine::credentialsLocked=true;
      view.refresh(0);
      require(!calls,"locked");
      engine::credentialsLocked=false;
      view.one->click();
      waitFor([&]{return view.jobs.isEmpty();},"one response");
      require(calls==1 && row(1)->data(5,Qt::UserRole+1).toInt()==42,"single refresh");
      view.refresh(0);
      waitFor([&]{return !view.jobs.contains(ids[2]);},"fast row");
      require(view.jobs.contains(ids[0]),"other row still pending");
      auto cancelled=view.jobs[ids[0]]->stop;
      view.close();
      require(*cancelled && engine::remoteConnected(),"cancel without disconnect");
      qInfo()<<"PASS comparison identities, failure, filter, sort, open, lock, parallel and cancel";
    }
  };
