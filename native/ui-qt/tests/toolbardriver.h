  uiCmd["toolbar-test"] = [&](const QStringList &args) {
    using syncTest::require;
    auto mouse=[](QWidget *w) {
      syncTest::require(w!=nullptr,"missing widget");
      auto p=w->rect().center();
      for (auto type : {QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent e(type,QPointF(p),QPointF(w->mapToGlobal(p)),Qt::LeftButton,
                      type==QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(w,&e);
      }
    };
    auto change=[&](ToolbarLayout *layout,bool reset,bool accept) {
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d!=nullptr,"customization");
        auto click=[&](QString id){ mouse(d->findChild<QPushButton*>(id)); };
        if (reset) click("defaults");
        else {
          auto *list=d->findChild<QListWidget*>("layoutOrder");
          list->setCurrentRow(list->count()-1);
          click("up");
          click("insert");
          require(list->currentItem()->data(Qt::UserRole)=="-","separator");
          click("remove");
          list->setCurrentRow(0);
          click("remove");
        }
        if (accept) d->accept(); else d->reject();
      });
      layout->customize();
    };
    if (args.first()=="initial") {
      const auto old=tb->actions();
      change(mainTools,false,false);
      require(tb->actions()==old,"cancel");
      change(mainTools,false,true);
      change(left->navigation,false,true);
    }
    require(tb->actions().first()==actDisconnect && !actDisconnect->isEnabled() &&
            tb->actions().last()==tbXfer && tb->actions().at(tb->actions().size()-2)==tbPrefs,"main order");
    auto *nav=left->findChild<QToolBar*>("leftToolbar");
    auto *other=right->findChild<QToolBar*>("rightToolbar");
    require(nav && other && nav->actions().first()->objectName()=="left.filter" &&
            other->actions().first()->objectName()=="right.open","separate order");
    auto *tree=nav->actions().at(nav->actions().size()-2);
    require(tree->objectName()=="left.tree" && !tree->icon().isNull(),"moved icon");
    const bool before=left->treeVisible(), unchanged=right->treeVisible();
    mouse(nav->widgetForAction(tree));
    require(left->treeVisible()!=before && right->treeVisible()==unchanged,"target panel");
    QMenu overflow;
    left->navigation->populate(&overflow);
    overflow.actions().at(nav->actions().size()-2)->trigger();
    require(left->treeVisible()==before,"overflow");
    if (args.first()=="restart") {
      change(mainTools,true,true);
      require(tb->actions().first()->objectName()=="main.tab" &&
              nav->actions().first()->objectName()=="left.filter","independent defaults");
    }
    qInfo()<<"PASS toolbar actions, mouse, overflow and persistence"<<args;
  };
