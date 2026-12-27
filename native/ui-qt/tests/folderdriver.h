  uiCmd["folders"]=[&](const QStringList &args){
    using syncTest::require;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    auto local=root+"/local",start=root+"/start";
    auto check=[](FilePanel *panel,QString path) {
      bool marker=false,caption=false;
      for(const auto &e:panel->entries()) if(e.name=="marker") marker=true;
      for(auto *w:panel->findChildren<QWidget*>()) if(w->accessibleName()==path) caption=true;
      if(!marker || !caption || panel->path()!=path) qInfo()<<panel->path()<<path<<marker<<caption;
      require(marker && caption && panel->path()==path,"listing and caption");
    };
    auto open=[&](QString name,bool recent,QString l,QString r){
      QTimer::singleShot(0,[=]{
        auto *dlg=QApplication::activeModalWidget();
        auto *tree=dlg->findChild<QTreeWidget*>();
        for(auto *item:tree->findItems(name,Qt::MatchExactly|Qt::MatchRecursive)){
          bool link=item->parent() && item->parent()->text(0)=="Recent connections";
          if(link!=recent) continue;
          tree->clearSelection();tree->setCurrentItem(item);
          if(recent) tree->itemDoubleClicked(item,0);
          else dlg->findChild<QPushButton*>("loginAction")->click();
          return;
        }
        require(false,"missing list entry");
      });
      doConnect();require(right->isRemote(),"connection");check(left,l);check(right,r);
    };
    engine::ConnectOptions o;
    if(args.first().startsWith("scp")){
      if(args.first()=="scp"){
        o.protocol=engine::Protocol::Scp;o.port=qEnvironmentVariableIntValue("TEST_PORT");
        o.host="127.0.0.1";o.user="test";o.password=qgetenv("SYNC_PASSWORD").toStdString();
        o.localDir=s8(start);
        require(saveSite("A",o),"save SCP");
        open("A",false,start,"/home/test");
        require(left->navigate(local) && right->navigate("/") && right->navigate("/daten")
                && right->navigate("/daten/Filme"),"nested folders");
        doDisconnect();
      }
      open("A",true,local,"/daten/Filme");
      qInfo()<<"SCP opening history"<<right->history->paths;
      require(right->history->paths.first()=="/daten/Filme","first listing must be the saved folder");
      require(left->history->paths.first()==local,"first local listing");
      closeTab(curTab);
      if(args.first()=="scp-restart"){
        open("A",false,local,"/daten/Filme");
        require(left->navigate(start),"change only local");
        doDisconnect();
        open("A",true,start,"/daten/Filme");
        doDisconnect();
      }
      qInfo()<<"PASS SCP"<<args.first();
      return;
    }
    if(args.first()=="seed"){
      o.protocol=engine::Protocol::Ftp;o.port=qEnvironmentVariableIntValue("TEST_PORT");
      o.host="127.0.0.1";o.user="user";o.password="fixture";
      o.localDir=s8(start);o.remoteDir="/base";
      require(saveSite("A",o) && saveSite("B",o),"save");
      open("A",false,start,"/base");
      require(left->navigate(local) && right->navigate("/remote"),"pair");
      QString why;
      require(!left->navigate(root+"/missing",&why) && !right->navigate("/missing",&why),"failed navigation");
      doDisconnect();open("A",true,local,"/remote");
      int background=curTab;
      open("B",false,start,"/base");closeTab(background);
      closeTab(curTab);open("A",false,local,"/remote");
      require(right->navigate("/"),"root");closeTab(curTab);open("A",true,local,"/");
      require(left->navigate(start) && right->navigate("/base"),"first tab");
      open("A",false,local,"/");
      require(right->navigate("/remote"),"active");
      tabBar->setCurrentIndex(curTab-1);tabBar->setCurrentIndex(curTab+1);
      qInfo()<<"PASS disconnect, recent, close, background, root and failed navigation";
    } else {
      open("A",true,local,"/remote");doDisconnect();
      require(loadSite("A",o) && o.remoteDir=="/base" && u8(o.localDir)==start,"configured defaults");
      rememberSiteFolders(u8(o.siteId),root+"/missing","/remote");
      open("A",false,start,"/remote");closeTab(curTab);
      rememberSiteFolders(u8(o.siteId),local,"/missing");
      open("A",true,local,"/base");closeTab(curTab);
      rememberSiteFolders(u8(o.siteId),local,"/remote");
      o.remoteDir="/";require(connectWith(o),"explicit");check(left,local);check(right,"/");
      closeTab(curTab);open("B",true,start,"/base");
      qInfo()<<"PASS restart active wins, independent fallbacks, explicit remote and isolated IDs";
    }
  };
