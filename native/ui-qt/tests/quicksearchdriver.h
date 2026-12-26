  uiCmd["quicksearch-test"]=[&](const QStringList &){
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const QKeySequence standard(Qt::CTRL|Qt::Key_K);
    require(searchAction->shortcut()==standard && searchAction->associatedObjects().size()>=2,"shortcut and menu");
    auto press=[](QWidget *w,Qt::Key key,Qt::KeyboardModifiers modifiers=Qt::NoModifier){
      QKeyEvent e(QEvent::KeyPress,key,modifiers);
      QApplication::sendEvent(w,&e);
    };
    QSettings db;
    const auto name=shortcuts::commands["main-rename"].name;
    engine::ConnectOptions profile;
    profile.host="127.0.0.1";
    profile.user="test";
    profile.port=qEnvironmentVariableIntValue("SYNC_PORT");
    profile.password=qgetenv("SYNC_PASSWORD").toStdString();
    if (!profile.port) profile.port=22;
    require(saveSite(name,profile) && saveSite("Second",profile),"fixtures");
    db.setValue("sites/"+name+"/folder","Team");
    db.setValue("sites/Second/folder","Other");
    for (const auto key:{"pass","key","token","user","note"})
      db.setValue("sites/Second/"+QString(key),"private-marker");
    left->navigate(root+"/source");
    left->selectNames({"original.txt"});
    auto *view=left->view();
    auto run=[&](QString term,auto test,bool keyboard=false){
      window.activateWindow();
      view->setFocus();
      QApplication::processEvents();
      bool opened=false;
      QObject guard;
      QTimer::singleShot(0,&guard,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && d->objectName()=="quickSearch","search dialog");
        opened=true;
        auto *input=d->findChild<QLineEdit*>();
        auto *list=d->findChild<QListWidget*>();
        input->setText(term);
        test(input,list);
      });
      if (keyboard) press(view,Qt::Key_K,Qt::ControlModifier);
      else searchAction->trigger();
      require(opened,"opened");
    };
    run("private-marker",[&](auto *input,auto *list){
      require(!list->count(),"private data excluded");
      input->setText(name);
      require(list->currentItem() && list->currentItem()->text()=="Team / "+name,"folder");
      press(input,Qt::Key_Down);
      require(list->currentItem()->text().startsWith(name),"command with same name");
      press(input,Qt::Key_Up);
      require(list->currentItem()->text()=="Team / "+name,"previous group");
      press(input,Qt::Key_Escape);
    },true);
    require(window.focusWidget()==view && left->selectedItems()==QStringList{"original.txt"},"escape restores selection");
    bool inspected=false;
    run(name,[&](auto *input,auto*){
      press(input,Qt::Key_Down);
      QTimer::singleShot(0,&window,[&]{
        auto *rename=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        require(rename && rename->textValue()=="original.txt","original command confirmation");
        inspected=true;
        rename->reject();
      });
      press(input,Qt::Key_Return);
    });
    require(inspected && QFileInfo::exists(root+"/source/original.txt"),"command cancelled");
    inspected=false;
    run(FscText::tr("Appearance"),[&](auto *input,auto*){
      QTimer::singleShot(0,&window,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && d->focusWidget() && d->focusWidget()->objectName()=="appearance","setting focus");
        inspected=true;
        d->reject();
      });
      press(input,Qt::Key_Return);
    });
    require(inspected,"preferences");
    auto *rename=shortcuts::commands["main-rename"].actions.first().data();
    rename->setEnabled(false);
    run(name,[&](auto *input,auto *list){
      require(list->count()==2,"disabled command excluded");
      press(input,Qt::Key_Escape);
    });
    rename->setEnabled(true);
    run("Other / Second",[&](auto *input,auto*){
      engine::credentialsLocked=true;
      press(input,Qt::Key_Return);
    });
    require(!engine::remoteConnected(),"lock during search");
    engine::credentialsLocked=false;
    shortcuts::saved["main-rename"]="Ctrl+K";
    shortcuts::update("main-rename",rename);
    QAction duplicate;
    quicksearch::bind(&duplicate);
    require(duplicate.shortcut().isEmpty() && rename->shortcut()==standard,"previous binding");
    shortcuts::saved["quickSearch"]="F12";
    shortcuts::update("quickSearch",&duplicate);
    require(duplicate.shortcut()==QKeySequence(Qt::Key_F12),"configurable");
    if (qEnvironmentVariableIsSet("SYNC_PORT")) {
      run("Team / "+name,[&](auto *input,auto*){press(input,Qt::Key_Return);});
      require(engine::remoteConnected(),"selected connection");
    }
    qInfo("PASS quick search");
  };
