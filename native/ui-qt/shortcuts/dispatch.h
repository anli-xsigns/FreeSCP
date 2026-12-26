  shortcuts::handle=[&](int kind,QString reference,QString path) -> shortcuts::Result {
    using namespace shortcuts;
    externalLaunch=true;
    if (portable::active() || engine::credentialsLocked) return Locked;
    if (handlingRequest || busy() || attempt || tabSwitching || QApplication::activeModalWidget()) return Busy;
    handlingRequest=true;
    auto reset=qScopeGuard([&]{handlingRequest=false;});
    if (window.isMinimized()) window.showNormal();
    window.show();
    window.raise();
    window.activateWindow();
    if (kind==2) {
      QList<directorySync::NamedPair> matches;
      for (const auto &pair:directorySync::namedPairs())
        if (pair.id==reference || pair.name==reference) matches.append(pair);
      if (matches.size()!=1 || !matches.first().valid()) return Missing;
      const auto &p=matches.first();
      if (p.refs.first()!="local") {
        serverSync::Remote sides[2];
        if (!scheduler.resolve(p,0,sides[0]) || !scheduler.resolve(p,1,sides[1]) ||
            sides[0].session==sides[1].session || sides[0].identity==sides[1].identity) return Inactive;
        sides[0].root=p.left;
        sides[1].root=p.right;
        for (auto &side:sides) side.label=workspace::profileName(side.siteId);
        const auto previous=engine::activeSession();
        gTransferRunning=true;
        serverSync::Preview preview(&window,sides[0],sides[1]);
        preview.selectProfile(p);
        preview.exec();
        engine::switchSession(previous);
        gTransferRunning=false;
        dispatch();
        return preview.submitted() ? Delivered : Cancelled;
      }
      const bool local=p.refs.last()=="local";
      auto profile=directorySync::Profile::local(p.left,p.right);
      if (!local) {
        if (!right->isRemote() || !engine::remoteConnected() || curTab<0) return Inactive;
        const auto tab=tabBar->tabData(curTab).toStringList();
        profile={tab.value(2),tab.value(3)};
        if (profile.key+"@"+profile.endpoint!=p.refs.last()) return Inactive;
      }
      auto record=directorySync::showDialog(&window,p.left,p.right,local,profile,p.name,{},&p);
      return record.isEmpty()?Cancelled:Delivered;
    }
    if (kind!=0 && kind!=1) return Missing;
    const auto name=savedSiteNames().contains(reference)?reference:workspace::profileName(reference);
    if (name.isEmpty()) return Missing;
    if (kind==1 && (!QDir::isAbsolutePath(path) || !QFileInfo(path).isFile() ||
        QFileInfo(path).isSymLink() || !finderUpload::readable(path))) return Invalid;
    const auto id=QSettings().value("sites/"+name+"/siteId").toString();
    if (id.isEmpty()) return Missing;
    if (transferSite()!=id || !engine::remoteConnected()) {
      secrets::askAgain();
      engine::ConnectOptions options;
      if (!loadSite(name,options) || u8(options.siteId)!=id) return Missing;
      if (engine::credentialsLocked) return Locked;
      if (!connectWith(options)) return Cancelled;
    }
    if (transferSite()!=id || !engine::remoteConnected()) return Inactive;
    if (kind==0) return Delivered;
    return confirmUpload({path},{}) ? Delivered : Cancelled;
  };
  freeScpSetShortcutHandler(shortcuts::invoke);
