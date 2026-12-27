  uiCmd["crash-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto phase=args.value(0);
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto report=crashes::pending();
    if (phase=="off" || phase=="mark") {
      require(bool(crashCapture.file)==(phase=="mark"),"capture setting");
      if (crashCapture.file)
        require(::write(crashCapture.file->handle(),"A",1)==1,"synthetic marker");
      std::_Exit(86);
    }
    if (phase=="enable") {
      require(!crashes::enabled() && !crashCapture.file,"default off");
    } else {
      require(report.text.startsWith("FreeSCP " FREESCP_VERSION) &&
              report.text.contains("SIGABRT") && !report.text.contains(root) &&
              !report.text.contains("marker"),"minimal report");
    }
    QTimer errors;
    QObject::connect(&errors,&QTimer::timeout,&window,[&]{
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (box && box->icon()==QMessageBox::Warning) {
        errors.stop();
        box->accept();
      }
    });
    QTimer::singleShot(0,&window,[&]{
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto button=[&](QString label)->QPushButton* {
        for (auto *b:d->findChildren<QPushButton*>())
          if (b->text().remove('&')==label) return b;
        qFatal("Missing button %s",qPrintable(label));
      };
      if (phase=="enable") {
        d->findChild<QCheckBox*>()->click();
        button("Save settings")->click();
        return;
      }
      const auto preview=d->findChild<QPlainTextEdit*>()->toPlainText();
      auto *send=button("Send report…");
      require(preview==report.text && !send->isEnabled() && button("Save locally")->isEnabled(),"preview");
      if (phase=="discard") return button("Discard")->click();
      if (phase=="save") {
        QFile file(diagnostics::save(root,preview,true));
        require(file.open(QIODevice::ReadOnly) && file.readAll()==preview.toUtf8(),"local copy");
        return d->reject();
      }
      auto *field=d->findChild<QLineEdit*>();
      for (auto url:{"http://localhost","https://user:pass@localhost","https://localhost/?token=x"}) {
        field->setText(url);
        require(!send->isEnabled(),"unsafe URL");
      }
      const auto recipient=qEnvironmentVariable("RECEIVER")+"/"+phase;
      field->setText(recipient);
      require(send->isEnabled(),"recipient");
      QTimer::singleShot(0,d,[&]{
        auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        require(box && box->text()==recipient+"\n\n"+preview &&
                box->defaultButton()==box->button(QMessageBox::No),"confirmation");
        box->button(phase=="cancel"?QMessageBox::No:QMessageBox::Yes)->click();
      });
      if (phase=="fail" || phase=="redirect") errors.start(20);
      send->click();
      require(!errors.isActive(),"error shown");
      if (phase!="send") d->reject();
    });
    crashes::show(&window,crashCapture);
    require(crashes::enabled() && crashCapture.file,"enabled");
    require(crashes::pending().text.isEmpty()==(phase=="enable" || phase=="discard" || phase=="send"),"retention");
    qInfo("PASS crash reports");
  };
  uiCmd["diagnostic-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto folder=root+"/out";
    const auto log=sessionLogs::writer().path();
    require(log.startsWith(root+"/"),"isolated logs");
    const auto marker="host-marker user-marker token-marker password-marker /private/key-marker";
    QSettings().setValue("test/private",marker);
    require(fileMarks::saveNote("local",root+"/private","local-note-marker"),"private note fixture");
    const auto tag=QByteArray("2026-01-01T00:00:00.000Z ");
    QByteArray sample="FreeSCP session log v1\n";
    for (int i=0;i<700;++i) sample+=tag+"connected\n";
    sample+=tag+"upload failed "+marker+"\n"+tag+marker+"\n"+tag+"download completed\n";
    QFile file(log);
    require(file.open(QIODevice::WriteOnly) && file.write(sample)==sample.size(),"fixture");
    file.close();
    auto view=[&](bool write) {
      QTimer::singleShot(0,&window,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *preview=d->findChild<QPlainTextEdit*>();
        require(!preview->toPlainText().contains("download completed"),"opt in");
        for (auto *check:d->findChildren<QCheckBox*>()) check->click();
        const auto text=preview->toPlainText();
        require(text.contains("download completed") && text.contains("16 KiB") &&
                text.size()<diagnostics::limit && !text.contains("marker") && !text.contains(root),"allowlist");
        if (write) {
          const auto path=diagnostics::save(folder,text);
          QFile saved(path);
          require(!QFileInfo(path).fileName().contains("marker") && saved.open(QIODevice::ReadOnly)
                  && saved.readAll()==text.toUtf8(),"exact preview");
        }
        d->reject();
      });
      diagnostics::show(&window);
    };
    view(false);
    require(QDir(folder).entryList(QDir::Files|QDir::Hidden).isEmpty(),"cancel");
    view(true);
    require(file.open(QIODevice::ReadOnly) && file.readAll()==sample &&
            QSettings().value("test/private").toString()==marker,"unchanged sources");
    require(diagnostics::excerpt(root+"/absent")==FscText::tr("Session log unavailable."),"missing");
    const auto denied=root+"/denied";
    if (getuid()!=0) require(diagnostics::save(denied,"test").isEmpty(),"write denied");
    struct rlimit oldLimit{};
    require(getrlimit(RLIMIT_FSIZE,&oldLimit)==0,"old limit");
    auto small=oldLimit;
    small.rlim_cur=1;
    auto handler=signal(SIGXFSZ,SIG_IGN);
    require(setrlimit(RLIMIT_FSIZE,&small)==0,"space limit");
    const auto failed=diagnostics::save(folder,QString(4096,'X'));
    setrlimit(RLIMIT_FSIZE,&oldLimit);
    signal(SIGXFSZ,handler);
    require(failed.isEmpty() && QDir(folder).entryList(QDir::Files|QDir::Hidden).size()==1,"partial file");
    qInfo("PASS diagnostics preview, privacy, missing logs, cancel and write failures");
  };
  uiCmd["history-test"] = [&](const QStringList &) {
    using syncTest::require;
    updates::setEnabled(false);
    QSettings().setValue("updates/channel","Beta");
    const bool de=qgetenv("FREESCP_LANGUAGE").startsWith("de");
    const QString literal="<img src='https://example.invalid/image'><script>alert(1)</script>";
    auto view=[&](bool upcoming,int count) {
      QTimer::singleShot(0,&window,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *list=d->findChild<QListWidget*>();
        auto *notes=d->findChild<QPlainTextEdit*>();
        require(list && notes && list->count()==count,"history scope");
        auto text=list->currentItem()->text();
        if (!upcoming) {
          require(text.contains(de?"Installiert":"Installed") && text.contains(FSC_BUILD),"selected build");
          require(notes->toPlainText().contains("portable"),"bundled notes");
        } else {
          require(text.contains("99.0.0") && text.contains("Beta") && text.contains("2026-02-04"),"candidate");
          require(notes->toPlainText()==literal,"inert remote text");
          list->setCurrentRow(1);
          require(notes->toPlainText().contains(de?"Keine":"No release"),"missing notes");
        }
        d->reject();
      });
      updates::history(&window,upcoming);
      require(!updates::enabled() && releases::channel()==1,"no settings change");
    };
    view(false,1);
    updates::fixtureCatalog(QJsonArray{
      QJsonObject{{"tag_name","v0.1.0"}},
      QJsonObject{{"tag_name","v98.0.0"}},
      QJsonObject{{"tag_name","v99.0.0-beta.11"},{"prerelease",true},{"published_at","2026-02-04T10:05:00Z"},{"body",literal}},
      QJsonObject{{"tag_name","v99.0.0-dev.12"},{"prerelease",true}},
      QJsonObject{{"tag_name","invalid"}}});
    view(false,4);
    view(true,3);
    qInfo("PASS history, channels, offline notes and plain text");
  };
  uiCmd["preferences-test"] = [&](const QStringList &args) {
    using syncTest::require;
    bool initial=args.first()=="initial";
    const auto before=QSettings().value("prefs/appearance");
    auto exercise=[&](bool accept) {
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d!=nullptr,"preferences");
        d->setProperty("testControlsDecision",true);
        auto *tabs=d->findChild<QTabWidget*>();
        auto *search=d->findChild<QLineEdit*>("settingsSearch");
        auto *results=d->findChild<QListWidget*>("settingsResults");
        auto *mode=d->findChild<QComboBox*>("appearance");
        require(mode->currentIndex()==(initial?0:2),"existing profile");
        auto *channel=d->findChild<QComboBox*>("updateChannel");
        auto *effect=d->findChild<QLabel*>("channelEffect");
        require(channel && effect && channel->currentIndex()==(initial?0:2),"saved channel");
        const auto text=effect->text();
        channel->setCurrentIndex(initial?2:0);
        require(effect->text()!=text && releases::channel()==(initial?0:2),"channel preview");
        require(tabs->count()>=10 && results->count()==tabs->count(),"all categories");
        auto find=[&](QString term) {
          search->setText(term);
          require(results->count()>0,"search");
          results->setCurrentRow(0);
          QApplication::processEvents();
        };
        const bool german=qEnvironmentVariable("FREESCP_LANGUAGE").startsWith("de");
        find(german ? "aRsTeLl" : "pPeArAn");
        require(mode->isVisible() && mode->findChild<QFrame*>("settingHighlight"),"focus and highlight");
        mode->setCurrentIndex(initial ? 2 : 1);
        // Exercise the transition after the scripted screenshot timer would have fired.
        if (!initial && !accept) {
          QEventLoop pause;
          QTimer::singleShot(350,&pause,&QEventLoop::quit);
          pause.exec();
          require(d->isVisible(),"preferences must stay open until a decision");
          qInfo()<<"PASS preferences still open after 350 ms";
        }
        find(german ? "sIcher" : "SECuri");
        require(d->findChild<QLineEdit*>("agentSocket")->isVisible(),"category");
        find(german ? "parallele Über" : "parallel tran");
        require(d->findChild<QSpinBox*>("globalLimit")->isVisible(),"form field");
        search->setText("no_such_option");
        require(!results->count() && d->findChild<QLabel*>("settingsEmpty")->isVisible(),"no matches");
        search->clear();
        require(results->count()==tabs->count() && mode->currentIndex()==(initial?2:1),"retained draft");
        auto *table=d->findChild<QTableWidget*>("comparisonTools");
        d->findChild<QPushButton*>("addTool")->click();
        d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        require(d->isVisible() && table->isVisible() && table->currentColumn()==0,"validation");
        table->removeRow(table->currentRow());
        if (accept) d->accept(); else d->reject();
      });
      showPreferences();
    };
    exercise(false);
    require(QSettings().value("prefs/appearance")==before,"discard");
    require(releases::channel()==(initial?0:2),"channel cancel");
    exercise(true);
    require(releases::channel()==(initial?2:0) && !QSettings().value("updates/install").toBool(),
            "channel saved independently");
    require(QSettings().value("prefs/appearance").toInt()==(initial?2:1),"save");
    qInfo()<<"PASS categories, search, focus, drafts, validation and restart"<<initial;
  };

  uiCmd["settings-file"] = [&](const QStringList &args) {
    using syncTest::require;
    using preferencefile::Plan;
    auto stage=args.first();
    const auto fileName=qEnvironmentVariable("SETTINGS_FIXTURE");
    QSettings s;
    if (stage=="export") {
      for (auto key : {"sites/test/password","ssh/agentSocket","masterPassword","openByExtension",
                       "comparison/tools","transferProfiles/private/selection","history","jobs",
                       "hostKeys/one","editors","prefs/serverLimits","prefs/confirmDelete"})
        s.setValue(key,"EXCLUDED_SECRET_MARKER");
      s.setValue("prefs/appearance",2);
      s.setValue("icons/tools",1);
      s.setValue("editor/size",19);
      s.setValue("editor/family",editorfont::system().family());
      s.setValue("lists/text",QColor("#cccccc"));
      s.setValue("lists/background",QColor("#151515"));
      s.setValue("win/explorer",true);
      s.setValue("toolbars/main",QStringList{"tab","-","queue"});
      s.setValue(shortcuts::store,QVariantMap{{"sessionLog","F12"}});
      s.setValue("prefs/parallelMax",6);
      engine::TransferSettings defaults;
      defaults.speedLimitKB=123;
      defaults.fileMask="*.txt";
      saveTransferSettings(defaults);
      require(saveTransferPresets({{QUuid::createUuid().toString(),{"Text",defaults}}}),"preset fixture");
      s.setValue("transferProfiles/private/selection","EXCLUDED_SECRET_MARKER");
      require(preferencefile::writeFile(fileName,preferencefile::groups),"export");
      require(preferencefile::writeFile(fileName+".style",{"appearance"}),"subset");
    } else if (stage=="import") {
      s.setValue("prefs/appearance",1);
      s.setValue("prefs/parallelMax",3);
      s.setValue("prefs/confirmDelete",true);
      s.setValue("sites/main/password","UNCHANGED");
      s.setValue("transferProfiles/private/selection","custom");
      QFile file(fileName);
      require(file.open(QIODevice::ReadOnly),"fixture");
      auto bytes=file.readAll();
      require(!bytes.contains("EXCLUDED_SECRET_MARKER"),"no secrets");
      Plan plan;
      require(plan.read(bytes),"valid import");
      require(plan.warnings.isEmpty(),"supported values");
      auto check=[&] {
        require(s.value("prefs/appearance").toInt()==1 && s.value("prefs/parallelMax").toInt()==3 &&
                !s.value("win/explorer").toBool(),"no partial changes");
      };
      auto preview=[&](Plan &proposal,bool accept) {
        QTimer::singleShot(0,&window,[&] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          require(d && d->findChild<QPlainTextEdit*>()->toPlainText().contains("prefs/appearance"),"preview");
          if (accept) d->accept(); else d->reject();
        });
        return preferencefile::preview(&window,proposal);
      };
      require(!preview(plan,false),"cancel");
      check();
      auto original=QJsonDocument::fromJson(bytes).object();
      auto malformed=[&](QJsonObject obj) {
        Plan invalid;
        require(!invalid.read(QJsonDocument(obj).toJson()) && invalid.changes.isEmpty(),"invalid ignored");
        check();
      };
      auto obj=original;
      obj["version"]=2;
      malformed(obj);
      auto data=original["categories"].toObject();
      auto category=data["transfer"].toObject();
      for (auto key : {"ssh/agentSocket","prefs/confirmDelete","../sites/password","editors","history"}) {
        auto bad=category;
        bad[key]="bad";
        data["transfer"]=bad;
        obj=original;
        obj["categories"]=data;
        malformed(obj);
      }
      category["prefs/parallelMax"]=3.5;
      data["transfer"]=category;
      obj["categories"]=data;
      malformed(obj);
      Plan invalid;
      require(!invalid.read(bytes.left(bytes.size()/2)),"truncated");
      obj=original;
      obj["platform"]=obj["platform"]=="macos" ? "linux" : "macos";
      data=original["categories"].toObject();
      auto controls=data["controls"].toObject();
      controls["shortcuts"]=QJsonObject{{"sessionLog","F5"}};
      data["controls"]=controls;
      auto appearance=data["appearance"].toObject();
      appearance["editor/family"]="MissingFontTest987654321";
      data["appearance"]=appearance;
      obj["categories"]=data;
      Plan cross;
      require(cross.read(QJsonDocument(obj).toJson()) && cross.warnings.size()==2 &&
              !cross.changes.contains(shortcuts::store),"font and platform conflict");
      check();
      QFile subset(fileName+".style");
      Plan style;
      require(subset.open(QIODevice::ReadOnly) && style.read(subset.readAll()) && style.apply(),"selected group");
      require(s.value("prefs/appearance").toInt()==2 && s.value("prefs/parallelMax").toInt()==3 &&
              !s.value("win/explorer").toBool(),"unselected groups retained");
      s.setValue("prefs/appearance",1);
      require(preview(plan,true) && plan.apply(),"confirm");
    } else {
      require(appearance.mode()==Appearance::Dark && explorer->isChecked() && tb->iconSize().width()==24 &&
              tb->actions().size()==3 && tb->actions().last()==tbQueue && editorfont::standard().pointSize()==19 &&
              left->view()->palette().base().color()==QColor("#151515"),"visual preferences");
      require(gLimits.global==6 && engine::transferSettings().speedLimitKB==123 &&
              loadTransferPresets().size()==1 && loadTransferPresets().first().name=="Text" &&
              loadTransferPresets().first().settings.fileMask=="*.txt","transfer");
      require(s.value("prefs/confirmDelete").toBool() && s.value("sites/main/password")=="UNCHANGED" &&
              s.value("transferProfiles/private/selection")=="custom" &&
              shortcuts::saved.value("sessionLog")=="F12","excluded and portable");
    }
    qInfo()<<"PASS settings file"<<stage;
  };

  uiCmd["locale-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const bool german=args.at(0)=="de";
    const int previous=args.at(1).toInt(), next=args.at(2).toInt();
    const bool accept=args.at(3)=="ok";
    const QString name="Büro %1";
    QSettings settings;
    if (args.last()=="seed") {
      settings.setValue("sites/main/host",name);
      settings.setValue("toolbars/main",QStringList{"tab","-","queue"});
      settings.setValue(shortcuts::store,QVariantMap{{"sessionLog","F12"}});
    } else {
      require(tb->actions().size()==3 && tb->actions().last()==tbQueue &&
              shortcuts::saved.value("sessionLog")=="F12","stable controls");
    }
    addLocalTab();
    tabBar->setTabText(curTab,name);
    const auto actions=tb->actions();
    const auto ready=FscText::tr("Ready");
    require(ready==(german ? "Bereit" : "Ready"),"startup language");
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      require(d!=nullptr,"preferences");
      auto *choice=d->findChild<QComboBox*>("language");
      auto *notice=d->findChild<QLabel*>("languageNotice");
      require(choice && choice->isVisible() && choice->currentIndex()==previous &&
              choice->itemText(0)==(german ? "Systemsprache" : "System language") &&
              choice->itemText(1)=="Deutsch" && choice->itemText(2)=="English","language selector");
      choice->setCurrentIndex(next);
      require(notice && notice->isVisible() && notice->text().contains(german ? "nächsten Start" : "next time"),
              "restart notice");
      if (accept) d->accept(); else d->reject();
    });
    showPreferences();
    int saved=accept ? next : previous;
    require(settings.contains(FscText::languageKey)==(saved!=0) &&
            FscText::preference()==(saved==1 ? "de" : saved==2 ? "en" : ""),"saved choice");
    require(FscText::tr("Ready")==ready && tabBar->tabText(curTab)==name &&
            settings.value("sites/main/host")==name && tb->actions()==actions,"state");
    const auto date=QDate(2026,12,25);
    require(QLocale().toString(1234.5)==QLocale::system().toString(1234.5) &&
            QLocale().toString(date)==QLocale::system().toString(date),"regional formats");
    qInfo()<<"PASS language"<<args;
  };
