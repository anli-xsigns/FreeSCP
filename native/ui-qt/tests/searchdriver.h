  uiCmd["search-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto phase=qEnvironmentVariable("SEARCH_PHASE");
    auto saved=[&](QDialog *d,bool search) {
      auto *items=d->findChild<QComboBox*>("savedCriteria");
      auto *name=d->findChild<QLineEdit*>("criteriaName");
      auto *mask=d->findChild<QLineEdit*>("mask");
      auto button=[&](QString id){return d->findChild<QPushButton*>("criteria"+id);};
      require(items && name && mask && !button("Save")->isEnabled(),"blank");
      if (phase=="save") {
        name->setText("Temporary");
        auto original=mask->text();
        mask->setText("*.jpg");
        button("Save")->click();
        mask->setText(original);
        button("Update")->click();
        name->setText("Daily");
        button("Rename")->click();
        name->setText("daily ");
        require(!button("Save")->isEnabled(),"case collision");
        name->setText("Remove");
        button("Save")->click();
        button("Remove")->click();
      }
      require(items->count()==1 && items->itemText(0)=="Daily","preserved");
      mask->clear();
      if (search) {
        d->findChild<QLineEdit*>("minimum")->clear();
        d->findChild<QLineEdit*>("last")->clear();
        d->findChild<QComboBox*>("kind")->setCurrentIndex(0);
      } else d->findChild<QLineEdit*>("partial")->clear();
      items->setCurrentIndex(0);
      button("Load")->click();
      require(mask->text()=="*.txt","saved mask");
      if (search) require(d->findChild<QLineEdit*>("needle")->text().isEmpty() &&
        d->findChild<QLineEdit*>("minimum")->text()=="10" &&
        d->findChild<QLineEdit*>("last")->text()=="2026-01-02" &&
        d->findChild<QComboBox*>("kind")->currentIndex()==1,"saved criteria");
    };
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
      if (!phase.isEmpty() && !remote) {
        QTimer::singleShot(0,&window,[&]{
          auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          dialog->findChild<QLineEdit*>("mask")->setText("*.txt");
          dialog->findChild<QLineEdit*>("partial")->setText("large");
          saved(dialog,false);
          dialog->accept();
        });
        doFilter();
        require(pane->entries().size()==2 && pane->entryNamed("large.txt"),"filtered");
        pane->setFilter({});
        pane->setPartialName({});
      }
      for (int mode : {0,1,2,3,4,5}) {
        if (phase=="save" && mode) continue;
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
            if (!phase.isEmpty() && !mode && (!remote || phase!="save")) {
              set("needle","private example");
              saved(d,true);
              require(!QSettings().value("criteria/search").toMap().value("Daily").toStringList().contains("private example"),"no content");
              qInfo()<<"PASS saved criteria"<<phase<<remote;
            }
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
