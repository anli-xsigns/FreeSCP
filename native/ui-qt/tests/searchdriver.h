  uiCmd["search-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.protocol=engine::Protocol::Sftp;
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    for (auto *pane : {left,right}) {
      const bool remote=pane==right;
      const auto root=qEnvironmentVariable("SYNC_ROOT");
      const auto dir=remote ? QString("/data") : root+"/local/data";
      pane->navigate(dir);
      pane->onActivated();
      for (int mode : {0,1,2,3,4,5}) {
        bool started=false, finished=false;
        QTimer drive;
        QObject::connect(&drive,&QTimer::timeout,&window,[&] {
          auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          if (!d) return;
          if (auto box=qobject_cast<QMessageBox*>(d)) {
            require(remote && box->text().contains("Download every"),"data warning");
            box->button(mode==1 ? QMessageBox::Cancel : QMessageBox::Yes)->click();
            return;
          }
          auto start=d->findChild<QPushButton*>("search");
          if (!start) return;
          auto status=d->findChild<QLabel*>("searchStatus");
          auto table=d->findChild<QTableView*>();
          if (!started) {
            started=true;
            auto set=[&](QString id,QString value){ d->findChild<QLineEdit*>(id)->setText(value); };
            set("mask",mode==5 ? "*.slow" : "*.txt");
            set("minimum","10");
            set("maximum","9");
            start->click();
            require(status->text().contains("limits"),"invalid size");
            set("maximum","4000000");
            set("first","2026-01-02");
            set("last","2026-01-01");
            start->click();
            require(status->text().contains("limits"),"invalid dates");
            set("last","2026-01-02");
            d->findChild<QComboBox*>("kind")->setCurrentIndex(1);
            set("limit","1");
            if (mode) set("needle","Grüße");
            d->findChild<QCheckBox*>()->setChecked(mode==3);
            if (remote) {
              QFile marker(root+"/mode");
              require(marker.open(QIODevice::WriteOnly),"mode");
              marker.write(QByteArray::number(mode));
            }
            if (remote && mode) QTimer::singleShot(0,d,[&] {
              auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
              require(box && box->text().contains("Download every"),"warning");
              box->button(mode==1 ? QMessageBox::Cancel : QMessageBox::Yes)->click();
            });
            start->click();
            if (mode==1 && remote) { finished=true; d->reject(); }
            return;
          }
          if (mode==5 && (!remote || table->model()->rowCount()>0) && start->text().contains("Stop")) { start->click(); return; }
          if (!status->text().contains("file(s) found")) return;
          int count=table->model()->rowCount();
          qInfo() << "results" << remote << mode << count << status->text();
          if (mode==5) require(status->text().contains("stopped") && (!remote || count>0),"stopped");
          else {
            require(count==(mode==0 ? 4 : mode==3 ? 1 : 2),"filters");
            if (mode) require(status->text().contains("2 skipped"),"skipped");
          }
          finished=true;
          if (mode==4) {
            table->selectRow(0);
            d->findChild<QPushButton*>("focusResult")->click();
          } else d->reject();
        });
        drive.start(4);
        doFind({});
        require(finished,"dialog");
        if (mode==4) {
          require(pane->path()==dir+"/nested" && pane->selectedFiles().size()==1,"focus");
          pane->navigate(dir);
        }
      }
    }
    qInfo() << "PASS ranges, size, type, UTF-8, case, cancel, focus";
  };
