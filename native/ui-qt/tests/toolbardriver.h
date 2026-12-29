  uiCmd["create-test"]=[&](const QStringList &){
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT"),dir=qEnvironmentVariable("DASH_SHOT");
    bool de=qEnvironmentVariable("FREESCP_LANGUAGE")=="de_DE";
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.user="test";o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");o.localDir=s8(root+"/local");
    require(connectWith(o),"SFTP connection");
    left->navigate(root+"/local");right->navigate("/");
    auto button=[](FilePanel *p,QString id){return p->findChild<QToolButton*>(id);};
    QStringList ids{"newfile","newdir","newlink"};
    QStringList labels=de?QStringList{"Neue Datei","Neuer Ordner","Neue Verknüpfung"}:QStringList{"New file","New folder","New link"};
    for(auto mode:{Appearance::Dark,Appearance::Light}) for(int size:{0,1,2}) for(int w:{840,1540}){
      appearance.save(mode);
      for(auto b:window.findChildren<QToolButton*>()) if(b->property("panelTool").toBool()) b->setIconSize(iconsizes::size(size));
      window.resize(w,600);
      for(int i=0;i<3;++i) QApplication::processEvents();
      for(auto pane:{left,right}){
        auto bar=pane->findChild<QWidget*>("panelOperations");
        int last=-1;
        for(int i=0;i<3;++i){
          auto b=button(pane,ids[i]);
          require(b && b->isVisible() && b->isEnabled() && !b->menu() && !b->icon().isNull(),"direct buttons");
          require(b->toolTip()==labels[i] && b->accessibleName()==labels[i],"localized names");
          require(bar->rect().contains(b->geometry()) && b->x()>last,"order and containment");
          for(auto sibling:bar->findChildren<QToolButton*>())
            if(sibling!=b && sibling->isVisible()) require(!b->geometry().intersects(sibling->geometry()),"overlap");
          last=b->geometry().right();
        }
        if(!dir.isEmpty() && pane==left && de && size==2)
          window.grab(QRect(bar->mapTo(&window,QPoint()),bar->size())).save(dir+"/bar"+QString::number(w)+(mode==Appearance::Dark?"dark":"light")+".png");
      }
    }
    for(auto pane:{left,right}) for(int i=0;i<3;++i) for(bool confirm:{false,true}){
      (pane==left?right:left)->onActivated();
      QString name=(confirm?"create-":"cancel-")+QString(pane==left?"left":"right")+QString::number(i);
      int calls=0;
      if (i<=1) {
        window.activateWindow();
        QApplication::processEvents();
        const auto rows=pane->view()->model()->rowCount();
        button(pane,ids[i])->click();
        auto *field=qobject_cast<QLineEdit*>(window.focusWidget());
        require(field && field->selectedText()==labels[i] && pane->view()->model()->rowCount()==rows+1,"draft");
        require(!QFileInfo::exists(root+(pane==left?"/local/":"/right/")+labels[i]),"no early write");
        field->setText(name);
        QKeyEvent finish(QEvent::KeyPress,confirm?Qt::Key_Return:Qt::Key_Escape,Qt::NoModifier);
        QApplication::sendEvent(field,&finish);
        if (!i && confirm) {
          auto *editor=editorTabs->current();
          require(editor && editor->text().isEmpty() && editor->close(),"empty editor");
        }
        require(!pane->editingName() && (!confirm || pane->selectedItems()==QStringList{name}),"draft closed");
      } else {
      QTimer::singleShot(10,&window,[&]{
        auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && active==pane,"clicked side");++calls;
        if(i==2){
          require(d->findChild<QLineEdit*>("target"),"link dialog");
          d->findChild<QLineEdit*>("target")->setText("note.txt");
          d->findChild<QLineEdit*>("name")->setText(name);
        } else {
          auto input=qobject_cast<QInputDialog*>(d);
          require(input,"name dialog");input->setTextValue(name);
        }
        if(confirm) d->accept();else d->reject();
      });
      button(pane,ids[i])->click();require(calls==1,"one dialog");
      }
      QFileInfo item(root+(pane==left?"/local/":"/right/")+name);
      require(confirm==(i==2?item.isSymLink():i==1?item.isDir():item.isFile()),"creation result");
      require(!QFileInfo::exists(root+(pane==left?"/right/":"/local/")+name),"other unchanged");
    }
    o.protocol=engine::Protocol::Ftp;o.port=qEnvironmentVariableIntValue("FTP_PORT");
    require(connectWith(o),"FTP connection");
    require(!button(right,"newlink")->isEnabled() && button(left,"newlink")->isEnabled() &&
            button(right,"newfile")->isEnabled() && button(right,"newdir")->isEnabled(),"FTP link only");
    qInfo()<<"PASS create buttons both panes, SFTP, FTP, sizes, modes and language"<<de;
  };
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

  uiCmd["icons-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const int scale=qEnvironmentVariableIntValue("QT_SCALE_FACTOR");
    auto select=[&](int n,bool accept) {
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d!=nullptr,"preferences");
        d->setProperty("testControlsDecision",true);
        for (QString key : {QString("lists"),QString("tools")}) {
          if (n<0) d->findChild<QPushButton*>(key+"IconReset")->click();
          else d->findChild<QComboBox*>(key+"Icons")->setCurrentIndex(key=="lists"?n:2-n);
        }
        if (accept) d->accept(); else d->reject();
      });
      showPreferences();
    };
    auto check=[&](int list,int tools) {
      QApplication::processEvents();
      auto *view=left->view();
      require(view->iconSize().width()==list && right->view()->iconSize().width()==list &&
              view->verticalHeader()->defaultSectionSize()>=list+2,"row size");
      require(tb->iconSize().width()==tools && newTabTool->iconSize().width()==tools &&
              left->findChild<QToolButton*>("historyBack")->iconSize().width()==tools,"toolbar size");
      require(tb->actions().first()==actDisconnect,"order preserved");
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *sites=d->findChild<QTreeWidget*>();
        require(sites && sites->iconSize().width()==list &&
                sites->visualItemRect(sites->topLevelItem(0)).height()>=list,"site row");
        d->reject();
      });
      showLoginDialog(&window);
      const auto folder=folderStyle::icon("#cb5729","star");
      const auto profile=tabColor::icon("server","#cb5729");
      const auto base=folder.pixmap(QSize(list,list),scale).toImage();
      const auto overlay=linkOverlayIcon(folder).pixmap(QSize(list,list),scale).toImage();
      const auto server=profile.pixmap(QSize(list,list),scale).toImage();
      require(base.width()==list*scale && overlay.size()==base.size() && server.size()==base.size(),"device size");
      int diff=0, color=0;
      for (int y=0;y<base.height();++y) for (int x=0;x<base.width();++x) {
        if (x<base.width()/2 && y>=base.height()/2 && base.pixel(x,y)!=overlay.pixel(x,y)) ++diff;
        if (server.pixelColor(x,y)==QColor("#cb5729")) ++color;
      }
      require(diff>5 && color>10,"link badge and profile color");
      auto shot=view->viewport()->grab();
      require(shot.devicePixelRatio()==scale && shot.save(qEnvironmentVariable("SYNC_ROOT")+
              QString("/list-%1-%2.png").arg(scale).arg(list)),"scaled capture");
    };
    if (args.first()=="initial") {
      select(2,false); check(16,16);
      for (int i=0;i<3;++i) { select(i,true); check(16+8*i,32-8*i); }
    } else {
      check(32,16);
      select(-1,true); check(16,16);
    }
    qInfo()<<"PASS toolbar and list icons, color, overlay, capture"<<scale<<args;
  };

  uiCmd["bar-layout"]=[&](const QStringList &args){
    using syncTest::require;
    auto settle=[] {for(int i=0;i<6;++i) QApplication::processEvents();};
    auto set=[&](int font,int icon,bool accept){
      QTimer::singleShot(0,&window,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d!=nullptr,"toolbar preferences");
        d->setProperty("testControlsDecision",true);
        auto *choice=d->findChild<QComboBox*>("toolbarFont");
        auto *icons=d->findChild<QComboBox*>("toolsIcons");
        icons->setCurrentIndex(icon);
        if(font<0) d->findChild<QPushButton*>("toolbarFontReset")->click();
        else choice->setCurrentIndex(font);
        require(choice->currentIndex()==(font<0?1:font) && icons->currentIndex()==icon,"independent reset");
        auto preview=d->findChild<QLabel*>("toolbarFontPreview");
        require(preview->font().pointSizeF()==iconsizes::toolbarFont(choice->currentIndex()).pointSizeF(),"preview");
        if(accept) d->accept();else d->reject();
      });
      showPreferences();settle();
    };
    auto standard=QApplication::font().pointSizeF();
    if(args.first()=="restart") {
      settle();
      require(tb->font().pointSizeF()==standard+2 && fkeys->font().pointSizeF()==standard+2 &&
        left->findChild<QToolButton*>("newdir")->font().pointSizeF()==standard+2,"restart");
      set(-1,2,true);
      require(tb->font().pointSizeF()==standard && tb->iconSize().width()==32,"font only reset");
      qInfo()<<"PASS toolbar restart and reset";return;
    }
    set(2,2,false);
    require(iconsizes::fontIndex()==1 && tb->font().pointSizeF()==standard,"cancel");
    int cases=0,hidden=0;
    auto *more=fkeys->findChild<QToolButton*>("functionOverflow");
    for(int f:{0,1,2}) for(int n:{0,1,2}) {
      set(f,n,true);
      const auto point=standard+(f-1)*(f==2?2:1);
      auto icon=iconsizes::size(n);
      for(int w:{840,1610,980}) {
        window.resize(w,660);
        splitter->setSizes({w/3,2*w/3});settle();
        auto inspect=[&](QWidget *bar) {
          QList<QRect> rects;
          for(auto *b:bar->findChildren<QToolButton*>()) {
            if(!b->isVisible() || b->objectName()=="qt_toolbar_ext_button") continue;
            auto rect=QRect(b->mapTo(bar,QPoint()),b->size());
            if(!bar->rect().contains(rect) || b->font().pointSizeF()!=point || b->width()<b->sizeHint().width()-2)
              qInfo()<<f<<n<<w<<bar->objectName()<<bar->size()<<b->text()<<rect<<b->sizeHint()<<b->font().pointSizeF();
            require(bar->rect().contains(rect) && b->font().pointSizeF()==point,"bounds or font");
            require(b->height()>=qMax(icon.height(),b->fontMetrics().height())+6,"height");
            if(b->toolButtonStyle()==Qt::ToolButtonIconOnly) require(qAbs(b->width()-b->height())<=2,"square");
            else require(b->width()>=b->sizeHint().width()-2,"text clipped");
            for(auto other:rects) if(rect.intersects(other)){qInfo()<<f<<n<<w<<bar->objectName()<<bar->size()<<b->toolTip()<<rect<<other;require(false,"overlap");}
            rects.append(rect);
          }
        };
        inspect(tb);inspect(fkeys);
        for(auto *p:{left,right}) {
          inspect(p->findChild<QToolBar*>());
          inspect(p->findChild<QWidget*>("panelOperations"));
          for(auto name:{"newfile","newdir","newlink"})
            require(p->findChild<QToolButton*>(name)->isVisible(),"direct command");
        }
        int missing=0;
        for(auto *b:fkeys->findChildren<QToolButton*>()) if(b!=more && !b->isVisible()) ++missing;
        require(more->isVisible()==(missing>0),"overflow visibility");
        if(missing) {
          QMetaObject::invokeMethod(more->menu(),"aboutToShow");
          require(more->menu()->actions().size()==missing,"overflow count");++hidden;
        }
        ++cases;
      }
    }
    require(hidden>0 && hidden<cases,"narrow and wide");
    qInfo()<<"PASS toolbar layouts"<<cases<<"overflow"<<hidden<<qgetenv("FREESCP_LANGUAGE")<<window.devicePixelRatioF();
  };
