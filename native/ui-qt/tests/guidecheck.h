  // Exercise resources in the shipped executable, without a platform desktop.
  uiCmd["guide-check"] = [&](const QStringList &) {
    if (QApplication::platformName()!="offscreen") return;
    bool ok=shortcuts::keys("main-about",shortcuts::saved).contains(QKeySequence(Qt::Key_F1));
    auto inspect=[&](QString topic) {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d) {ok=false; return;}
      auto *page=d->findChild<QTextBrowser*>();
      auto *search=d->findChild<QLineEdit*>();
      auto *list=d->findChild<QListWidget*>();
      auto *back=d->findChild<QPushButton*>("guideBack");
      if (!page || !list || !search || !back) {ok=false;d->reject();return;}
      ok &= page->objectName()=="chapter."+topic && !page->openExternalLinks() && !page->openLinks();
      if (topic=="home") {
        QFile data(":/handbook.json");
        ok &= data.open(QIODevice::ReadOnly);
        qInfo().noquote()<<"GUIDE"<<QJsonDocument::fromJson(data.readAll()).toJson(QJsonDocument::Compact);
        qInfo().noquote()<<"TITLE"<<d->windowTitle();
        ok &= list->count()>=10;
        for (int i=1;i<list->count();++i) {
          const auto title=list->item(i)->text();
          search->setText(title);
          ok &= !list->item(i)->isHidden();
          list->itemActivated(list->item(i));
          ok &= page->toPlainText().contains(title) && back->isEnabled();
          back->click();
          ok &= page->objectName()=="chapter.home";
        }
        page->anchorClicked(QUrl("transfer"));
        ok &= page->objectName()=="chapter.transfer";
        page->anchorClicked(QUrl("missing"));
        ok &= page->objectName()=="chapter.home";
      }
      qInfo().noquote()<<"TOPIC"<<topic<<page->toPlainText().section('\n',0,0);
      d->accept();
    };
    QTimer::singleShot(0,&window,[&]{inspect("home");});
    handbook::show(&window);
    auto click=[&](QWidget *d,QString id) {
      auto *help=d?d->findChild<QPushButton*>("help."+id):nullptr;
      if (!help) {ok=false;return;}
      QTimer::singleShot(0,help,[&,id]{inspect(id);});
      help->click();
    };
    click(queueWidget,"queue");
    auto check=[&](QString id,auto launch){
      QTimer::singleShot(0,&window,[&,id]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        click(d,id);
        if (d) d->reject();
      });
      launch();
    };
    check("login",[&]{showLoginDialog(&window);});
    check("transfer",[&]{
      engine::TransferSettings choice;
      showCopyDialog(FscText::tr("Copy"),right,left,{"example"},left->path(),choice,false);
    });
    check("sync",[&]{
      directorySync::showDialog(&window,left->path(),right->path(),true,
          directorySync::Profile::local(left->path(),right->path()),"Lab");
    });
    check("automation",[&]{automation::show(&window,[](QString){});});
    qInfo("%s guide",ok?"PASS":"FAIL");
  };
