  uiCmd["existing-test"] = [&](const QStringList &args) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password="fixture";
    require(connectWith(o),"watcher SFTP");
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    left->navigate(root+"/local");
    right->navigate("/");
    const bool fresh=args.first()=="create";
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *box=d->findChild<QCheckBox*>("existingOnly");
      auto *del=d->findChild<QCheckBox*>("delete");
      auto *masks=d->findChild<QLineEdit*>("existingMasks");
      require(box && box->isEnabled() && box->isChecked()!=fresh,"per-pair default and restart");
      if (!fresh) {
        require(masks->text()=="*.log; ./skip/","persisted exclusions");
        auto *remote=d->findChild<QLineEdit*>("remote");
        remote->setText("/other");
        require(!box->isChecked(),"independent target");
        remote->setText("/");
        require(box->isChecked(),"original pair");
      }
      del->setChecked(true);
      box->setChecked(true);
      require(!del->isEnabled(),"no deletion");
      d->findChild<QCheckBox*>("initial")->setChecked(fresh || args.first()=="disconnect");
      masks->setText("*.log; ./skip/");
      if (fresh) {
        QTimer::singleShot(5100,d,[d] { d->findChild<QPushButton*>("watchStop")->click(); });
      }
    });
    doKeepUpToDate();
    bool updated=false,excluded=false;
    for (const auto &id:syncLog::ids()) {
      const auto run=syncLog::read(id);
      require(run["source"].toInt()==syncLog::Watch,"watch trigger");
      for (auto entry:run["rows"].toArray()) {
        const auto row=entry.toArray();
        updated|=row.at(0)=="sub/update" && row.at(2).toInt()==syncLog::Done;
        excluded|=row.at(0)=="ignored.log" && row.at(2).toInt()==syncLog::Excluded;
      }
    }
    require(updated && excluded,"watch log");
    qInfo()<<"PASS existing-only watcher"<<args.first();
  };
