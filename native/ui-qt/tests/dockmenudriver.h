  uiCmd["dock-menu-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    require(QFile::exists(root+"/.sync-test"),"isolated profile");
    require(!macMenu::Status::enabled(),"no status icon");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    require(saveSite("Fixture",o),"save");
    QSettings s;
    s.setValue("sites/Fixture/favorite",true);
    s.setValue("sites/Fixture/folder","A");
    s.setValue("security/idleVerifier",u8(engine::masterVerifier("fixture-passphrase")));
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
    window.showMinimized();
    signal("ready");
    wait([&]{return queueDock->isVisible() && window.isActiveWindow();});
    require(tabSessions.empty(),"queue only");
    signal("queue");
    wait([&]{return !tabSessions.empty();});
    require(tabSessions.size()==1 && tabSessions.back().siteId==s.value("sites/Fixture/siteId").toString(),"favorite");
    require(renameSite("Fixture","Updated"),"rename");
    s.setValue("sites/Updated/folder","B");
    signal("renamed");
    wait([&]{return tabSessions.size()==2;});
    require(tabSessions.back().session<0,"workspace");
    secrets::expire();
    signal("locked");
    wait([&]{return QFileInfo::exists(root+"/checked");});
    require(secrets::resume("fixture-passphrase"),"unlock");
    deleteSite("Updated");
    signal("deleted");
    wait([&]{return QFileInfo::exists(root+"/done");});
    require(tabSessions.size()==2,"no unintended login");
    qInfo()<<"PASS native Dock menu, queue, favorite, rename, workspace, lock and removal";
  };
