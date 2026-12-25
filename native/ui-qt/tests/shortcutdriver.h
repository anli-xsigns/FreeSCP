  uiCmd["keys-test"] = [&](const QStringList &args) {
    using syncTest::require;
    bool initial=args.first()=="initial";
    auto press=[](QWidget *widget,Qt::Key key) {
      widget->window()->activateWindow();
      widget->setFocus();
      QApplication::processEvents();
      for (auto type : {QEvent::KeyPress,QEvent::KeyRelease}) {
        QKeyEvent event(type,key,Qt::NoModifier);
        QApplication::sendEvent(widget,&event);
      }
      QApplication::processEvents();
    };
    auto change=[&](bool accept,bool reset) {
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d!=nullptr,"preferences");
        auto *search=d->findChild<QLineEdit*>("keySearch");
        auto *table=d->findChild<QTableWidget*>("keyTable");
        require(table && search,"controls");
        search->setText("Session log");
        require(table->currentRow()>=0 && !table->isRowHidden(table->currentRow()),"search");
        search->clear();
        if (reset) d->findChild<QPushButton*>("resetAllKeys")->click();
        else {
          auto changeKey=[&](QString id,Qt::Key key) {
            auto *edit=d->findChild<QKeySequenceEdit*>("key-"+id);
            require(edit!=nullptr,"key editor");
            edit->setKeySequence(QKeySequence(key));
          };
          changeKey("sessionLog",Qt::Key_F12);
          changeKey("larger",Qt::Key_F12);
          changeKey("parent",Qt::Key_F11);
          changeKey("deleteSite",Qt::Key_F12);
          changeKey("main-copy",Qt::Key_F14);
        }
        if (accept) d->accept(); else d->reject();
      });
      showPreferences();
    };
    if (initial) {
      auto map=shortcuts::saved;
      map["main-copy"]="Backspace";
      require(shortcuts::conflict("main-copy",map)==shortcuts::commands["parent"].name,"overlap");
      map["main-copy"]="F4";
      require(shortcuts::conflict("main-copy",map)==shortcuts::commands["main-edit"].name,"conflict");
      change(false,false);
      require(shortcuts::saved.isEmpty(),"cancel");
      change(true,false);
    }
    require(shortcuts::saved.value("sessionLog")=="F12","restart");
    require(tbLog->toolTip().contains(QKeySequence(Qt::Key_F12).toString(QKeySequence::NativeText)),"toolbar hint");
    bool menu=false;
    for (auto *a : window.findChildren<QAction*>())
      if (a->property("baseMenu").toString().endsWith("\tCtrl+L") &&
          a->text().endsWith(QKeySequence(Qt::Key_F12).toString(QKeySequence::NativeText))) menu=true;
    require(menu,"menu hint");
    auto *action=shortcuts::commands["sessionLog"].actions.first().data();
    int hits=0;
    QObject lifetime;
    QObject::connect(action,&QAction::triggered,&lifetime,[&]{ ++hits; });
    press(left->view(),Qt::Key_F12);
    require(hits==1,"single trigger");
    QLineEdit input(&window);
    input.show();
    int files=0;
    auto *copy=shortcuts::commands["main-copy"].actions.first().data();
    auto connection=QObject::connect(copy,&QAction::triggered,&lifetime,[&]{ ++files; });
    press(&input,Qt::Key_F14);
    require(files==0,"typing guard");
    QObject::disconnect(connection);
    input.hide();
    auto path=qEnvironmentVariable("SYNC_ROOT");
    QDir().mkpath(path+"/child");
    left->navigate(path+"/child");
    press(left->view(),Qt::Key_F11);
    require(left->path()==path,"panel binding");
    QString refusal;
    std::unique_ptr<EditorWindow> editor(EditorWindow::create(&window,"test","hello",&refusal));
    editor->show();
    auto *edit=editor->findChild<QPlainTextEdit*>();
    const int size=edit->font().pointSize();
    press(edit,Qt::Key_F12);
    require(hits==1 && edit->font().pointSize()==size+1,"editor scope");
    editor.reset();
    QTimer::singleShot(0,&window,[] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *sites=d->findChild<QTreeWidget*>();
      auto *a=shortcuts::commands["deleteSite"].actions.last().data();
      syncTest::require(sites->actions().contains(a) && a->shortcut()==QKeySequence(Qt::Key_F12),"login scope");
      d->reject();
    });
    showLoginDialog(&window);
    if (!initial) {
      change(true,true);
      require(shortcuts::saved.isEmpty() && action->shortcut()==QKeySequence(Qt::CTRL|Qt::Key_L),"defaults");
    }
    qInfo()<<"PASS keys, contexts, typing, conflict and restart"<<shortcuts::store<<initial;
  };
