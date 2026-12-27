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
    if (args.first()=="background") {
      QPointer<QDialog> original;
      auto wait=[](int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();};
      auto edit=[&](QString name,QByteArray data){
        QFile f(root+"/local/"+name);
        require(f.open(QIODevice::WriteOnly) && f.write(data)==data.size(),"fixture change");
      };
      QTimer::singleShot(0,&window,[&]{
        original=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        original->findChild<QCheckBox*>("initial")->setChecked(false);
        original->findChild<QPushButton*>("watchStart")->click();
        original->findChild<QPushButton*>("watchHide")->click();
      });
      doKeepUpToDate();
      require(original && !original->isVisible() && activeWatches().size()==1,"background");
      networkState.update(true);
      edit("equal","watch");
      wait(1200);
      QFile target(root+"/right/equal");
      require(target.open(QFile::ReadOnly) && target.readAll()=="before","offline watch held");
      target.close();
      networkState.update(false);
      for (int cycle=1;cycle<=4;++cycle) networkState.sample(cycle*60000,false);
      require(activeWatches().size()==1,"single watch after wake");
      edit("ignored.log","ignored");
      edit("not-there","new");
      wait(4800);
      require(!watchStatus->isHidden() && watchStatus->toolTip().contains("local"),"status");
      QTimer::singleShot(0,&window,[&]{
        require(QApplication::activeModalWidget()==original,"reattach");
        original->findChild<QPushButton*>("watchPause")->click();
        original->findChild<QPushButton*>("watchHide")->click();
      });
      doKeepUpToDate();
      edit("equal","paused");
      wait(3200);
      QTimer::singleShot(0,&window,[&]{
        auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        require(box && box->text().contains("local"),"active watch prompt");
        box->button(QMessageBox::Yes)->click();
      });
      require(reviewWatches(&window) && activeWatches().isEmpty(),"exit");
      qInfo()<<"PASS background pause reattach stop and exit prompt";
      return;
    }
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
