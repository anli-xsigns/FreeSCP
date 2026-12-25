  uiCmd["compare-tools-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto name=qEnvironmentVariable("NAME");
    auto configure=[&](bool remove){
      QTimer::singleShot(0,&window,[&] {
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto table=d->findChild<QTableWidget*>("comparisonTools");
        if (remove) {
          table->setCurrentCell(0,0);
          d->findChild<QPushButton*>("removeTool")->click();
        } else {
          d->findChild<QPushButton*>("addTool")->click();
          table->item(0,0)->setText("Test");
          table->item(0,1)->setText(root+"/Compare App");
          table->item(0,2)->setText("--test {right} {left}");
        }
        d->accept();
      });
      showPreferences();
    };
    if (args.first()=="save") { configure(false); return; }
    require(comparetools::tools().contains("Test"),"persisted");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    left->navigate(root+"/left");
    right->navigate("/");
    left->selectNames({name});
    right->selectNames({name});
    right->onActivated();
    QTimer::singleShot(0,&window,[&] {
      auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      d->findChild<QComboBox*>("comparisonTool")->setCurrentIndex(1);
      d->accept();
    });
    require(doCompareFiles().isEmpty() && QFile::exists(root+"/Compare App.log"),"external comparison");
    require(!comparetools::launch(&window,"missing","left","right").isEmpty(),"missing app");
    o.port=qEnvironmentVariableIntValue("SECOND_PORT");
    o.password=qgetenv("SECOND_PASS").toStdString();
    require(connectWith(o),"other SFTP");
    showPair();
    require(bool(pairView),"pair");
    for (int i : {0,1}) pairView->panel(i)->selectNames({name});
    QTimer::singleShot(0,&window,[&] {
      auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      require(d && d->findChild<QComboBox*>("comparisonTool")->currentIndex()==1,"saved tool");
      d->accept();
    });
    pairView->compareFiles();
    pairView->close();
    configure(true);
    require(comparetools::tools().isEmpty(),"remove");
    qInfo() << "PASS compare settings, restart and unavailable tool";
  };
