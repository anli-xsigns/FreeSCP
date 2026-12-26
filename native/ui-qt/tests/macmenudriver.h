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
      toggle(true);
      toggle(true);
      return;
    }
    require(macMenu::Status::enabled(),"restart");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    require(saveSite("Fixture",o),"save");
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
