  uiCmd["target-mask-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto input=root+"/input",out=root+"/out";
    QMap<QString,QString> test;
    require(!destinationNames::resolve({input+"/A.txt",input+"/B.txt"},out,"same",true,test) &&
            !destinationNames::resolve({input+"/A.txt"},out,"../bad",true,test) &&
            !destinationNames::resolve({input+"/A.txt"},input,"A.txt",true,test),"reject unsafe targets");
    const auto wait=[&]{uiCmd.at("waitidle")({});};
    QString pattern;
    bool cancel=false;
    QStringList expected;
    bool moving=false;
    int dialogs=0,conflicts=0;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      if (auto *field=d->findChild<QLineEdit *>("targetPattern")) {
        require(field->text().isEmpty(),"mask leaked");
        field->setText(pattern);
        ++dialogs;
        const auto before=pendingTransfers.size();
        bool inspected=false;
        QTimer closer;
        QObject::connect(&closer,&QTimer::timeout,[&] {
          auto *view=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          if (!view || view==d) return;
          auto *table=view->findChild<QTableWidget*>("transferPreview");
          if (!table) return;
          QStringList seen;
          for (int i=0;i<table->rowCount();++i) {
            seen<<QFileInfo(table->item(i,1)->text()).fileName();
            if (moving) require(table->item(i,2)->text().contains(FscText::tr("Remove source on success")),"move preview");
          }
          seen.sort();
          require(seen==expected,"preview paths");
          inspected=true;
          if (auto *resolve=view->findChild<QPushButton*>("resolveConflicts")) {
            QTimer::singleShot(20,[&] {
              auto *form=qobject_cast<QDialog*>(QApplication::activeModalWidget());
              auto *grid=form->findChild<QTableWidget*>("conflictGrid");
              require(grid && grid->rowCount()==expected.size(),"all conflicts");
              auto *ok=form->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
              ok->click();
              require(form->isVisible(),"unresolved stopped");
              if (cancel) {form->reject();return;}
              auto pick=[&](int i,transfer::Decision decision) {
                auto *box=qobject_cast<QComboBox*>(grid->cellWidget(i,4));
                require(box->findData(int(decision))>0,"available");
                box->setCurrentIndex(box->findData(int(decision)));
              };
              grid->setCurrentCell(0,0);
              pick(0,expected.contains("Archiv.txt")?transfer::Decision::Skip:transfer::Decision::Overwrite);
              form->findChild<QPushButton*>("groupAction")->click();
              for (int i=0;i<grid->rowCount();++i) {
                const auto file=QFileInfo(grid->item(i,0)->text()).fileName();
                if (file=="skip") pick(i,transfer::Decision::Skip);
                if (file=="rename") {
                  pick(i,transfer::Decision::Rename);
                  auto *field=qobject_cast<QLineEdit*>(grid->cellWidget(i,5));
                  field->setText("replace");
                  ok->click();
                  require(form->isVisible(),"collision stopped");
                  field->setText("alternative");
                }
              }
              ok->click();
            });
            resolve->click();
            if (!cancel) return;
          }
          view->reject();
        });
        closer.start(20);
        d->findChild<QPushButton*>("previewTransfer")->click();
        require(inspected && pendingTransfers.size()==before,"preview is read only");
        if (cancel) d->reject(); else d->accept();
      } else if (d->objectName()=="overwrite") {
        ++conflicts;
        d->findChild<QPushButton*>("skipButton")->click();
      }
    });
    timer.start(20);
    auto send=[&](FilePanel *pane,QStringList names,QString mask,bool move=false){
      const auto before=dialogs;
      pane->onActivated();
      pane->selectNames(names);
      pattern=mask;
      expected.clear();
      moving=move;
      for (const auto &name:names) expected<<destinationNames::expand(mask,name);
      if (names.contains("tree")) expected<<"nested"<<"leaf";
      expected.sort();
      if (move) doMove(); else doCopy();
      require(dialogs==before+1,"F5/F6 dialog");
      if (!queuePaused) wait();
    };
    left->navigate(input);
    right->setLocal();
    right->navigate(out);
    cancel=true;
    send(left,{"Bericht.txt"},"cancel.txt");
    cancel=false;
    send(left,{"Bericht.txt"},"Archiv.txt");
    require(QFile::exists(out+"/Archiv.txt") && QFile::exists(input+"/Bericht.txt"),"local copy");
    send(left,{"move.txt"},"moved.txt",true);
    require(QFile::exists(out+"/moved.txt") && !QFile::exists(input+"/move.txt"),"local move");
    send(left,{"keep.txt"},"Archiv.txt",true);
    require(!conflicts && QFile::exists(input+"/keep.txt"),"skip retains source");
    const QStringList mixed={"replace","skip","rename"};
    cancel=true;
    send(left,mixed,"");
    require(!QFile::exists(out+"/alternative"),"cancel group");
    cancel=false;
    send(left,mixed,"");
    require(!conflicts && QFile::exists(out+"/alternative"),"local mixed");
    pauseAll->trigger();
    send(left,{"delay"},"",true);
    QFile changed(out+"/delay");
    require(changed.open(QIODevice::Append) && changed.write("changed")==7,"change target");
    changed.close();
    resumeAll->trigger();
    wait();
    require(conflicts==1 && QFile::exists(input+"/delay"),"changed target rechecked");
    send(left,{"plain.txt"},"");
    send(left,{"tree"},"nested-copy");
    destinationNames::Plan filtered{{},false,false};
    filtered.settings.fileMask="*.txt";
    filtered.cancelled=[] {return false;};
    require(filtered.scan(input+"/tree",out) && filtered.rows.size()==3 && filtered.rows.last().skipped,"filtered subtree");
    destinationNames::Plan stopped{{},false,false};
    stopped.cancelled=[] {return true;};
    require(!stopped.scan(input+"/tree",out) && stopped.rows.isEmpty(),"cancel traversal");
    engine::ConnectOptions o;
    o.host="127.0.0.1"; o.user="test";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    left->navigate(input);
    pauseAll->trigger();
    send(left,mixed,"",true);
    send(left,{"A.txt","B.txt"},"*.bak");
    require(pendingTransfers.size()>=2,"queued names");
    const auto id=pendingTransfers.last();
    const auto frozen=records[id].settings.targetName;
    require(frozen=="A.bak" || frozen=="B.bak","literal job");
    transfer::Job restored;
    require(transfer::decode(transfer::encode(records.value(id)),restored) &&
            restored.settings.targetName==frozen,"persist literal target");
    cancelJobs({id});
    queueView->selectRow(rowOf(id));
    retry(false);
    require(pendingTransfers.last()!=id && records[pendingTransfers.last()].manualRetry &&
            records[pendingTransfers.last()].settings.targetName==frozen,"retry target");
    resumeAll->trigger();
    wait();
    right->refresh();
    send(right,{"down.txt"},"local.txt",true);
    require(conflicts==1 && QFile::exists(input+"/skip"),"no repeat");
    qInfo()<<"PASS grouped choices, collision, cancel and delayed target refresh";
    qInfo()<<"PASS target patterns, local, upload retry and download";
  };
  uiCmd["names-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    engine::TransferSettings s;
    s.namePolicy=1;
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    require(saveTransferPresets({{id,{"Windows",s}}}) &&
      loadTransferPresets().value(id).settings.namePolicy==1,"saved rule");
    auto mac=s;
    mac.namePolicy=2;
    mac.nameReplacement=1;
    QStringList reasons;
    require(destinationNames::convert("valid?.txt",mac,reasons)=="valid?.txt" &&
      destinationNames::convert("one:two",mac,reasons)=="one-two","mac");
    int reviews=0,conflicts=0;
    QMap<QString,QString> paths;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      if (d->objectName()=="overwrite") {
        ++conflicts;
        d->findChild<QPushButton*>("skipButton")->click();
        return;
      }
      auto *table=d->findChild<QTableWidget*>("destinationNames");
      if (!table) return;
      ++reviews;
      if (reviews==1) { d->reject(); return; }
      bool unique=false;
      for (int i=0;i<table->rowCount();++i) {
        auto *item=table->item(i,0);
        const auto target=table->item(i,1)->text();
        const auto why=table->item(i,2)->text();
        if (item->text().endsWith("/skip?")) item->setCheckState(Qt::Unchecked);
        else paths.insert(item->text(),target);
        unique|=why.contains("collision");
        require(!target.contains('?') && !target.contains(':') && !target.contains("/../"),"safe paths");
      }
      require(unique,"duplicate replacement");
      d->accept();
    });
    timer.start(20);
    for (int mode:{0,1,2,3}) {
      const bool down=mode==3,up=mode==2;
      const QString target=up?"/dest":down?root+"/download":root+"/out";
      paths.clear();
      submit({down?"/remote?":root+"/tree?"},target,down,up,false,false,0,&s);
      uiCmd.at("waitidle")({});
      require(reviews==mode+1,"one review");
      if (mode==0) {
        require(!QFileInfo::exists(target+"/tree_"),"cancel creates nothing");
        require(QDir().mkpath(target+"/tree_"),"existing fixture");
        QFile old(target+"/tree_/_CON.txt");
        require(old.open(QIODevice::WriteOnly) && old.write("keep")==4,"existing bytes");
        continue;
      }
      for (auto it=paths.cbegin();it!=paths.cend();++it) {
        const auto from=(down?root+"/right":QString())+it.key();
        const auto to=(up?root+"/right":QString())+it.value();
        if (QFileInfo(from).isDir()) {require(QFileInfo(to).isDir(),"directory");continue;}
        QFile a(from),b(to);
        qInfo()<<from<<to;
        require(a.open(QIODevice::ReadOnly) && b.open(QIODevice::ReadOnly),"visible target");
        require(b.readAll()==((mode==1 && to.endsWith("/_CON.txt"))?QByteArray("keep"):a.readAll()),"bytes");
      }
    }
    require(conflicts==1,"existing destination reviewed");
    timer.stop();
    s.nameReplacement=2;
    require(saveTransferPresets({{id,{"Percent",s}}}) &&
      loadTransferPresets().value(id).settings.nameReplacement==2,"percent preset");
    engine::TransferSettings decode=s;
    decode.nameReplacement=3;
    for (auto original:QStringList{"Frage?.txt","Frage%3F.txt","x*","hello.","NUL.txt","Grüße"}) {
      const auto encoded=destinationNames::convert(original,s,reasons);
      require(destinationNames::convert(encoded,decode,reasons)==original,"roundtrip");
    }
    for (auto unsafe:QStringList{"%2e%2E","a%2fb","%5C","%00","%0D"})
      require(destinationNames::convert(unsafe,decode,reasons).isEmpty(),"unsafe escape");
    transfer::Job persisted,restoredPercent;
    persisted.source=root+"/Frage%3F.txt";
    persisted.destination=root+"/Frage?.txt";
    persisted.settings=decode;
    persisted.settings.targetName="Frage?.txt";
    require(transfer::decode(transfer::encode(persisted),restoredPercent) &&
      restoredPercent.settings.nameReplacement==3 && restoredPercent.settings.targetName=="Frage?.txt","queue literal restored");
    persisted.settings.targetName="../bad";
    require(!transfer::decode(transfer::encode(persisted),restoredPercent),"queue traversal refused");
    QTimer review;
    QObject::connect(&review,&QTimer::timeout,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (d && d->findChild<QTableWidget*>("destinationNames")) d->accept();
    });
    review.start(20);
    for (bool remote:{false,true}) {
      const auto dir=remote?QString("/dest"):root+"/encoded";
      const auto final=root+(remote?"/round-remote":"/round-local");
      s.targetName="Test-*";
      submit({root+"/Grün?"},dir,false,remote,false,false,0,&s);
      uiCmd.at("waitidle")({});
      const auto start=dir+"/Test-Grün%3F";
      for (auto escaped:QStringList{"Frage%3F.txt","Frage%253F.txt"})
        require(QFileInfo::exists((remote?root+"/right":QString())+start+"/sub%3F/"+escaped),"escaped leaf");
      submit({start},final,remote,false,false,false,0,&decode);
      uiCmd.at("waitidle")({});
      for (auto name:QStringList{"Frage?.txt","Frage%3F.txt"}) {
        QFile restored(final+"/Test-Grün?/sub?/"+name);
        require(restored.open(QIODevice::ReadOnly) && restored.readAll()==name.toUtf8(),"restored literal");
      }
    }
    qInfo()<<"PASS name preview, percent roundtrip, mask, literal percent and path agreement";
  };
