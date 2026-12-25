  uiCmd["server-sync-test"] = [&](const QStringList & args) {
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
    showPair();
    const QString root = qEnvironmentVariable("SYNC_ROOT");
    auto put = [&](QString name, QByteArray data) {
      QFile file(root + "/" + name);
      require(file.open(QIODevice::WriteOnly) && file.write(data) == data.size(),"fixture");
    };
    QTimer::singleShot(0,&window,[&] {
      auto * d = QApplication::activeModalWidget();
      require(d && d->objectName() == "serverSync","dialog");
      auto * rows = d->findChild<QTableWidget *>();
      auto * direction = d->findChild<QComboBox *>("direction");
      auto * remove = d->findChild<QCheckBox *>();
      auto click = [&](QString name) { d->findChild<QPushButton *>(name)->click(); };
      auto compare = [&](int mode) { direction->setCurrentIndex(mode); click("compare"); };
      auto row = [&](QString path) {
        for (int i=0;i<rows->rowCount();++i) if (rows->item(i,0)->text()==path) return i;
        qInfo() << "missing" << path << rows->rowCount();
        require(false,"preview entry");
        return -1;
      };
      auto choice = [&](QString path) { return static_cast<QComboBox *>(rows->cellWidget(row(path),2)); };
      using namespace serverSync;
      require(!remove->isChecked(),"delete opt in");
      auto *masks=d->findChild<QLineEdit*>("serverExclusions");
      masks->setText("tree/");
      auto *list=d->findChild<QComboBox*>("syncProfiles");
      auto *bar=static_cast<directorySync::ProfileBar*>(list->parentWidget());
      auto pair=bar->current();
      require(pair.refs[0]!=pair.refs[1] && pair.refs[0]!="local" &&
              directorySync::savePair(pair,"Remote pair"),"two server references");
      masks->clear();
      bar->load(directorySync::namedPairs().first());
      require(masks->text()=="tree/" && !d->findChild<QPushButton*>("apply")->isEnabled(),"server profile");
      compare(0);
      for (int r=0;r<rows->rowCount();++r) require(!rows->item(r,0)->text().startsWith("tree"),"server exclusion");
      masks->clear();
      compare(0);
      require(choice("conflict")->currentData()==ToRight && choice("reverse")->currentData()==Ignore,"forward");
      compare(1);
      require(choice("conflict")->currentData()==ToLeft && !QFile::exists(root+"/a/right/reverse"),"reverse preview");
      put("a/right/base","left");
      put("b/right/base","rght");
      compare(2);
      for (QString path : {"base","conflict"}) {
        require(choice(path)->currentData()==Ignore && rows->item(row(path),1)->text()=="Conflict","conflict");
        choice(path)->setCurrentIndex(choice(path)->findData(ToRight));
      }
      rows->item(row("reverse"),0)->setCheckState(Qt::Unchecked);
      put("b/right/base","edit");
      click("apply");
      require(rows->item(row("base"),3)->text()=="Review again","stale target");
      compare(2);
      auto conn = QObject::connect(rows,&QTableWidget::itemChanged,d,[&](QTableWidgetItem * item) {
        if (item->text()=="Done") click("stop");
      });
      click("apply");
      QObject::disconnect(conn);
      require(rows->item(row("reverse"),3)->text()=="Done" && rows->item(row("tree"),3)->text()=="Pending","stop");
      compare(0);
      rows->item(row("conflict"),0)->setCheckState(Qt::Unchecked);
      click("apply");
      compare(1);
      require(rows->rowCount()==1 && row("conflict")==0,"excluded");
      click("apply");
      compare(2);
      require(rows->rowCount()==0,"equal");
      put("a/right/base","only");
      compare(2);
      require(choice("base")->currentData()==ToRight,"one-sided edit");
      Comparison unrelated({pairView->id(0),"a","/","other"},{pairView->id(1),"b","/","pair"});
      require(unrelated.compare(2,false) && unrelated.changes.size()==1 && unrelated.changes[0].conflict,"separate history");
      choice("base")->setCurrentIndex(choice("base")->findData(ToLeft));
      click("apply");
      compare(2);
      require(!rows->rowCount(),"manual direction");
      put("b/right/extra","one");
      remove->setChecked(true);
      auto confirm = [&](QMessageBox::StandardButton answer) {
        QTimer::singleShot(0,d,[answer] {
          auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          require(box && box->defaultButton()==box->button(QMessageBox::Cancel),"confirm deletion");
          box->button(answer)->click();
        });
        click("apply");
      };
      compare(0);
      require(choice("extra")->currentData()==DeleteRight,"delete preview");
      confirm(QMessageBox::Cancel);
      put("b/right/extra","two");
      confirm(QMessageBox::Yes);
      require(rows->item(row("extra"),3)->text()=="Review again","stale deletion");
      const auto link = root+"/a/right/link";
      require(QFile::link(root+"/a/right/base",link),"link fixture");
      compare(0);
      require(!d->findChild<QPushButton *>("apply")->isEnabled() && QFile::exists(root+"/b/right/extra"),"incomplete");
      QFile::remove(link);
      compare(0);
      confirm(QMessageBox::Yes);
      compare(2);
      require(!rows->rowCount() && !QFile::exists(root+"/b/right/extra"),"clean repeat");
      click("stop");
    });
    pairView->synchronize();
    bool deleted=false;
    for (const auto &id:syncLog::ids()) {
      for (auto entry:syncLog::read(id)["rows"].toArray()) {
        const auto row=entry.toArray();
        deleted|=row.at(0)=="extra" && row.at(1).toInt()==3 && row.at(2).toInt()==syncLog::Done;
      }
    }
    require(deleted,"logged deletion");
  };
