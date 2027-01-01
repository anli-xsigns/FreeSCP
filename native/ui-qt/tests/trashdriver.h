  uiCmd["trash-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const bool initial = args.first()=="first";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.protocol=engine::Protocol::Sftp;
    if (initial) require(saveSite("Trash",o),"save");
    require(loadSite("Trash",o),"load");
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"connect");
    right->navigate("/data");
    right->onActivated();
    auto trash=serverTrash();
    require(trash.available(),"SFTP");
    require(!ServerTrash("other","other").enabled(),"profile isolation");
    if (args.first()=="retention") {
      require(trash.enabled() && !trash.retentionDays(),"retention initially off");
      const auto root=qEnvironmentVariable("SYNC_ROOT")+"/right/parent/bin/";
      QString old;
      require(trash.put("/data/legacy",&old).isEmpty(),"unverified receipt");
      for (const bool allow:{false,true}) {
        QTimer::singleShot(0,&window,[allow]{
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->defaultButton()==box->button(QMessageBox::Cancel),"retention default");
          box->button(allow?QMessageBox::Yes:QMessageBox::Cancel)->click();
        });
        require(trash.setRetention(&window,30)==allow && trash.retentionDays()==(allow?30:0),"explicit opt in");
      }
      const auto before=QDateTime::currentDateTimeUtc();
      QString normal,folder,changed,linked,unsafe,restricted;
      require(trash.put("/data/restricted",&restricted).isEmpty() &&
              trash.put("/data/normal",&normal).isEmpty() && trash.put("/data/tree",&folder).isEmpty() &&
              trash.put("/data/changed",&changed).isEmpty() && trash.put("/data/linked",&linked).isEmpty() &&
              trash.put("/data/unsafe",&unsafe).isEmpty(),"retention moves");
      auto after=QDateTime::currentDateTimeUtc().addDays(30);
      require(trash.cleanDue(before.addDays(30).addSecs(-1))==0,"not a full 30 days");
      auto due=trash.due(30,after);
      require(due.size()==7,"preview");
      maintenance::Job j{QUuid::createUuid().toString(QUuid::WithoutBraces),transferSite(),
        transfer::endpointId(tabSessions[tabBar->currentIndex()].endpoint),trash.path(),"Trash",maintenance::Trash,30};
      QString detail;
      require(maintenance::execute(j,after.toSecsSinceEpoch()+1,true,detail,[]{return false;}).isEmpty()
        && detail.contains(normal) && QFile::exists(root+normal),"maintenance retention preview");
      j.days=29;
      require(!maintenance::execute(j,after.toSecsSinceEpoch()+1,false,detail,[]{return false;}).isEmpty()
        && QFile::exists(root+normal),"changed policy");
      for (const auto &item:due) if (item.id==normal) {
        require(item.bytes==6 && item.digest.size()==32,"known size and evidence");
        auto boundary=QDateTime::fromString(item.receipt[2],Qt::ISODateWithMs).addSecs(30*86400);
        require(trash.due(30,boundary).size()>trash.due(30,boundary.addMSecs(-1)).size(),"exact boundary");
      }
      QFile mutation(root+changed);
      auto prior=QFileInfo(mutation).lastModified();
      require(mutation.open(QIODevice::WriteOnly|QIODevice::Truncate) && mutation.write("CHANGED")==7 &&
              mutation.flush() && mutation.setFileTime(prior,QFileDevice::FileModificationTime),"same size and time");
      mutation.close();
      require(QFile::remove(root+linked) && QFile::link(root+"untracked",root+linked),"replacement link");
      require(QFile::link(root+"untracked",root+unsafe+"/foreign"),"unexpected subtree link");
      require(trash.setRetention(&window,0) && !trash.cleanDue(after),"disabled");
      QTimer::singleShot(0,&window,[]{
        auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        box->button(QMessageBox::Yes)->click();
      });
      require(trash.setRetention(&window,30),"reenable");
      int reports=0,skipped=0,failed=0;
      auto log=trash.history;
      trash.history=[&](QString group,QString name,QString result){
        ++reports;
        if (result==FscText::tr("Failed")) ++failed;
        if (result==FscText::tr("Skipped")) ++skipped;
        log(group,name,result);
      };
      QSettings().setValue("prefs/deleteCount",1);
      require(!trash.cleanDue(after) && reports==7 && QFile::exists(root+normal),"unattended threshold");
      QSettings().remove("prefs/deleteCount");
      reports=skipped=failed=0;
      auto removed=trash.cleanDue(after);
      qInfo()<<"retention removed/reported/skipped/failed"<<removed<<reports<<skipped<<failed;
      require(removed==2 && reports==7 && skipped==4 && failed==1 && QFile::exists(root+restricted),"only verified unchanged items removed");
      require(!QFile::exists(root+normal) && !QFile::exists(root+folder) && QFile::exists(root+old) &&
              QFile::exists(root+changed) && QFileInfo(root+linked).isSymLink() &&
              QFile::exists(root+unsafe+"/child") && QFile::exists(root+"untracked"),"protected items");
      require(trash.configure({}) && !trash.retentionDays(),"trash change resets policy");
      qInfo()<<"PASS retention full days, consent, disable, file, tree, mutation, untracked and links";
      return;
    }
    if (args.first()=="undo") {
      const auto root=qEnvironmentVariable("SYNC_ROOT");
      auto undo=[&](int expected,int count=1){
        require(undoAction->isEnabled(),"undo available");
        QTimer::singleShot(0,&window,[&] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *rows=d->findChild<QTreeWidget*>();
          require(rows && rows->topLevelItemCount()==count,"only completed actions");
          if (expected>=0) {
            d->findChild<QPushButton*>("undoFiles")->click();
            int done=0;
            for (int i=0;i<count;++i) {
              auto *row=rows->topLevelItem(i);
              require(!row->text(2).isEmpty() && row->text(0)!=row->text(1),"step result");
              if (row->text(2)==FscText::tr("Done")) ++done;
            }
            require(done==expected,"undo result");
          }
          d->reject();
        });
        undoAction->trigger();
        require(undoAction->isEnabled()==(expected<count),"retry state");
      };
      for (auto *pane:{left,right}) {
        const bool remote=pane==right;
        const QString base=remote?"/undo":root+"/undo";
        const QString real=remote?root+"/right/undo":base;
        if (remote) fileUndo.enable(visibleSession(),true);
        require(pane->navigate(base),"undo root");
        pane->onActivated();
        pane->selectNames({"one"});
        scriptedRename="after";
        doRename();
        undo(-1);
        require(QFile::exists(real+"/after"),"cancel keeps file");
        if (remote) {
          const int original=tabBar->currentIndex();
          require(connectWith(o) && tabBar->currentIndex()!=original,"second session");
          fileUndo.enable(visibleSession(),true);
          const auto secondDir=right->path();
          doMkdir();
          auto *input=qobject_cast<QLineEdit*>(window.focusWidget());
          require(input && input->objectName()=="listName","folder draft");
          input->setText("undo-extra");
          QKeyEvent enter(QEvent::KeyPress,Qt::Key_Return,Qt::NoModifier);
          QApplication::sendEvent(input,&enter);
          require(right->path()==secondDir && right->entryNamed("undo-extra"),"second session directory");
          undo(0);
          tabBar->setCurrentIndex(original);
          pane->onActivated();
          fileUndo.enable(visibleSession(),false);
          undo(0);
          fileUndo.enable(visibleSession(),true);
        }
        QTimer::singleShot(0,&window,[&]{
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *tree=d->findChild<QTreeWidget*>();
          for (int i=0;i<tree->topLevelItemCount();++i) {
            auto *row=tree->topLevelItem(i)->child(0);
            if (row->text(2)==FscText::tr("Rename")) {tree->setCurrentItem(row);break;}
          }
          if (remote) require(d->findChild<QComboBox*>("historySite")->count()>=4,"distinct endpoints");
          auto *b=d->findChild<QPushButton*>("historyUndo");
          require(b->isEnabled(),"allow current undo");
          QTimer::singleShot(0,&window,[]{
            auto *preview=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            preview->findChild<QPushButton*>("undoFiles")->click();
            preview->reject();
          });
          b->click();
          require(!tree->topLevelItem(0)->child(0)->text(7).isEmpty(),"related undo");
          d->reject();
        });
        operations.show(&window,fileUndo,undoAction,history);
        pane->selectNames({"one","two"});
        QTimer::singleShot(0,&window,[]{
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          d->findChild<QLineEdit*>("prefix")->setText("batch-");
          for (auto *button:d->findChildren<QPushButton*>())
            if (button->text()==FscText::tr("Rename selected")) { button->click(); break; }
          d->reject();
        });
        doRename();
        require(QFile::exists(real+"/batch-one") && QFile::exists(real+"/batch-two"),"batch");
        undo(2,2);
        require(copyOrMoveWithin(pane,true,{"one","two"},base+"/sub",{}),"group move");
        QFile conflict(real+"/one");
        require(conflict.open(QIODevice::WriteOnly|QIODevice::NewOnly),"conflict");
        conflict.write("other");
        conflict.close();
        undo(1,2);
        require(QFileInfo(conflict).size()==5 && QFile::exists(real+"/sub/one") &&
                QFile::exists(real+"/two"),"partial");
        require(conflict.remove(),"release collision");
        undo(2,2);
        pane->selectNames({"changed"});
        scriptedRename="altered";
        doRename();
        QFile mutation(real+"/altered");
        const auto stamp=QFileInfo(mutation).lastModified();
        require(mutation.open(QIODevice::WriteOnly),"change");
        mutation.write("mutated");
        mutation.flush();
        mutation.setFileTime(stamp,QFileDevice::FileModificationTime);
        mutation.close();
        undo(0);
        if (remote) {
          require(trash.configure("/parent/bin"),"configure bin");
          gConfirmDelete=false;
          pane->selectNames({"one","denied"});
          doDelete();
          require(trash.ids().size()==1,"only successes");
          undo(1);
          require(trash.ids().isEmpty(),"receipt cleared");
        }
      }
      qInfo("PASS file undo preview, partial conflict, retry, mutation and server trash");
      return;
    }
    if (initial) {
      require(!trash.enabled() && !trash.configure("/") && !trash.configure("/missing") &&
              !trash.configure("/link"),"reject unsafe paths");
      QTimer::singleShot(0,&window,[&] {
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && d->findChild<QCheckBox*>(),"settings");
        d->findChild<QCheckBox*>()->setChecked(true);
        d->findChild<QLineEdit*>()->setText("/parent/bin");
        for (auto button : d->findChildren<QPushButton*>())
          if (button->text().contains("save")) button->click();
        d->reject();
      });
      manageTrash();
      require(trash.enabled() && !trash.put("/parent").isEmpty() &&
              !trash.put("/parent/bin").isEmpty() && !trash.put("/parent/bin/untracked").isEmpty(),"protect bin");
      gConfirmDelete=false;
      right->selectNames({"file","folder","denied"});
      doDelete();
      require(trash.ids().size()==2,"partial failure");
      require(trash.configure({}) && trash.protectedPath("/parent") &&
              trash.protectedPath("/parent/bin/untracked") && trash.configure("/parent/bin"),"protect history when disabled");
      require(!ServerTrash(transferSite(),"other").put("/data/denied").isEmpty(),"server isolation");
    } else {
      require(trash.ids().size()==2 && trash.enabled(),"persisted history");
      QString file,folder;
      for (const auto &id : trash.ids()) {
        std::string error;
        (transfer::inspectPath("/parent/bin/"+id,true,error).folder ? folder : file)=id;
      }
      require(!file.isEmpty() && !folder.isEmpty(),"stored types");
      require(!trash.restore(file).isEmpty(),"conflict");
      require(trash.put("/data/file").isEmpty() && trash.ids().size()==3,"same name");
      require(trash.restore(file,"/data/recovered").isEmpty(),"alternate path");
      require(trash.restore(folder).isEmpty(),"original path");
      require(trash.put("/data/extra").isEmpty(),"second item");
      auto purge = [&](bool yes, bool all) {
        QTimer::singleShot(0,&window,[yes] {
          auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->defaultButton()==box->button(QMessageBox::Cancel),"safe default");
          box->button(yes ? QMessageBox::Yes : QMessageBox::Cancel)->click();
        });
        require(trash.purge(&window,all ? trash.ids() : QStringList{trash.ids().first()}).isEmpty(),"purge");
      };
      purge(false,false);
      purge(false,true);
      require(trash.ids().size()==2,"cancel");
      purge(true,false);
      require(trash.ids().size()==1,"permanent");
      purge(true,true);
      require(trash.ids().isEmpty(),"empty");
    }
    qInfo() << "PASS trash" << initial;
  };
