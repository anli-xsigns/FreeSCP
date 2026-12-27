  uiCmd["server-view-test"]=[&](const QStringList &args) {
    using syncTest::require;
    using namespace serverResources;
    QList<int> ids;
    for (int i=0;i<3;++i) {
      engine::ConnectOptions o;
      o.host="127.0.0.1";
      o.port=qgetenv("TEST_PORTS").split(',')[i].toInt();
      o.password=qgetenv("TEST_PASS").split(',')[i].toStdString();
      o.user="test";
      o.protocol=i==2?engine::Protocol::Sftp:engine::Protocol::Scp;
      require(connectWith(o),"comparison endpoint");
      ids<<visibleSession();
      tabBar->setTabText(tabBar->currentIndex(),"Same");
    }
    auto waitFor=[&](auto predicate,const char *message) {
      QElapsedTimer t;
      t.start();
      while (!predicate() && t.elapsed()<13000) {QApplication::processEvents();QThread::msleep(8);}
      require(predicate(),message);
    };
    if (args.first()=="compare") {
      openComparison();
      auto &view=*comparison;
      auto *table=view.tree;
      require(table->topLevelItemCount()==3 && view.jobs.isEmpty(),"three idle rows");
      auto row=[&](int index)->QTreeWidgetItem*{
        for (int r=0;r<table->topLevelItemCount();++r)
          if (table->topLevelItem(r)->data(0,Qt::UserRole).toInt()==ids[index]) return table->topLevelItem(r);
        return nullptr;
      };
      for (int i=0;i<3;++i) row(i)->setCheckState(0,Qt::Checked);
      view.sync();
      view.selected->click();
      waitFor([&]{return view.jobs.isEmpty();},"all responses");
      for (int i=0;i<3;++i) qInfo()<<i<<row(i)->text(2)<<row(i)->text(3)<<row(i)->text(4)<<row(i)->text(5);
      require(row(0)->data(5,Qt::UserRole+1).toDouble()==100 &&
              row(1)->data(5,Qt::UserRole+1).toDouble()==1000 &&
              row(2)->text(2)=="Read failed","isolated measurement and failure");
      table->sortItems(5,Qt::DescendingOrder);
      require(table->topLevelItem(0)==row(1),"numeric order");
      view.filter->setText(row(1)->text(1));
      require(row(0)->isHidden() && !row(1)->isHidden(),"target filter");
      view.filter->clear();
      table->setCurrentItem(row(1));
      view.sync();
      view.open->click();
      require(visibleSession()==ids[1] && dashboard && dashboard->isVisible(),"correct dashboard");
      dashboard->close();
      const auto shots=qEnvironmentVariable("DASH_SHOT");
      if (!shots.isEmpty()) view.grab().save(shots+"/comparison.png");
      int calls=0;
      view.factory=[&](int id,auto cancel)->engine::ResourceProbe {
        ++calls;
        return [id,slow=ids[0],cancel] {
          if (id==slow) for (int i=0;i<250 && !cancel();++i) QThread::msleep(10);
          return Lines{"FS 500 42 /"};
        };
      };
      engine::credentialsLocked=true;
      view.refresh(0);
      require(!calls,"locked");
      engine::credentialsLocked=false;
      view.one->click();
      waitFor([&]{return view.jobs.isEmpty();},"one response");
      require(calls==1 && row(1)->data(5,Qt::UserRole+1).toInt()==42,"single refresh");
      view.refresh(0);
      waitFor([&]{return !view.jobs.contains(ids[2]);},"fast row");
      require(view.jobs.contains(ids[0]),"other row still pending");
      auto cancelled=view.jobs[ids[0]]->stop;
      view.close();
      require(*cancelled && engine::remoteConnected(),"cancel without disconnect");
      qInfo()<<"PASS comparison identities, failure, filter, sort, open, lock, parallel and cancel";
    }
  };
