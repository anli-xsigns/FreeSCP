  uiCmd["german-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto capture=[&](QWidget *w,QString name) {
      require(w && w->isVisible(),"visible");
      for (auto *button : w->findChildren<QPushButton*>()) {
        if (!button->isVisible() || button->text().isEmpty()) continue;
        require(button->width()>=button->fontMetrics().horizontalAdvance(QString(button->text()).remove('&')),"clipped button");
      }
      require(w->grab().save(root+"/"+name+".png"),"render");
    };
    auto probe=[&](QString name,QString title,auto run) {
      bool seen=false;
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && d->windowTitle()==title,"dialog title");
        if (name=="login") {
          require(d->findChild<QPushButton*>("loginAction")->text()=="Anmelden","login");
          d->findChild<QLineEdit*>("siteSearch")->setText("Müller & Söhne");
        }
        if (name=="overwrite") {
          auto *cancel=d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Cancel);
          require(cancel->isDefault() && cancel->text().remove('&')=="Abbrechen","cancel default");
        }
        if (name=="preferences") {
          auto *search=d->findChild<QLineEdit*>("settingsSearch");
          require(search->placeholderText()=="Einstellungen suchen","search");
        }
        capture(d,name);
        seen=true;
        d->reject();
      });
      run();
      require(seen,"rendered dialog");
    };
    queueDock->show();
    newTabTool->window()->resize(1320,750);
    QApplication::processEvents();
    require(tbQueue->text()=="Warteschlange" && tbCompare->text()=="Vergleichen" &&
            queueModel->horizontalHeaderItem(0)->text()=="Vorgang" &&
            left->view()->model()->headerData(1,Qt::Horizontal).toString().startsWith("Größe"),"translated main");
    capture(&window,"main");
    probe("login","Anmelden",[&]{ showLoginDialog(&window); });
    probe("preferences","Einstellungen",showPreferences);
    probe("sync","Synchronisieren",doSync);
    probe("overwrite","Überschreiben bestätigen",[&] {
      bool apply=false;
      auto choice=transfer::compareFiles(&window,{},{},"/Grüße & %1","/Öl","Test",false,false,
                                         1,2,false,false,false,apply);
      require(choice==transfer::Decision::Cancel && !apply,"overwrite aborted");
    });
    QString refusal;
    std::unique_ptr<EditorWindow> editor(EditorWindow::create(&window,"Grüße.txt","ÄÖÜ ß",&refusal));
    editor->show();
    bool save=false;
    for (auto *a : editor->findChildren<QAction*>()) if (a->text()=="Speichern") save=true;
    require(save,"editor");
    capture(editor.get(),"editor");
    for (int n : {0,1,5}) {
      auto question=FscText::tr("Delete %n item(s)?",nullptr,n);
      require(question==QString::number(n)+(n==1?" Element löschen?":" Elemente löschen?"),"count");
      require(appMessage(&window,FscText::tr("Delete"),question,QMessageBox::Yes|QMessageBox::No,
                         QMessageBox::No)==QMessageBox::No,"safe default");
    }
    qInfo()<<"PASS German dialogs, queue, compare, editor, labels, paths and defaults";
  };
