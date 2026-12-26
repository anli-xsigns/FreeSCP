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
          QTimer::singleShot(0,&window,[]{
            auto *input=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            input->setTextValue("undo-extra");
            input->accept();
          });
          right->onActivated();
          doMkdir();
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
