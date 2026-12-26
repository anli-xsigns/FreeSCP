  uiCmd["append-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host = "127.0.0.1";
    o.user = "test";
    o.password = qgetenv("SYNC_PASSWORD").toStdString();
    o.port = qEnvironmentVariableIntValue("SYNC_PORT");
    require(connectWith(o), "conflict SFTP");
    gConfirmOverwrite = true;
    auto wait = [&] { uiCmd.at("waitidle")({}); };
    int prompts=0,confirmed=0;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      if (d->objectName()=="overwrite") {
        auto *append=d->findChild<QPushButton*>("appendButton");
        require(append && !append->isDefault(),"explicit append");
        require(++prompts<=7,"no automatic retry");
        append->click();
      } else if (d->objectName()=="appendConfirmation") {
        auto *box=qobject_cast<QMessageBox*>(d);
        require(box && box->defaultButton()==box->button(QMessageBox::Cancel) &&
          box->text().contains("6 bytes"),"confirmation");
        ++confirmed;
        if (confirmed==2) {
          QFile f(root+"/out/change");
          require(f.open(QIODevice::WriteOnly) && f.write("XYZ")==3,"replace");
        }
        box->button(confirmed==1?QMessageBox::Cancel:QMessageBox::Yes)->click();
      }
    });
    timer.start(20);
    for (auto name:QStringList{"cancel","change","local","up","down"}) {
      submit({name=="down"?"/down":root+"/"+name},name=="up"?"/":root+"/out",name=="down",name=="up",false);
      wait();
      qInfo()<<name<<queueModel->item(queueModel->rowCount()-1,6)->text();
    }
    submit({root+"/drop"},"/",false,true,false);
    wait();
    auto status=queueModel->item(queueModel->rowCount()-1,6)->text();
    qInfo()<<"drop"<<status;
    require(status.startsWith("failed") && status.contains("inspect"),"uncertain publication");
    timer.stop();
    require(prompts==7 && confirmed==7,"reconfirm changed target");
    qInfo()<<"PASS explicit append, changed target and cancel";
  };
