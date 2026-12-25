  uiCmd["panel-test"] = [&](const QStringList & args) {
    using syncTest::require;
    QList<int> tabs;
    for (int i : {0,1}) {
      engine::ConnectOptions options;
      options.host = "127.0.0.1";
      options.port = qgetenv("TEST_PORTS").split(',').at(i).toInt();
      options.user = "test";
      options.password = qgetenv("TEST_PASS").split(',').at(i).toStdString();
      options.protocol = engine::Protocol::Sftp;
      require(connectWith(options), "connect test endpoint");
      tabs << tabBar->currentIndex();
      tabBar->setTabText(tabs.last(), "Same");
    }
    tabBar->setCurrentIndex(tabs[0]);
    left->navigate(qEnvironmentVariable("SYNC_ROOT")+"/a/right");
    auto menu = [&](FilePanel * pane, int index, bool hidden, bool trigger) {
      auto * header = pane->view()->horizontalHeader();
      const int n = pane->isRemote() ? 6 : 4;
      header->customContextMenuRequested(QPoint(10,10));
      auto * popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      require(popup && popup->actions().size()==n+2,"columns");
      auto actions = popup->actions();
      require(!actions[0]->isEnabled() && actions[0]->isChecked(),"name fixed");
      require(actions[index]->isChecked()!=hidden && header->isSectionHidden(index)==hidden,"column state");
      if (trigger) actions[index]->trigger();
      popup->close();
    };
    for (auto * pane : {left,right}) {
      const int index = pane==left ? 1 : 4;
      const bool initial = args.first()=="initial";
      pane->selectNames({"plain"});
      const auto path = pane->path();
      const auto title = pane->view()->model()->headerData(index,Qt::Horizontal);
      menu(pane,index,!initial && (args.first()=="restart" || pane==right),initial);
      require(pane->selectedItems().contains("plain") && path==pane->path() &&
              title==pane->view()->model()->headerData(index,Qt::Horizontal),"stable selection");
      if (initial) {
        menu(pane,index,true,true);
        menu(pane,index,false,true);
      }
    }
    tabBar->setCurrentIndex(tabs[1]);
    menu(right,4,true,false);
    tabBar->setCurrentIndex(tabs[0]);
    if (args.first()=="restart") {
      left->view()->horizontalHeader()->customContextMenuRequested(QPoint(10,10));
      auto * popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      popup->actions().last()->trigger();
      popup->close();
      menu(left,1,false,false);
      menu(right,4,true,false);
    }
  };
