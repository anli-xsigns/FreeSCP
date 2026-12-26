  uiCmd["workflow-test"] = [&](const QStringList &args) {
    using syncTest::require;
    using namespace workflows;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const bool fresh=args.first()=="create";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qgetenv("TEST_PORTS").split(',').first().toInt();
    o.user="test";
    if (fresh) require(saveSite("Project",o),"site");
    require(loadSite("Project",o),"retained site");
    o.password=qgetenv("TEST_PASS").split(',').first().toStdString();
    require(connectWith(o),"test session");
    auto ctx=workflowContext();
    require(ctx.current(),"bound session");
    if (!fresh) {
      require(workflows::read().size()==2,"definitions persist");
      const auto events=automation::runs();
      require(events.size()==4,"each project run recorded once");
      int passed=0;
      for (const auto &event:events) {
        require(event["kind"]=="workflow" && event["source"]=="app","project trigger");
        if (event["status"]=="completed") {
          ++passed;
          const auto links=event["logs"].toArray();
          require(!links.isEmpty() && syncLog::ids().contains(links.first().toString()),"project sync reference");
        }
      }
      require(passed==2,"project results");
      for (const auto &f:workflows::read()) {
        bool ok=false;
        const auto text=preview(ctx,f,ok);
        require(ok==(f.name=="A"),"missing profile marker");
        require(!text.contains(QString::fromStdString(o.password)),"no password");
      }
      QTimer::singleShot(0,&window,[] {
        qobject_cast<QDialog*>(QApplication::activeModalWidget())->reject();
      });
      manage(&window,ctx);
      qInfo()<<"PASS restart without execution";
      return;
    }
    commands::Command cmd{{},"check",root+"/check",false,{"{path}"}};
    commands::Command fail{{},"failure","/usr/bin/false",false,{}};
    require(commands::store(cmd) && commands::store(fail),"commands");
    auto make=[&](QString name) {
      directoryPairs::Pair pair{name,root+"/"+name,"/"+name};
      require(directoryPairs::store(ctx.scope,{},pair),"pair");
      directorySync::NamedPair p{pair.local,pair.remote,{"local",ctx.profile.key+"@"+ctx.profile.endpoint}};
      require(directorySync::savePair(p,name),"profile");
      Flow f{{},name,ctx.connection};
      for (const auto &s:choices(ctx))
        if (s.folders.name==name || s.sync.id==p.id || s.command.id==cmd.id) {
          f.keys<<s.key;
          f.titles<<s.title;
        }
      require(f.keys.size()==3 && workflows::save(f),"flow");
      return f;
    };
    auto a=make("A"),b=make("B");
    auto copy=a;
    copy.id.clear();
    copy.name="copy";
    require(workflows::save(copy) && copy.id!=a.id,"duplicate");
    copy.keys.swapItemsAt(0,1);
    copy.titles.swapItemsAt(0,1);
    require(workflows::save(copy),"edit");
    QSettings().remove("projectFlows/"+copy.id);
    auto test=[&](Flow f,bool stop,bool success) {
      QStringList results;
      for (const auto &title:f.titles) results<<title+" pending";
      int confirmations=0;
      QTimer timer;
      bool acting=false;
      QObject::connect(&timer,&QTimer::timeout,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (acting || !d) return;
        acting=true;
        if (auto *compare=d->findChild<QPushButton*>("syncCompare")) {
          if (stop) d->reject();
          else {
            compare->click();
            auto *apply=d->findChild<QPushButton*>("syncApply");
            require(apply->isEnabled(),"sync approval");
            apply->click();
          }
        } else if (d->windowTitle()=="Confirm command") {
          ++confirmations;
          d->accept();
        } else if (d->windowTitle()=="Command result") d->reject();
        acting=false;
      });
      timer.start(20);
      gTransferRunning=true;
      bool done=workflows::run(&window,ctx,f,results);
      gTransferRunning=false;
      timer.stop();
      qInfo()<<results;
      require(done==success && confirmations==(stop?1:2),"explicit confirmations");
      require(success?results[1].contains("Synchronization log"):results.last().endsWith("pending"),"evidence or stop");
    };
    test(a,false,true);
    test(b,true,false);
    auto failure=b;
    for (const auto &s:choices(ctx)) if (s.command.id==fail.id) {
      failure.keys[1]=s.key;
      failure.titles[1]=s.title;
    }
    test(failure,false,false);
    test(b,false,true);
    auto other=ctx;
    other.connection="other";
    bool ok=true;
    preview(other,a,ok);
    require(!ok,"foreign connection");
    for (auto p:directorySync::namedPairs()) if (p.name=="B") {
      QSettings().remove("syncProfiles/"+p.id);
      p.id.clear();
      require(directorySync::savePair(p,"B"),"new identity");
    }
    preview(ctx,b,ok);
    require(!ok,"same-name replacement");
    qInfo()<<"PASS two projects, reorder, cancel, failure, evidence, replacement";
  };
