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
    if (stage.startsWith("object-")) {
      const auto mode=stage.mid(7);
      int success=0,failed=0;
      req.s3Report=[&](QString,bool ok){if (ok) ++success;else ++failed;};
      QTimer::singleShot(0,&window,[&] {
        auto *props=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        QTimer::singleShot(0,props,[&] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *tags=d->findChild<QTableWidget*>("objectTags");
          auto *versions=d->findChild<QTableWidget*>("objectVersions");
          auto *save=d->findChild<QPushButton*>("saveTags");
          auto *restore=d->findChild<QPushButton*>("restoreVersion");
          const auto info=d->findChild<QPlainTextEdit*>("objectDetails")->toPlainText();
          qInfo()<<info<<tags->rowCount()<<versions->rowCount();
          require(info.contains("text/plain") && info.contains("blue") && info.contains("STANDARD_IA"),"metadata");
          if (mode=="restricted") {
            require(!save->isEnabled() && tags->rowCount()==0 && versions->rowCount()==0,"restricted reads");
            d->reject();
            return;
          }
          if (mode=="plain") {
            require(tags->rowCount()==0 && save->isEnabled() && !restore->isEnabled(),"empty tags");
            d->reject();
            return;
          }
          require(info.contains("v2") && tags->rowCount()==2 && versions->rowCount()==3,"versions and tags");
          versions->selectRow(1);
          require(!restore->isEnabled(),"delete marker");
          versions->selectRow(2);
          require(restore->isEnabled(),"earlier version");
          tags->item(0,1)->setText("new");
          tags->selectRow(1);
          d->findChild<QPushButton*>("removeTag")->click();
          d->findChild<QPushButton*>("addTag")->click();
          tags->item(1,0)->setText("third");
          tags->item(1,1)->setText("3");
          QTimer::singleShot(0,d,[&] {
            auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            require(box && box->defaultButton()==box->button(QMessageBox::Cancel),"confirm");
            if (mode!="restore") require(box->text().contains("third") && box->text().contains("second"),"diff");
            if (mode=="denied" || mode=="stale") QTimer::singleShot(0,&window,[] {
              auto *warning=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
              syncTest::require(warning && warning->icon()==QMessageBox::Warning,"write blocked");
              warning->accept();
            });
            box->button(mode=="cancel"?QMessageBox::Cancel:QMessageBox::Ok)->click();
          });
          (mode=="restore"?restore:save)->click();
          if (mode=="cancel") d->reject();
        });
        props->findChild<QPushButton*>("openObject")->click();
        props->reject();
      });
      showPropertiesDialog(&window,req);
      require(success==int(mode=="save" || mode=="restore") &&
              failed==int(mode=="restricted" || mode=="denied" || mode=="stale"),"history");
      qInfo()<<"PASS object"<<stage;
      return;
    }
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
