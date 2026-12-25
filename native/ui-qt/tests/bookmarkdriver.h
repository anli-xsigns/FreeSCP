  uiCmd["bookmark-test"] = [&](const QStringList & args) {
    using syncTest::require;
    engine::ConnectOptions options;
    options.host="127.0.0.1";
    options.user="test";
    options.port=qgetenv("TEST_PORTS").split(',').first().toInt();
    options.protocol=engine::Protocol::Sftp;
    const bool first=args.first()=="initial";
    QSettings settings;
    if (first) {
      settings.setValue("bookmarks",QStringList{"/global"});
      require(saveSite("First",options) && saveSite("Second",options),"save profiles");
    }
    auto open = [&](QString name) {
      engine::ConnectOptions o;
      require(loadSite(name,o),"load");
      o.password=qgetenv("TEST_PASS").split(',').first().toStdString();
      require(connectWith(o) && !bookmarkScope(right).isEmpty(),"connect saved");
      right->onActivated();
    };
    for (int i : {0,1}) {
      const QString own=i ? "/second" : "/first";
      open(i ? "Second" : first ? "First" : "Moved");
      auto scope=bookmarkScope(right);
      require(bookmarkList(bookmarkScope(left)).isEmpty(),"panel separation");
      QTimer::singleShot(0,&window,[&] {
        auto * d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto * pick=d->findChild<QComboBox *>("bookmarkScope");
        auto * list=d->findChild<QListWidget *>("bookmarks");
        require(pick && pick->count()==2 && list->count()==1 && list->item(0)->text()=="/global","legacy global");
        pick->setCurrentIndex(1);
        if (first) {
          require(!list->count(),"empty profile");
          for (QString path : QStringList{"/common",own}) {
            d->findChild<QLineEdit *>("path")->setText(path);
            d->findChild<QPushButton *>("saveBookmark")->click();
          }
        }
        require(list->count()==2 && list->item(1)->text()==own,"isolated profile");
        list->setCurrentRow(1);
        d->accept();
      });
      doOpenDir();
      require(right->path()==own,"open matching profile");
      auto * menu=window.findChild<QMenu *>("bookmarksRight");
      menu->aboutToShow();
      QStringList paths;
      QAction * common=nullptr;
      for (auto * action : menu->actions()) if (action->data().isValid()) {
        paths << action->data().toString();
        if (paths.last()=="/common") common=action;
      }
      require(paths==QStringList{"/global","/common",own} && common,"matching menu");
      common->trigger();
      require(right->path()=="/common","menu target");
      if (first && !i) {
        for (auto * pane : {left,right}) {
          const auto root = pane==left ? qEnvironmentVariable("SYNC_ROOT")+"/a/right" : QString();
          const auto projects = root+"/Projects";
          const auto deep = projects+"/A/Images";
          pane->navigate(deep);
          auto * caption = dynamic_cast<PathCaption *>(pane->findChild<QStackedWidget *>());
          auto * bar = caption->currentWidget();
          caption->setFixedWidth(1800);
          QApplication::processEvents();
          int x=0;
          for (const auto & step : panellogic::pathHierarchy(s8(deep))) {
            x+=bar->fontMetrics().horizontalAdvance(u8(step.label))+26;
            if (u8(step.path)==projects) break;
          }
          const auto hidden = gShowHidden;
          gShowHidden=false;
          auto arrow = [&] {
            QPoint pos(x-6,6);
            QMouseEvent click(QEvent::MouseButtonRelease,QPointF(pos),QPointF(bar->mapToGlobal(pos)),
                              Qt::LeftButton,Qt::NoButton,Qt::NoModifier);
            QApplication::sendEvent(bar,&click);
            auto * popup=qobject_cast<QMenu *>(QApplication::activePopupWidget());
            require(popup && popup->actions().size()==2 && popup->actions().last()->text()=="B","children only");
            return popup;
          };
          arrow()->close();
          require(pane->path()==deep,"cancel");
          auto * stale=arrow();
          caption->invalidate();
          stale->actions().last()->trigger();
          stale->close();
          require(pane->path()==deep,"stale ignored");
          auto * popup=arrow();
          popup->actions().last()->trigger();
          popup->close();
          require(pane->path()==projects+"/B","sibling");
          pane->goBack();
          require(pane->path()==deep,"single history entry");
          bool ok=false;
          require(caption->onChildren(projects+"/B",ok).isEmpty() && ok,"empty");
          caption->onChildren(projects+"/missing",ok);
          require(!ok,"missing");
          gShowHidden=true;
          require(caption->onChildren(projects,ok).contains(".hidden"),"hidden");
          gShowHidden=hidden;
          caption->setMinimumWidth(0);
          caption->setMaximumWidth(QWIDGETSIZE_MAX);
        }
        require(renameSite("First","Moved"),"rename profile");
        settings.setValue("sites/Moved/folder","Moved folder");
        require(scope==bookmarkScope(right),"same stable id");
      }
    }
    if (!first) {
      deleteSite("Second");
      require(bookmarkScope(right).isEmpty() && bookmarkList()==QStringList{"/global"},"global only");
      require(saveSite("Second",options),"replace");
      open("Second");
      require(bookmarkList(bookmarkScope(right)).isEmpty(),"no inheritance");
    }
  };
