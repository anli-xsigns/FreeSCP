  uiCmd["jump-chain-test"]=[&](const QStringList &args) {
    using syncTest::require;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    if (args.first()=="save") {
      o.host="destination.invalid";o.user="test";o.port=22;
      o.jumps={{"127.0.0.1","user0",s8(root+"/id0"),qgetenv("PIN0").toStdString(),qEnvironmentVariableIntValue("JUMP_PORT")},
               {"second.invalid","user1","",qgetenv("PIN1").toStdString(),2222,true}};
      jumpRoute::Editor editor(&window,o.jumps);
      editor.show();
      auto move=[&](QString action) {
        for (auto *b:editor.findChildren<QPushButton*>()) if (b->text()==action) b->click();
      };
      move(FscText::tr("Down"));
      require(editor.entries[0].host=="second.invalid","order");
      move(FscText::tr("Up"));
      auto shots=qEnvironmentVariable("DASH_SHOT");
      if (!shots.isEmpty()) for (int w:{720,480}) {
        editor.resize(w,520);editor.grab().save(shots+"/jumps"+QString::number(w)+".png");
      }
      move(FscText::tr("Remove"));
      require(editor.entries.size()==1,"remove");
      editor.close();
      require(saveSite("Route",o),"save");
      qInfo()<<"PASS saved route";
      return;
    }
    require(siteMetadata("Route",o) && o.jumps.size()==2 && o.jumps[1].host=="second.invalid","restart");
    o.password=qgetenv("TEST_PASS").toStdString();
    require(connectWith(o),"SFTP");
    auto session=visibleSession();
    std::string error;
    require(engine::downloadFromRemote("/payload",s8(root),&error,true),"download");
    auto wait=[&](auto predicate,const char *message) {
      QElapsedTimer timer;
      timer.start();
      while (!predicate() && timer.elapsed()<10000) {
        QApplication::processEvents();
        QThread::msleep(10);
      }
      if (!predicate() && embedded) qInfo()<<embedded->screen->toPlainText().replace(u8(o.password),"*").right(220);
      require(predicate(),message);
    };
    integratedTerminal();
    require(embedded && embedded->running(),"terminal");
    wait([&]{return embedded->screen->toPlainText().contains("password:",Qt::CaseInsensitive);},"auth");
    embedded->screen->send(QByteArray::fromStdString(o.password)+"\r");
    wait([&]{return embedded->screen->toPlainText().contains("READY>");},"terminal login");
    for (int i=0;i<2;++i) {
      auto bad=o;
      bad.jumps[i].pin=o.jumps[1-i].pin;
      auto refused=engine::connect(bad);
      qInfo()<<u8(refused.error).left(120);
      require(!refused.ok && refused.error.find("SSH jump "+std::to_string(i+1))!=std::string::npos,"pin refused");
    }
    auto invalid=o;
    invalid.proxyMethod=3;
    invalid.proxyHost="127.0.0.1";
    invalid.proxyPort=1;
    require(!engine::connect(invalid).ok,"invalid combination");
    auto wrong=o;
    wrong.jumps[1].user="wrong";
    require(!engine::connect(wrong).ok,"authentication refused");
    std::atomic<bool> stop{false};
    auto result=connectionTest::check(o,stop);
    require(result==connectionTest::Success || result==connectionTest::Trust,"test connection");
    stop=true;
    require(connectionTest::check(o,stop)==connectionTest::Cancelled,"cancel");
    require(embedded->running() && engine::activeSessionId()==session &&
      !engine::listRemoteDir("/",&error,true).empty(),"independent sessions");
    delete terminals.data();
    require(engine::reconnect().ok && engine::activeSessionId()==session,"reconnect");
    qInfo()<<"PASS pinned jump chain";
  };
  uiCmd["terminal-test"] = [&](const QStringList &args) {
    using syncTest::require;
    auto profileEdit=[&](const QString &ref,const QString &action,const QString &name,int lines,bool commit) {
      QTimer::singleShot(0,&window,[=] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!action.isEmpty()) d->findChild<QPushButton*>(action)->click();
        if (!name.isEmpty()) {
          d->findChild<QLineEdit*>("profileName")->setText(name);
          d->findChild<QSpinBox*>("lines")->setValue(lines);
          require(d->findChild<QPlainTextEdit*>()->maximumBlockCount()==lines,"preview");
        }
        if (commit) d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        else d->reject();
      });
      require(terminalProfiles::edit(&window,ref)==commit,"profile edit");
    };
    if (args.contains("profiles")) {
      const auto first=terminalProfiles::assigned("First"),second=terminalProfiles::assigned("Second");
      require(first.lines==40 && second.lines==60 && second.name=="Night","restored profiles");
      sshTerminal::Screen screen;
      auto fallback=first;
      fallback.font="FreeSCP-Test-Font-Missing";
      fallback.apply(&screen);
      require(screen.font().family()!=fallback.font,"font fallback");
      screen.display(QByteArray("demo\n").repeated(120));
      require(screen.document()->blockCount()<=40,"scrollback bound");
      profileEdit("First","remove",{},0,true);
      require(terminalProfiles::assigned("First").lines==2000 && terminalProfiles::assigned("Second").lines==60,"delete fallback");
      qInfo()<<"PASS persistent terminal profiles, missing font, scrollback and deletion";
      return;
    }
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    const bool here=args.contains("here");
    o.protocol=here?engine::Protocol::Scp:engine::Protocol::Sftp;
    o.useAgent=false;
    require(connectWith(o),"terminal SFTP");
    auto wait=[&](auto predicate,const char *message) {
      QElapsedTimer timer;
      timer.start();
      while (!predicate() && timer.elapsed()<6000) {
        QApplication::processEvents();
        QThread::msleep(5);
      }
      if (!predicate() && embedded) {
        auto text=embedded->screen->toPlainText().replace(u8(o.password),"[redacted]");
        qInfo()<<embedded->status->text()<<text.right(250);
      }
      require(predicate(),message);
    };
    if (here) {
      const auto path=qEnvironmentVariable("SPECIAL");
      const QString normal="/home/test/safe";
      require(right->navigate(path),"special path selection");
      terminalHere();
      require(embedded && embedded->running(),"open terminal here");
      auto *page=embedded.data();
      wait([&]{return page->screen->toPlainText().contains("password:",Qt::CaseInsensitive);},"auth");
      page->screen->send(QByteArray::fromStdString(o.password)+"\r");
      wait([&]{return page->prompt && page->workingDirectory==path;},"exact shell path");
      page->follow->setChecked(true);
      require(!page->followPath(page->source+1,normal),"reject another session");
      require(right->navigate(normal),"file navigation");
      wait([&]{return page->prompt && page->workingDirectory==normal;},"follow directory");
      require(right->navigate(path),"file navigation special");
      wait([&]{return page->prompt && page->workingDirectory==path;},"literal special path");
      page->screen->send("echo partial");
      require(right->navigate(normal) && !page->prompt,"started typing");
      page->screen->send("\r");
      wait([&]{return page->prompt;},"command complete");
      require(page->workingDirectory==path,"partial input untouched");
      page->screen->send("sleep 1\r");
      require(!page->followPath(page->source,normal),"busy program");
      wait([&]{return page->prompt;},"sleep complete");
      page->reveal->click();
      require(right->path()==path && page->prompt,"reveal without feedback");
      page->follow->setChecked(false);
      require(right->navigate(normal) && page->workingDirectory==path && page->prompt,"detach");
      delete terminals.data();
      qInfo()<<"PASS exact shell cwd, safe follow, no busy or partial input, reverse, detach";
      return;
    }
    auto login=[&](int prompts) {
      integratedTerminal();
      require(embedded && embedded->running(),"ssh running");
      for (int i=0;i<prompts;++i) {
        wait([&]{return embedded->screen->toPlainText().count("password:",Qt::CaseInsensitive)>i;},"SSH password prompt");
        embedded->screen->send(QByteArray::fromStdString(o.password)+"\r");
      }
    };
    auto ready=[&] {
      wait([&]{return embedded->screen->toPlainText().contains("READY>");},"interactive ready");
      require(!embedded->screen->toPlainText().contains(u8(o.password)),"no echo");
    };
    engine::credentialsLocked=true;
    integratedTerminal();
    require(!embedded,"locked");
    engine::credentialsLocked=false;
    if (args.contains("routes")) {
      const auto secret=qEnvironmentVariable("TEST_PROXY_SECRET");
      connOpts.proxyHost="127.0.0.1";
      connOpts.proxyPort=qEnvironmentVariableIntValue("TEST_PROXY_PORT");
      connOpts.proxyUser="test";
      connOpts.proxyPassword=s8(secret);
      connOpts.proxyLocalhost=true;
      auto start=[&](int method,int prompts=1){
        connOpts.proxyMethod=method;
        login(prompts);
        ready();
        require(!embedded->screen->toPlainText().contains(secret),"proxy password private");
        return embedded.data();
      };
      auto *first=start(1);
      auto *second=start(2);
      first->stop();
      require(second->running(),"second proxy session independent");
      auto *third=start(3);
      require(second->running() && third->running(),"parallel tunnels");
      second->stop();
      third->stop();
      connOpts.proxyExceptions="127.0.0.1";
      start(3)->stop();
      connOpts.proxyExceptions.clear();
      connOpts.tunnel=true;
      connOpts.tunnelHost="127.0.0.1";
      connOpts.tunnelUser="test";
      connOpts.tunnelPort=qEnvironmentVariableIntValue("JUMP_PORT");
      auto check=connOpts;
      check.tunnelHost="gateway.invalid";
      check.proxyExceptions="127.0.0.1";
      require(sshTerminal::Route::needed(check),"destination exception does not bypass jump proxy");
      check.proxyExceptions="GATEWAY.invalid";
      require(!sshTerminal::Route::needed(check),"jump exception");
      start(2,2)->stop();
      connOpts.tunnel=false;
      connOpts.proxyPassword="incorrect";
      login(0);
      wait([&]{return !embedded->running();},"authentication failure");
      require(!embedded->screen->toPlainText().contains("password:"),"no direct fallback");
      connOpts.proxyPassword=s8(secret);
      connOpts.proxyPort=qEnvironmentVariableIntValue("TEST_DOWN");
      login(0);
      wait([&]{return !embedded->running();},"proxy unavailable");
      connOpts.proxyPort=qEnvironmentVariableIntValue("TEST_PROXY_PORT");
      login(0);
      embedded->stop();
      const auto root=qEnvironmentVariable("SYNC_ROOT");
      require(QFile::rename(root+"/known_hosts",root+"/good") && QFile::rename(root+"/wrong",root+"/known_hosts"),"swap key");
      login(0);
      wait([&]{return !embedded->running();},"changed key");
      require(embedded->screen->toPlainText().contains("HOST IDENTIFICATION HAS CHANGED"),"key checked");
      connOpts.proxyMethod=5;
      require(!sshTerminal::Route::supported(connOpts),"no unapproved program");
      delete terminals.data();
      std::string why;
      require(!engine::listRemoteDir("/",&why,true).empty() && why.empty(),"SFTP still connected");
      qInfo()<<"PASS proxy routes";
      return;
    }
    login(0);
    embedded->stop();
    require(!embedded->running(),"cancel terminal");
    login(1);
    ready();
    auto *screen=embedded->screen;
    require(screen->toPlainText().contains("Grüße 界") && screen->toPlainText().contains("1X3"),"cursor and unicode");
    terminals->resize(1010,610);
    wait([&]{return screen->toPlainText().contains("RESIZED");},"PTY resize");
    screen->send("x");
    wait([&]{return screen->toPlainText().contains("ACTIVE");},"program running");
    screen->send(QByteArray(1,3));
    wait([&]{return screen->toPlainText().contains("INTERRUPTED");},"interrupt");
    screen->send("!");
    wait([&]{return !embedded->running();},"transport loss");
    require(terminals->pages->tabText(terminals->pages->currentIndex()).contains("Disconnected"),"lost tab");
    terminals->reconnect->click();
    wait([&]{return embedded->screen->toPlainText().contains("password:",Qt::CaseInsensitive);},"reconnect");
    embedded->screen->send(QByteArray::fromStdString(o.password)+"\r");
    ready();
    require(!embedded->screen->toPlainText().contains("ACTIVE"),"no replay");
    auto *one=embedded.data();
    one->screen->send("a");
    wait([&]{return one->screen->toPlainText().contains("LOCATION: first");},"first cwd");
    login(1);
    ready();
    auto *two=embedded.data();
    profileEdit("First","create","Day",40,true);
    profileEdit("First","copy","Copy",50,true);
    const auto id=QSettings().value("terminal/assignments").toMap()["First"];
    auto assignments=QSettings().value("terminal/assignments").toMap();
    assignments["Second"]=id;
    const auto profiles=QSettings().value("terminal/profiles").toMap();
    for (auto it=profiles.begin();it!=profiles.end();++it) {
      require(it.value().toMap().size()==6,"appearance fields only");
      if (it.key()!=id.toString()) assignments["First"]=it.key();
    }
    QSettings().setValue("terminal/assignments",assignments);
    profileEdit("Second",{},"Night",60,true);
    profileEdit("Second",{},"Cancelled",100,false);
    terminalProfiles::assigned("First").apply(one->screen);
    terminalProfiles::assigned("Second").apply(two->screen);
    require(one->screen->maximumBlockCount()==40 && two->screen->maximumBlockCount()==60,"different live profiles");
    qInfo()<<"PASS profile create duplicate rename preview cancel independent limits";

    two->screen->send("p");
    wait([&]{return two->screen->toPlainText().contains("PWD: home");},"independent cwd");
    terminals->pages->setCurrentWidget(one);
    one->screen->send("b");
    terminals->pages->setCurrentWidget(two);
    one->screen->send("p");
    wait([&]{return one->screen->toPlainText().contains("BACKGROUND");},"background");
    require(!one->screen->toPlainText().contains("PWD:") && terminals->current()==two &&
      !two->screen->toPlainText().contains("BACKGROUND"),"active only");
    connPort=qEnvironmentVariableIntValue("SECOND_PORT");
    login(1);
    ready();
    require(embedded->label.contains(QString::number(connPort)) && embedded->label.contains("test@127.0.0.1"),"second server");
    terminals->remove(terminals->pages->currentIndex());
    require(one->running() && two->running(),"close one");
    terminals->detach(one->source);
    require(one->detached && two->detached && one->running(),"file tab is gone");
    while (terminals && terminals->pages->count()) terminals->remove(0);
    delete terminals.data();
    connPort=o.port;
    qInfo()<<"PASS independent tabs, two servers, active input, background output, detached state, reconnect and close";
    connOpts.tunnel=true;
    connOpts.tunnelUser="test";
    connOpts.tunnelHost="127.0.0.1";
    connOpts.tunnelPort=qEnvironmentVariableIntValue("JUMP_PORT");
    login(2);
    ready();
    embedded->stop();
    require(!embedded->running() && engine::remoteConnected(),"SFTP independent");
    std::string error;
    const auto files=engine::listRemoteDir("/",&error,true);
    require(error.empty() && !files.empty(),"SFTP after shell closure");
    connOpts.tunnel=false;
    connPort=qEnvironmentVariableIntValue("NO_SHELL");
    login(1);
    wait([&]{return !embedded->running();},"SFTP-only shell denied");
    require(!embedded->screen->toPlainText().contains("READY>"),"no local fallback");
    connPort=o.port;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    require(QFile::rename(root+"/known_hosts",root+"/good") && QFile::rename(root+"/wrong",root+"/known_hosts"),"change test key");
    login(0);
    wait([&]{return !embedded->running();},"changed key denied");
    require(embedded->screen->toPlainText().contains("HOST IDENTIFICATION HAS CHANGED"),"known host rejection");
    delete terminals.data();
    qInfo()<<"PASS terminal interactive Unicode cursor resize interrupt lock disconnect SFTP-only changed key";
  };
