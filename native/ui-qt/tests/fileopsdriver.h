  uiCmd["fileops-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const bool shell=args.first()=="scp";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=shell ? engine::Protocol::Scp : engine::Protocol::Sftp;
    require(connectWith(o),"test connection");
    if (args.first()=="limited" || args.first()=="missing") {
      right->onActivated();
      right->selectNames({"exists.txt"});
      QTimer::singleShot(0,&window,[&] {
        auto * d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto * owners=d->findChild<QComboBox *>("owner");
        const auto original=owners->currentText();
        d->findChild<QPushButton *>("loadAccounts")->click();
        require(d->findChild<QLabel *>("accountState")->text().contains("Incomplete"),"incomplete");
        require(owners->currentText()==original && owners->findText("Alpha [12345]")<0,"retained and isolated");
        require((owners->findText("Alpha [44321]")>=0)==(args.first()=="limited"),"limited list");
        d->reject();
      });
      doProps();
      return;
    }
    left->navigate(qEnvironmentVariable("SYNC_ROOT")+"/local");
    for (auto * pane : {left,right}) {
      pane->onActivated();
      pane->selectNames({"item.txt","item2.txt","item3.txt"});
      qInfo() << "selection" << pane->selectedItems();
      QTimer::singleShot(0,&window,[&] {
        auto * d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        require(d && d->findChild<QTableWidget *>(),"preview");
        d->reject();
      });
      doRename();
      require(pane->entryNamed("item.txt"),"cancel");
      QTimer::singleShot(0,&window,[&] {
        auto * d=QApplication::activeModalWidget();
        auto * rows=d->findChild<QTableWidget *>();
        auto * apply=d->findChild<QPushButton *>("apply");
        auto set=[&](QString key,QString value){ d->findChild<QLineEdit *>(key)->setText(value); };
        set("prefix","../");
        require(!apply->isEnabled() && rows->item(0,2)->text()=="Invalid name","invalid");
        set("prefix","");
        set("find","2");
        require(!apply->isEnabled() && rows->item(0,2)->text()=="Duplicate","duplicate");
        set("find","item");
        set("replace","exists");
        require(!apply->isEnabled() && rows->item(0,2)->text()=="Already exists","collision");
        set("replace","file");
        set("prefix","P-");
        set("suffix","-");
        d->findChild<QCheckBox *>("number")->click();
        d->findChild<QSpinBox *>("start")->setValue(7);
        d->findChild<QSpinBox *>("digits")->setValue(2);
        require(apply->isEnabled() && rows->item(0,1)->text()=="P-file-07.txt","combined pattern");
        const auto fixture=qEnvironmentVariable("SYNC_ROOT")+(pane==left ? "/local/" : "/right/");
        QFile late(fixture+"P-file2-08.txt");
        require(late.open(QIODevice::NewOnly|QIODevice::WriteOnly),"late target");
        late.write("existing target");
        late.close();
        apply->click();
        require(rows->item(0,2)->text()=="Done" && rows->item(1,2)->text()=="Failed" &&
                rows->item(2,2)->text()=="Pending","separate states");
        d->close();
      });
      doRename();
      require(pane->entryNamed("P-file-07.txt") && pane->entryNamed("item2.txt") && pane->entryNamed("item3.txt"),"actual listing");
      scriptedRename="test.txt";
      pane->selectNames({"item3.txt"});
      doRename();
      require(pane->entryNamed("test.txt"),"single");
      scriptedRename="item3.txt";
      pane->selectNames({"test.txt"});
      doRename();
      pane->selectNames({"item3.txt","folder","exists.txt"});
      auto editTime = [&](bool enable,bool cancel) {
        QTimer::singleShot(0,&window,[&] {
          auto * d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
          require(d && d->findChild<QLabel *>("timeInfo")->text().contains("Mixed"),"mixed time");
          auto * check=d->findChild<QCheckBox *>("timeToggle");
          auto * editor=d->findChild<QDateTimeEdit *>("modifiedTime");
          require(!check->isChecked() && check->isEnabled() && !editor->isEnabled(),"opt in");
          if (enable) {
            check->click();
            d->findChild<QPushButton *>("setNow")->click();
            require(qAbs(editor->dateTime().secsTo(QDateTime::currentDateTime()))<5,"now");
            editor->setDateTime(QDateTime::fromSecsSinceEpoch(1704103200));
            require(!d->findChild<QCheckBox *>("recursive")->isEnabled(),"non recursive");
          }
          if (cancel) d->reject();
          else d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        doProps();
      };
      auto original=pane->entryNamed("folder")->mtimeSecs;
      editTime(false,false);
      editTime(true,true);
      require(original==pane->entryNamed("folder")->mtimeSecs,"cancel and opt out");
      editTime(true,false);
      require(original!=pane->entryNamed("folder")->mtimeSecs,"changed time");
      if (pane==right) {
        pane->selectNames({"item3.txt","exists.txt"});
        QTimer::singleShot(0,&window,[&] {
          auto * d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
          auto * owners=d->findChild<QComboBox *>("owner");
          auto * groups=d->findChild<QComboBox *>("group");
          require(owners && groups,"editable owner and group");
          const auto oldOwner=owners->currentText(),oldGroup=groups->currentText();
          d->findChild<QPushButton *>("loadAccounts")->click();
          auto * users=d->findChild<QLineEdit *>("ownerFilter");
          auto * teams=d->findChild<QLineEdit *>("groupFilter");
          users->setText("Alpha");
          teams->setText("3344");
          qInfo() << "accounts" << d->findChild<QLabel *>("accountState")->text() << owners->itemText(0) << groups->itemText(0);
          require(owners->count()==1 && owners->itemText(0)=="Alpha [12345]" &&
                  groups->count()==1 && groups->itemText(0)=="Crew [3344]","filter case and id");
          users->setText("12346");
          require(owners->count()==1 && owners->itemText(0)=="alpha [12346]","lower case");
          require(oldOwner==owners->currentText() && oldGroup==groups->currentText(),"no implicit change");
          owners->setCurrentIndex(0);
          groups->setCurrentIndex(0);
          owners->setEditText(owners->itemText(0));
          groups->setEditText(groups->itemText(0));
          d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Ok)->click();
        });
        doProps();
        auto read=engine::remoteOwnership({"item3.txt"});
        qInfo() << "read back" << u8(read.owner) << u8(read.group);
        require(u8(read.owner).contains("12346") && u8(read.group).contains("3344"),"verified owner and group");
      }
      pane->selectNames({"hard"});
      require(!editableLink(pane),"no hard links");
      auto link=[&](QString name,QString target,bool cancel=false) {
        pane->selectNames({name});
        require(editableLink(pane),"editable link");
        QTimer poll;
        QObject::connect(&poll,&QTimer::timeout,[&] {
          auto * d=qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
          if (!d) return;
          poll.stop();
          qInfo() << "link" << name << d->textValue();
          require(d->textValue()==(name=="broken"?"missing":"./item3.txt"),"literal target");
          if (cancel) { d->reject(); return; }
          if (name=="changed") {
            auto fixture=QFile::encodeName(qEnvironmentVariable("SYNC_ROOT")+(pane==left?"/local/changed":"/right/changed"));
            require(::unlink(fixture)==0 && ::symlink("item2.txt",fixture)==0,"changed fixture");
          }
          d->setTextValue(target);
          d->accept();
        });
        poll.start(10);
        editLink();
        require(!poll.isActive(),"dialog shown");
      };
      link("link","item2.txt",true);
      link("link","nonexistent");
      link("link","./exists.txt");
      link("broken",QDir(pane->path()).filePath("exists.txt"));
      link("changed","exists.txt");
      if (pane==right) link("denied","exists.txt");
    }
  };
