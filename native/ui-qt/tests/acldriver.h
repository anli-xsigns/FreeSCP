  uiCmd["acl-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto stage=args.first();
    engine::ConnectOptions o;
    o.protocol=engine::Protocol::S3;
    o.s3Region="eu-central-1";
    o.host="store.invalid"; o.port=9000; o.user="fixture"; o.password="synthetic";
    o.proxyHost="127.0.0.1"; o.proxyPort=qEnvironmentVariableIntValue("TEST_PROXY"); o.proxyMethod=3;
    require(engine::connect(o).ok,"connect");
    require(!engine::listRemoteDir("/sample").empty(),"listing");
    PropsRequest req;
    req.s3Object=true;
    req.names={"probe.bin"};
    QTimer::singleShot(0,&window,[&] {
      auto *props=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *button=props->findChild<QPushButton*>("openAcl");
      require(button!=nullptr,"properties");
      QTimer::singleShot(0,props,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *table=d->findChild<QTableWidget*>("objectAcl");
        auto *status=d->findChild<QLabel*>("aclStatus");
        auto *save=d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Save);
        require(!save->isEnabled(),"no change");
        if (stage=="disabled" || stage=="unknown") {
          require(!table && status->text().contains(stage=="unknown" ? "Read only" : "failed"),"read-only");
          d->reject(); return;
        }
        require(table && table->rowCount()==4,"grants");
        int row=0;
        while (row<table->rowCount() && table->item(row,0)->text()!="Everyone (public)") ++row;
        require(row<table->rowCount(),"public row");
        if (stage=="private") {
          for (int i=0;i<table->rowCount();++i) if (table->item(i,0)->text()=="reader") {
            table->item(i,1)->setCheckState(Qt::Unchecked);
            table->item(i,2)->setCheckState(Qt::Checked);
          }
          require(status->text().contains("− reader  READ") && status->text().contains("+ reader  READ_ACP"),"diff");
          save->click();
          require(d->result()==QDialog::Accepted,"private update");
          return;
        }
        table->item(row,1)->setCheckState(Qt::Checked);
        require(save->isEnabled() && status->text().contains("+ Everyone"),"public addition");
        QTimer::singleShot(0,d,[&] {
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->defaultButton()==box->button(QMessageBox::Cancel),"additional confirmation");
          box->button(stage=="cancel" ? QMessageBox::Cancel : QMessageBox::Yes)->click();
        });
        save->click();
        if (stage=="update") require(d->result()==QDialog::Accepted,"verified");
        else {
          require(d->result()!=QDialog::Accepted,"not successful");
          if (stage!="cancel") require(!save->isEnabled() && !status->text().startsWith("+"),"failed verification");
          d->reject();
        }
      });
      button->click();
      props->reject();
    });
    showPropertiesDialog(&window,req);
    engine::disconnectSftp();
    qInfo()<<"PASS ACL"<<stage;
  };
