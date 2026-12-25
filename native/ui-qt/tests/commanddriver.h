  uiCmd["commands-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const bool shell=args.first()=="scp";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=shell ? engine::Protocol::Scp : engine::Protocol::Sftp;
    require(connectWith(o),"test connection");
    using namespace commands;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const QStringList names{"ä space ' \" $() & ;","second"};
    Target t{shell?QString("/home/test"):root+"/local","fixture",names,shell?engine::activeSessionId():0,shell};
    Command c{{},"test",t.folder+"/probe",shell,{"{name}","{path}","{selection}"}};
    require(commands::store(c) && list().size()==1,"persist");
    c.name="renamed";
    require(commands::store(c) && list().first().name==c.name,"edit");
    auto unknown=c;
    unknown.args<<"{typo}";
    require(!commands::store(unknown) && expand(unknown,t).isEmpty(),"unknown token");
    require(engine::commandAvailable(engine::activeSessionId())==shell,"no fallback");
    const auto calls=expand(c,t);
    require(calls.size()==2 && calls.first().size()==5,"arguments");
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      const auto text=d->findChild<QPlainTextEdit*>()->toPlainText();
      require(text.contains(t.folder) && text.contains(render(calls.first())),"preview");
      d->reject();
    });
    require(!launch(&window,c,t).success,"declined");
    const auto never=[] { return false; };
    auto first=execute(t,calls,never);
    qInfo()<<first.text;
    require(first.success && first.completed==2 && first.text.contains("probe-out"),"success");
    c.args=QStringList{"fail","{path}"};
    auto failure=execute(t,expand(c,t),never);
    qInfo()<<failure.text;
    require(!failure.success && failure.completed==1 && failure.text.contains("probe-error") &&
            failure.text.contains("Exit status 7"),"error and status");
    c.args=QStringList{"wait","{name}"};
    QElapsedTimer elapsed;
    elapsed.start();
    auto cancelled=execute(t,expand(c,t),[&]{return elapsed.elapsed()>120;});
    require(cancelled.cancelled && !cancelled.success && cancelled.completed<=1,"cancel");
    if (shell) {
      ++t.session;
      require(!execute(t,calls,never).success,"changed tab");
      --t.session;
      engine::closeSession(engine::activeSession());
      const auto lost=execute(t,calls,never);
      require(!lost.success && !lost.completed && lost.text.contains("discarded"),"lost session");
    }
    QSettings().remove("customCommands/"+c.id);
    require(list().isEmpty(),"removed");
    qInfo()<<"PASS commands"<<args.first();
  };
