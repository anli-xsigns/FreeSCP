  uiCmd["retry-files-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"connect");
    const auto &tab=tabSessions[tabBar->currentIndex()];
    QSettings ids(root+"/ids.ini",QSettings::IniFormat);
    for (bool remote:{false,true}) {
      const auto key=remote?"sftp":"local";
      const QString src=root+"/source-"+key;
      const QString dst=remote?QString("/retry"):root+"/retry";
      if (args.last()=="create") {
        transfer::Job parent;
        parent.source=src;parent.destination=dst;parent.operation=remote?"Upload":"Copy";
        parent.upload=remote;parent.folder=true;
        if (remote) {parent.endpoint=transfer::endpointId(tab.endpoint);parent.site=tab.siteId;}
        parent.settings.speedLimitKB=510;
        parent.report=std::make_shared<transfer::FileReport>();
        for (int i=0;i<10;++i) {
          auto path=src+"/"+QString::number(i);
          std::string error;
          auto &e=parent.report->entries[path];
          e.target=dst+"/"+QString::number(i)+".txt";
          e.from=transfer::inspectPath(path,false,error);
          e.stamp=QFileInfo(path).lastModified().toMSecsSinceEpoch();
          e.outcome=i<3?"Failed":i==3?"Skipped":i==4?"Partial":"Success";
          e.attempts=1;
        }
        ids.setValue(key,history.finish(parent,key,"failed: access denied"));
        continue;
      }
      const auto id=ids.value(key).toString();
      require(!id.isEmpty(),"restart");
      pauseAll->trigger();
      QTimer confirm;
      QObject::connect(&confirm,&QTimer::timeout,[&] {
        auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (box && box->objectName()=="confirmReportRetry") box->button(QMessageBox::Yes)->click();
      });
      confirm.start(10);
      auto run=[&](bool all){
        QTimer::singleShot(0,&window,[&]{
          auto *outer=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          outer->findChild<QTableWidget*>()->selectRow(0);
          QTimer::singleShot(0,&window,[&] {
            auto *view=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            auto *grid=view->findChild<QTableWidget*>("fileReport");
            require(grid && grid->rowCount()==10,"ten files");
            for (auto r:{0,1,3,4,5})
              grid->selectionModel()->select(grid->model()->index(r,0),QItemSelectionModel::Select|QItemSelectionModel::Rows);
            auto *button=view->findChild<QPushButton*>(all?"retryAllFiles":"retrySelectedFiles");
            button->click();
            button->click();
            view->accept();
          });
          outer->findChild<QPushButton*>("showReport")->click();
          outer->accept();
        });
        history.show(&window,id);
      };
      if (remote) {
        const int current=tabBar->currentIndex();
        const auto old=tabSessions[current].endpoint.port;
        tabSessions[current].endpoint.port=old+1;
        run(false);
        require(pendingTransfers.isEmpty(),"different endpoint");
        tabSessions[current].endpoint.port=old;
      }
      run(false);
      require(pendingTransfers.size()==2,"exactly two failures");
      for (auto number:pendingTransfers) {
        const auto &job=records[number];
        transfer::Job decoded;
        require(job.reportOrigin==id && job.settings.speedLimitKB==510 && job.upload==remote &&
          transfer::decode(transfer::encode(job),decoded) && decoded.reportOrigin==id,"binding and queue persistence");
      }
      resumeAll->trigger();
      uiCmd.at("waitidle")({});
      const auto target=remote?root+"/right/retry":dst;
      require(QFile::exists(target+"/0.txt") && QFile::exists(target+"/1.txt") &&
              !QFile::exists(target+"/2.txt"),"two transferred");
      pauseAll->trigger();
      run(false);
      require(pendingTransfers.isEmpty(),"do not replay successes");
      run(true);
      require(pendingTransfers.size()==1,"only remaining failure");
      QFile conflict(target+"/2.txt");
      require(conflict.open(QIODevice::NewOnly|QIODevice::WriteOnly) && conflict.write("new")==3,"new conflict");
      conflict.close();
      bool asked=false;
      QTimer skip;
      QObject::connect(&skip,&QTimer::timeout,[&]{
        auto *d=QApplication::activeModalWidget();
        if (d && d->objectName()=="overwrite") {
          asked=true;
          d->findChild<QPushButton*>("skipButton")->click();
        }
      });
      skip.start(10);
      resumeAll->trigger();
      uiCmd.at("waitidle")({});
      skip.stop();
      require(asked && conflict.open(QIODevice::ReadOnly) && conflict.readAll()=="new","new conflict confirmed");
      conflict.close();
      require(conflict.remove(),"remove test conflict");
      pauseAll->trigger();
      QFile missing(src+"/2");
      require(missing.open(QIODevice::Append) && missing.write("new")==3,"change source");
      missing.close();
      run(true);
      require(pendingTransfers.isEmpty(),"changed source rejected");
      require(missing.rename(src+"/removed"),"missing source");
      run(true);
      require(pendingTransfers.isEmpty(),"missing source rejected");
      resumeAll->trigger();
      qInfo()<<"PASS selected retry after restart, origin link, duplicate and missing source"<<key;
    }
  };
  uiCmd["report-test"] = [&](const QStringList &) {
    using syncTest::require;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"connect");
    engine::TransferSettings settings;
    settings.fileMask="|*.bin";
    auto check=[&](bool down,bool fail) {
      gConfirmOverwrite=false;
      const auto src=down?QString("/tree"):root+"/tree";
      submit({src},down?root+"/out":QString("/"),down,!down,false,false,0,&settings);
      uiCmd.at("waitidle")({});
      const auto &report=records[nextJob].report;
      require(report && report->entries.size()==3,"three entries");
      for (auto it=report->entries.cbegin();it!=report->entries.cend();++it)
        qInfo()<<it.key()<<it->outcome<<it->attempts<<it->bytes;
      require(report->entries.value(src+"/skip.bin").outcome=="Skipped","excluded");
      if (fail) {
        require(report->entries.value(src+"/blocked").outcome=="Failed","failed file");
      } else {
        for (auto leaf:{"/blocked","/nested/good"}) {
          const auto detail=report->entries.value(src+leaf);
          require(detail.outcome=="Success" && detail.bytes==4 && detail.attempts==1,"transferred file");
        }
      }
    };
    check(false,false);
    require(!QFile::exists(root+"/right/tree/skip.bin") &&
            QFile::copy(root+"/tree/skip.bin",root+"/right/tree/skip.bin"),"seed excluded download");
    right->refresh();
    check(true,false);
    QFile deny(root+"/.deny");
    require(deny.open(QIODevice::WriteOnly),"deny fixture");deny.close();
    check(true,true);
    auto log=records[nextJob].report;
    const auto count=log->entries.size();
    QFile::remove(root+"/.deny");
    auto attempt=records[nextJob];
    attempt.cancelled=std::make_shared<std::atomic<bool>>(false);
    require(attempt.execute(0,[]{return false;})=="done" &&
      log->entries.size()==count && log->entries.value("/tree/blocked").attempts==2 &&
      log->entries.value("/tree/blocked").outcome=="Success","retry consolidated");
    transfer::Job cancelled;
    cancelled.report=std::make_shared<transfer::FileReport>();
    cancelled.folder=true;cancelled.source=root+"/tree";cancelled.destination=root+"/stopped";
    for (auto name:{"/blocked","/nested/good","/skip.bin"})
      cancelled.report->entries[cancelled.source+name].target=cancelled.destination+name;
    int steps=0;
    auto stop=[&] { if (++steps>=5) cancelled.cancelled->store(true);return cancelled.cancelled->load(); };
    require(cancelled.execute(0,stop)=="cancelled","cancelled local folder");
    for (auto it=cancelled.report->entries.cbegin();it!=cancelled.report->entries.cend();++it)
      require((it->outcome=="Success")==QFileInfo::exists(it->target),"no false completion");
    qInfo()<<"PASS SFTP file report, nested transfer, filter and failure";
  };
  uiCmd["transfer-history-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    const auto target = root + "/out";
    const auto path = root + "/state/transfer-history.ini";
    auto count = [&] {
      QSettings state(path, QSettings::IniFormat);
      state.beginGroup("completed");
      return state.childKeys().size();
    };
    auto wait = [&] { uiCmd.at("waitidle")({}); };
    auto checkActions=[&](bool first){
      QTimer::singleShot(0,&window,[&]{
        auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *tree=dialog->findChild<QTreeWidget*>();
        auto button=[&](QString id){return dialog->findChild<QPushButton*>("history"+id);};
        auto *save=dialog->findChild<QCheckBox*>();
        require(tree && tree->topLevelItemCount()>0 && save->isChecked()!=first,"session default");
        auto *limit=dialog->findChild<QSpinBox*>();
        if (first) {
          require(!QFile::exists(root+"/state/file-actions.ini"),"memory only");
          auto *site=dialog->findChild<QComboBox*>("historySite");
          auto *kind=dialog->findChild<QComboBox*>("historyAction");
          auto *result=dialog->findChild<QComboBox*>("historyResult");
          site->setCurrentText("Second");
          require(tree->topLevelItemCount()==1,"site filter");
          kind->setCurrentText(FscText::tr("Move"));
          require(tree->topLevelItemCount()==0,"combined action");
          site->setCurrentIndex(0);
          kind->setCurrentIndex(0);
          auto *date=dialog->findChildren<QDateEdit*>().last();
          date->setDate(QDate::currentDate().addDays(-1));
          require(tree->topLevelItemCount()==0,"date filter");
          date->setDate(QDate::currentDate());
          result->setCurrentText(FscText::tr("Skipped"));
          require(tree->topLevelItemCount()==1,"skipped filter");
          result->setCurrentIndex(0);
          auto *group=tree->topLevelItem(tree->topLevelItemCount()-1);
          require(group->childCount()==2,"one transfer group");
          tree->setCurrentItem(group->child(0));
          require(button("Transfer")->isEnabled(),"linked transfer");
          QTimer::singleShot(0,&window,[]{
            auto *transfer=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            syncTest::require(transfer->findChild<QTableWidget*>()->rowCount()==1,"exact transfer");
            transfer->reject();
          });
          button("Transfer")->click();
          save->setChecked(true);
          limit->setValue(5);
        } else {
          require(limit->value()==5 && tree->topLevelItemCount()<=5,"retention");
          tree->setCurrentItem(tree->topLevelItem(0)->child(0));
          require(!button("Undo")->isEnabled(),"no historic undo");
          button("Clear")->click();
          require(!tree->topLevelItemCount() && count()==7 && QFile::exists(target+"/a"),"clear metadata only");
        }
        dialog->reject();
      });
      operations.show(&window,fileUndo,undoAction,history);
    };
    if (args.first() == "create") {
      require(history.days() == 30 && history.enabled(), "defaults");
      submit({root + "/a", root + "/missing"}, target, false, false, false);
      wait();
      require(count() == 2 && statusOf(nextJob).startsWith("failed"), "success and failure");
      QFile file(root + "/missing");
      require(file.open(QIODevice::WriteOnly) && file.write("retry") == 5, "repair");
      file.close();
      retry(true);
      wait();
      require(count() == 3 && statusOf(nextJob) == "done", "new manual attempt");
      pauseAll->trigger();
      submit({root + "/cancel"}, target, false, false, false);
      require(count() == 3, "paused excluded");
      cancelJobs({nextJob});
      resumeAll->trigger();
      engine::TransferSettings filter;
      filter.fileMask = "*.txt";
      submit({root + "/skip.bin"}, target, false, false, false, false, 0, &filter);
      wait();
      submit({root + "/tree"}, target, false, false, true, false, 0, &filter);
      wait();
      require(count() == 6 && statusOf(nextJob).startsWith("partial"), "filtered move");
      transfer::Job sample;
      sample.operation = "Download";
      sample.source = "sftp://user:pw-secret@host/file?token=bad";
      sample.destination = root + "/remote";
      sample.historyAttempts = 4;
      history.finish(sample, "Test server", "failed: token=bad private key=bad");
      operations.add({},"Second",FscText::tr("Create file"),sample.source,sample.destination,FscText::tr("Failed"));
      checkActions(true);
      btnClear->click();
      require(count() == 7 && !queueModel->rowCount(), "independent history");
      QSettings state(path, QSettings::IniFormat);
      state.setValue("completed/1000-old", "expired");
      state.sync();
      qInfo() << "PASS history result mapping, manual retry and independent queue cleanup";
      return;
    }
    require(count() == 7 && !queueModel->rowCount(), "restart and expiry");
    checkActions(false);
    pauseAll->trigger();
    submit({root + "/cancel"}, target, false, false, false);
    QTimer::singleShot(0, &window, [&] {
      auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      auto * table = d->findChild<QTableWidget *>();
      require(table && table->rowCount() == 7, "persisted history");
      auto visible = [&] {
        int n = 0;
        for (int i=0; i<table->rowCount(); ++i) if (!table->isRowHidden(i)) ++n;
        return n;
      };
      QSet<QString> results;
      int manual = 0, attempts = 0;
      for (int i=0; i<7; ++i) {
        const auto value = [&](int c) { return table->item(i,c)->text(); };
        results.insert(value(7));
        manual += value(2).startsWith("Retry");
        attempts += value(8) == "4";
        if (value(4)==root+"/tree") {
          table->selectRow(i);
          QTimer::singleShot(0,&window,[&] {
            auto *report=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            auto *grid=report->findChild<QTableWidget*>("fileReport");
            auto *filter=report->findChild<QComboBox*>("fileResults");
            auto *summary=report->findChild<QLabel*>("fileTotals");
            require(grid && grid->rowCount()==2 && summary->text()=="2 entries · 9 bytes","folder details");
            filter->setCurrentText("Skipped");
            require(summary->text()=="1 entries · 0 bytes","filter total");
            filter->setCurrentText("Partial");
            require(summary->text()=="1 entries · 9 bytes","partial move");
            report->accept();
          });
          d->findChild<QPushButton*>("showReport")->click();
          table->clearSelection();
        }
        if (value(4) == root + "/a") require(value(6) == "9", "local bytes");
        require(!value(0).isEmpty() && value(0) <= value(1), "times");
      }
      require(results.size() == 5 && attempts == 1 && manual == 1, "distinct outcomes");
      auto * connections = d->findChild<QComboBox *>("connections");
      connections->setCurrentText("Test server");
      require(visible() == 1, "connection filter");
      connections->setCurrentIndex(0);
      auto * resultsBox = d->findChild<QComboBox *>("results");
      resultsBox->setCurrentText("Failed");
      require(visible() == 2, "result filter");
      resultsBox->setCurrentIndex(0);
      auto * search = d->findChild<QLineEdit *>("historySearch");
      search->setText("MISSing");
      require(visible() == 2, "name search");
      search->clear();
      auto * from = d->findChildren<QDateEdit *>().first();
      from->setDate(QDate::currentDate().addDays(1));
      require(!visible(), "date filter");
      from->setDate(QDate::currentDate().addDays(-1));
      auto click = [&](QString caption) {
        for (auto * b : d->findChildren<QPushButton *>()) if (b->text() == caption) { b->click(); return; }
        require(false, "history action");
      };
      table->selectRow(0);
      click("Delete selected");
      require(visible() == 6, "single deletion");
      QTimer::singleShot(0, &window, [] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        syncTest::require(box, "confirm clear");
        box->button(QMessageBox::Yes)->click();
      });
      click("Clear history");
      require(visible() == 0 && pendingTransfers.size() == 1, "clear only history");
      d->findChild<QCheckBox *>()->click();
      d->accept();
    });
    btnHistory->click();
    resumeAll->trigger();
    wait();
    require(count() == 0 && !history.enabled(), "disabled");
    qInfo() << "PASS history restart, expiry, filters, deletion and disabled persistence";
  };
