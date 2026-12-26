  uiCmd["menu-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    require(QFile::exists(root+"/.sync-test"),"isolated profile");
    auto toggle=[&](bool enabled) {
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *box=d ? d->findChild<QCheckBox*>("macMenu") : nullptr;
        require(box,"menu preference");
        box->setChecked(enabled);
        d->accept();
      });
      showPreferences();
      require(macMenu::Status::enabled()==enabled,"setting saved");
    };
    if (args.first()=="init") {
      require(!macMenu::Status::enabled(),"default");
      require(!QSettings().value("menu/stayRunning",false).toBool(),"close default");
      QTimer::singleShot(0,&window,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *box=d->findChild<QCheckBox*>("stayRunning");
        require(box && !box->isChecked(),"default close");
        box->setChecked(true);
        d->findChild<QCheckBox*>("macMenu")->setChecked(true);
        d->accept();
      });
      showPreferences();
      require(macMenu::Status::enabled() && QSettings().value("menu/stayRunning").toBool(),"stored settings");
      return;
    }
    require(macMenu::Status::enabled()==(args.first()!="background"),"restart");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    if (args.first()!="background") require(saveSite("Fixture",o),"save");
    QSettings s;
    s.setValue("sites/Fixture/favorite",true);
    s.setValue("workspaces/LocalFixture",workspace::encode({workspace::Tab{{},"LocalFixture",{},root,root,true,false,true}}));
    auto signal=[&](QString name) {
      QFile f(root+"/"+name);
      require(f.open(QIODevice::WriteOnly),"signal");
    };
    auto wait=[&](auto ready) {
      QElapsedTimer t; t.start();
      while (!ready()) {
        require(t.elapsed()<28000,"menu timeout");
        QCoreApplication::processEvents(QEventLoop::AllEvents,40);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
    };
    if (args.first()=="background") {
      require(s.value("menu/stayRunning").toBool(),"persist close option");
      require(connectWith(o),"real SFTP");
      left->navigate(root+"/watch");
      right->navigate("/");
      const int watched=engine::activeSessionId();
      QTimer::singleShot(0,&window,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        d->findChild<QCheckBox*>("existingOnly")->setChecked(true);
        d->findChild<QPushButton*>("watchStart")->click();
        d->findChild<QPushButton*>("watchHide")->click();
      });
      doKeepUpToDate();
      require(activeWatches().size()==1,"watch");
      window.close();
      require(!window.isVisible(),"hide on close");
      QFile edit(root+"/watch/tracked");
      require(edit.open(QIODevice::WriteOnly) && edit.write("changed")==7,"edit");
      edit.close();
      wait([&]{QFile f(root+"/right/tracked");return f.open(QIODevice::ReadOnly) && f.readAll()=="changed";});
      require(!window.isVisible() && !macMenu::Status::enabled(),"watch completed while hidden");
      signal("hidden");
      wait([&]{return window.isVisible();});
      require(engine::activeSessionId()==watched && activeWatches().size()==1,"same session");
      stopWatches();
      pauseAll->trigger();
      submit({root+"/three"},root+"/out",false,false,false);
      require(queuePaused && !openJobs().isEmpty(),"paused transfer");
      bool quitPrompt=false;
      QTimer prompt;
      QObject::connect(&prompt,&QTimer::timeout,[&]{
        if (auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
          quitPrompt=box->text().contains("Open transfers");
          if (quitPrompt) {
            prompt.stop();
            qInfo()<<"PASS quit prompt with pending transfer";
            require(box->defaultButton()->text()=="Keep working","default choice");

          }
        }
      });
      prompt.start(50);
      signal("quitTest");
      wait([&]{return quitPrompt && !QApplication::activeModalWidget();});
      require(!openJobs().isEmpty() && window.isVisible(),"quit cancelled");
      window.close();
      qInfo()<<"PASS cancelled quit; resuming";
      resumeAll->trigger();
      wait([&]{return QFileInfo::exists(root+"/out/three") && running.isEmpty();});
      require(!window.isVisible(),"transfer completed while hidden");
      qInfo()<<"PASS hidden transfer";
      toggle(true);
      window.hide();
      signal("menuRestore");
      wait([&]{return window.isVisible();});
      require(engine::activeSessionId()==watched && openJobs().isEmpty(),"same session via menu");
      qInfo()<<"PASS close, hidden SFTP watch, Dock, Cmd+Q cancellation, hidden transfer and menu reopen";
      return;
    }
    signal("ready");
    wait([&]{return queuePaused;});
    submit({root+"/one",root+"/two"},root+"/out",false,false,false);
    queueDock->hide();
    signal("paused");
    wait([&]{return queueDock->isVisible();});
    wait([&]{return !queuePaused && QFileInfo::exists(root+"/out/two") && running.isEmpty();});
    require(QFileInfo::exists(root+"/out/one"),"copy");
    queueStatus(rowOf(nextJob),"failed: synthetic private error");
    require(menuFailed,"error indicator");
    signal("copied");
    wait([&]{return !tabSessions.empty();});
    require(!tabSessions.back().siteId.isEmpty(),"favorite");
    signal("favorite");
    wait([&]{return tabSessions.size()==2;});
    signal("recent");
    wait([&]{return tabSessions.size()==3;});
    require(tabSessions.back().session<0,"local workspace");
    toggle(false);
    signal("disabled");
    wait([&]{return QFileInfo::exists(root+"/done");});
    qInfo()<<"PASS native menu, restart, pause, queue, resume, favorite, recent and workspace";
  };
