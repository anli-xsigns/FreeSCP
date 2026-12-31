  uiCmd["dock-test"] = [&](const QStringList &args) {
    extern QImage dockImage(QString &);
    using syncTest::require;
    QString badge;
    for (quint64 id:{41,42,43,44}) records[id].id=id;
    totals.add(41,100);
    totals.add(42,300);
    running={41,42};
    totals.update(41,50,10);
    totals.update(42,50,20);
    showTotals();
    if (args.first()=="restart") {
      require(dockAll && !showDock,"preference after restart");
      require(dockImage(badge).isNull(),"no overlay after restart");
      require(badge.isEmpty(),"no counter after restart");
      running.clear();
      qInfo()<<"PASS Dock preference persistence";
      return;
    }
    auto image=dockImage(badge);
    require(badge=="2" && image.width()==128 && summary->text().contains("25%"),"weighted progress");
    auto bar=[&](const QImage &frame) {
      int lit=0;
      for (int x=14;x<114;++x) if (frame.pixelColor(x,109).value()>110) ++lit;
      return lit;
    };
    require(qAbs(bar(image)-25)<=1,"25 percent fill");
    parked.insert(41);
    refreshDock();
    require(dockImage(badge)==image && badge=="1","only active");
    parked.insert(42);
    refreshDock();
    require(dockImage(badge)!=image && badge.isEmpty(),"paused");
    parked.clear();
    refreshDock();
    require(dockImage(badge)==image && badge=="2","resumed");
    totals.add(43,-1);
    showTotals();
    const auto unknown=dockImage(badge);
    require(!summary->text().contains('%') && unknown!=image && unknown.pixelColor(20,109).value()<110,
            "indeterminate");
    totals.add(44,100);
    parked.insert(42);
    refreshDock();
    require(!dockAll && dockImage(badge)==unknown && badge=="1","default running only");
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      require(d,"count preferences");
      d->findChild<QComboBox*>("dockCount")->setCurrentIndex(1);
      d->accept();
    });
    showPreferences();
    require(dockAll && dockImage(badge)==unknown && badge=="4","running, parked, two waiting");
    parked.insert(41);
    refreshDock();
    require(dockImage(badge)!=unknown && badge=="4","all paused");
    parked.clear();
    refreshDock();
    require(dockImage(badge)==unknown && badge=="4","all resumed");
    int leftOpen=4;
    for (auto id:{43,42,41,44}) { // cancel, fail, finish, cancel
      running.remove(id);
      totals.remove(id);
      showTotals();
      if (--leftOpen) require(!dockImage(badge).isNull() && badge==QString::number(leftOpen),"terminal rows excluded");
    }
    running.clear();
    showTotals();
    require(dockImage(badge).isNull() && badge.isEmpty(),"clear");
    totals.add(44,100);
    running.insert(44);
    showTotals();
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      require(d,"preferences");
      d->findChild<QCheckBox*>("macDockProgress")->setChecked(false);
      d->accept();
    });
    showPreferences();
    require(!showDock && dockImage(badge).isNull() && badge.isEmpty(),"disable");
    running.clear();
    qInfo()<<"PASS Dock tile image, weighted 25%, badge, pause, resume, unknown and removal";
  };
