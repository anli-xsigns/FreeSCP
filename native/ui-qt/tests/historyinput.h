  uiCmd["history-input"]=[&](const QStringList &args) {
    using syncTest::require;
    const bool native=args.first()=="native";
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto otherLeft=left->history,otherRight=right->history;
    const auto priorLeft=otherLeft->paths,priorRight=otherRight->paths;
    if (!native) {
      engine::ConnectOptions o;
      o.host="127.0.0.1";
      o.user="test";
      o.password=qgetenv("SYNC_PASSWORD").toStdString();
      o.port=qEnvironmentVariableIntValue("SYNC_PORT");
      require(connectWith(o),"history SFTP");
    }
    const QString base[]={root+"/left",native?root+"/right":QString()};
    FilePanel *panes[]={left,right};
    window.show();
    window.activateWindow();
    auto flush=[] {
      QEventLoop loop;
      QTimer::singleShot(25,&loop,&QEventLoop::quit);
      loop.exec();
    };
    flush();
    for (int i:{0,1}) {
      auto *pane=panes[i];
      pane->history->paths.clear();
      pane->history->index=-1;
      for (auto dir:{"/A","/B","/C"}) require(pane->navigate(base[i]+dir),"three sibling folders");
    }
    int position[]={2,2};
    auto verify=[&](QString label) {
      flush();
      for (int i:{0,1}) {
        const auto expected=base[i]+"/"+QString(QChar('A'+position[i]));
        if (panes[i]->path()!=expected) qInfo()<<label<<i<<panes[i]->path()<<"expected"<<expected;
        require(panes[i]->path()==expected && panes[i]->history->index==position[i] &&
                panes[i]->history->paths.size()==3,"exactly one history step in target panel");
      }
    };
    auto focus=[&](int i) {
      panes[i]->view()->setFocus();
      panes[i]->onActivated();
      flush();
      require(active==panes[i],"active pane");
    };
    auto point=[&](int i,QString name) {
      auto *view=panes[i]->view();
      if (name.isEmpty()) {
        const auto p=view->viewport()->rect().bottomRight()-QPoint(14,14);
        require(!view->indexAt(p).isValid(),"blank space");
        return p;
      }
      for (int row=0;row<view->model()->rowCount();++row) {
        auto index=view->model()->index(row,0);
        if (index.data()==name) return view->visualRect(index).center();
      }
      require(false,"fixture item");
      return QPoint();
    };
    auto step=[&](int i,int direction,QString label) {
      position[i]=qBound(0,position[i]-direction,2);
      verify(label);
    };
    auto mouse=[&](int i,int direction,QString name) {
      focus(1-i);
      auto *area=panes[i]->view()->viewport();
      auto pos=point(i,name);
      auto button=direction==1?Qt::BackButton:Qt::ForwardButton;
      for (auto type:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
        QMouseEvent event(type,pos,area->mapToGlobal(pos),button,
          type==QEvent::MouseButtonPress?button:Qt::NoButton,Qt::NoModifier);
        QApplication::sendEvent(area,&event);
      }
      step(i,direction,"Qt mouse "+name);
    };
    auto key=[&](QWidget *target,Qt::Key k,Qt::KeyboardModifiers mods) {
      for (auto type:{QEvent::KeyPress,QEvent::KeyRelease}) {
        QKeyEvent event(type,k,mods);
        QApplication::sendEvent(target,&event);
      }
    };
    verify("start");
    for (int i:{0,1}) {
      mouse(i,1,"sample"); mouse(i,1,"child"); mouse(i,1,{});
      mouse(i,-1,{}); mouse(i,-1,"sample"); mouse(i,-1,"child");
      focus(i);
      key(panes[i]->view(),Qt::Key_Left,Qt::AltModifier); step(i,1,"Alt+Left");
      key(panes[i]->view(),Qt::Key_Right,Qt::AltModifier); step(i,-1,"Alt+Right");
      key(panes[i]->view(),Qt::Key_Back,Qt::NoModifier); step(i,1,"Back key");
      key(panes[i]->view(),Qt::Key_Forward,Qt::NoModifier); step(i,-1,"Forward key");
#ifdef Q_OS_MACOS
      key(panes[i]->view(),Qt::Key_BracketLeft,Qt::ControlModifier); step(i,1,"Command+[");
      key(panes[i]->view(),Qt::Key_BracketRight,Qt::ControlModifier); step(i,-1,"Command+]");
#endif
    }
    qInfo()<<"PASS Qt mouse over file, folder, empty list, endpoints, Alt arrows, Back/Forward keys and panel isolation";
#ifdef Q_OS_MACOS
    if (native) {
      for (int i:{0,1}) {
        focus(1-i);
        auto send=[&](QString kind,int direction,QString name=QString()) {
          const auto pos=panes[i]->view()->viewport()->mapTo(&window,point(i,name));
          historyTest::send(&window,pos,kind,direction);
          if (kind=="vertical" || kind=="scroll") verify(kind);
          else step(kind=="mouse" || kind=="swipe"?i:1-i,direction,kind);
        };
        for (int dir:{1,1,-1,-1}) { send("swipe",0); send("swipe",dir); }
        send("vertical",1); send("scroll",1);
        send("mouse",1,"sample"); send("mouse",1,"child"); send("mouse",1);
        send("mouse",-1); send("mouse",-1,"sample"); send("mouse",-1,"child");
        focus(1-i);
        for (auto kind:{"arrow","US","DE"}) {
          send(kind,1); send(kind,1); send(kind,-1); send(kind,-1);
        }
      }
      QDialog other(&window);
      other.show();
      flush();
      historyTest::send(&other,QPoint(20,20),"swipe",1);
      verify("other window");
      other.close();
      window.activateWindow();
      flush();
      qInfo()<<"PASS AppKit 0/+1 and 0/-1, vertical, scroll, foreign window, buttons 3/4, Option arrows, US and German layouts";
    }
#endif
    focus(0);
    QLineEdit field(&window);
    field.setText("two words");
    field.show();
    field.setFocus();
    flush();
    key(&field,Qt::Key_Left,Qt::AltModifier);
    verify("text editing");
#ifdef Q_OS_MACOS
    if (native) {
      historyTest::send(&window,QPoint(10,10),"US",1);
      verify("Command+[ while editing");
    }
#endif
    field.hide();
    focus(0);
    const auto prior=shortcuts::saved;
    shortcuts::saved["main-back"]="F12";
    auto *action=shortcuts::commands["main-back"].actions.first().data();
    shortcuts::update("main-back",action);
    key(left->view(),Qt::Key_Left,Qt::AltModifier);
    verify("remapped");
#ifdef Q_OS_MACOS
    if (native) {
      historyTest::send(&window,QPoint(10,10),"DE",1);
      verify("German shortcut after remapping");
    }
#endif
    key(left->view(),Qt::Key_F12,Qt::NoModifier);
    step(0,1,"custom");
    shortcuts::saved=prior;
    shortcuts::update("main-back",action);
    left->findChild<QToolButton*>("historyForward")->click();
    step(0,-1,"toolbar");
    auto map=prior;
    map["main-rename"]="Alt+Left";
    require(!shortcuts::keys("main-back",map).contains(QKeySequence(Qt::ALT|Qt::Key_Left)),"custom priority");
    if (!native) require(otherLeft!=left->history && otherRight!=right->history &&
        otherLeft->paths==priorLeft && otherRight->paths==priorRight,"inactive histories");
    qInfo()<<"PASS editing, customized bindings and toolbar";
  };
