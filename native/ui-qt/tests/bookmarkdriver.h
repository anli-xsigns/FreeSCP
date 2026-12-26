  uiCmd["bookmark-test"] = [&](const QStringList & args) {
    using syncTest::require;
    engine::ConnectOptions options;
    options.host="127.0.0.1";
    options.user="test";
    options.port=qgetenv("TEST_PORTS").split(',').first().toInt();
    options.protocol=engine::Protocol::Sftp;
    const bool first=args.first()=="initial";
    QSettings settings;
    const auto localBase=qEnvironmentVariable("SYNC_ROOT")+"/a/right";
    const QVariant priorFile=QStringList{"local",localBase+"/plain","file"};
    if (!first) require(recentTargets::list().contains(priorFile),"persist recent target");
    if (first) {
      settings.setValue("bookmarks",QStringList{"/global"});
      require(saveSite("First",options),"first profile");
      options.port=qgetenv("TEST_PORTS").split(',').last().toInt();
      require(saveSite("Second",options),"second profile");
    }
    auto open = [&](QString name) {
      engine::ConnectOptions o;
      require(loadSite(name,o),"load");
      o.password=qgetenv("TEST_PASS").split(',').at(name=="Second" && o.port!=qgetenv("TEST_PORTS").split(',').first().toInt()?1:0).toStdString();
      require(connectWith(o) && !bookmarkScope(right).isEmpty(),"connect saved");
      right->onActivated();
    };
    require(toggleBookmarks->isChecked()!=first,"persisted visibility");
    if (first) toggleBookmarks->trigger();
    auto * strip=right->findChild<QWidget *>("bookmarkBar");
    auto buttonFor = [&](QString target) -> QToolButton * {
      for (auto * b : strip->findChildren<QToolButton *>())
        if (!b->isHidden() && b->toolTip()==target) return b;
      return nullptr;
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
      QApplication::processEvents();
      require(!strip->isHidden() && buttonFor(own) && !buttonFor(i?"/first":"/second"),"profile bar");
      buttonFor(own)->click();
      require(right->path()==own,"bar navigation");
      auto previous=right->onListError;
      right->onListError=nullptr;
      auto saved=bookmarkList(scope);
      setBookmarkList(saved+QStringList{"/lost","/a/both","/b/both"},scope);
      updateBookmarks();
      require(buttonFor("/lost"),"new path");
      buttonFor("/lost")->click();
      require(right->path()==own,"missing leaves path");
      right->onListError=previous;
      strip->setFixedWidth(64);
      QApplication::processEvents();
      auto * more=strip->findChild<QToolButton *>("moreBookmarks");
      require(more && !more->isHidden(),"overflow");
      QStringList extra;
      for (auto * a : more->menu()->actions()) extra << a->text();
      require(extra.contains("/a/both") && extra.contains("/b/both"),"full duplicate paths");
      more->menu()->actions().first()->trigger();
      require(right->path()=="/global","overflow navigation");
      strip->setMinimumWidth(0);
      strip->setMaximumWidth(QWIDGETSIZE_MAX);
      setBookmarkList(saved,scope);
      updateBookmarks();
      QApplication::processEvents();
      require(!buttonFor("/lost"),"removed path");
      toggleBookmarks->trigger();
      require(strip->isHidden(),"hide");
      toggleBookmarks->trigger();
      require(!strip->isHidden(),"show");
      auto * pairs=window.findChild<QMenu *>("pairsRight");
      auto local=qEnvironmentVariable("SYNC_ROOT")+"/a/right";
      for (auto *pane:{right,left}) {
        if (pane==left && i) continue;
        auto base=pane==left?local:QString();
        require(pane->navigate(base+"/"),"favorites root");
        QMenu context;
        const auto key="files/"+fileScope(pane);
        const auto file=base+"/plain";
        pane->selectNames({"plain"});
        if (first) {
          require(bookmarkList(key).isEmpty(),"no other server favorites");
          favoriteAction(&context,pane)->trigger();
        }
        require(bookmarkList(key)==QStringList{file},"saved favorite");
        require(pane->navigate(base+"/common") && visitFile(pane,fileScope(pane),file) &&
          pane->selectedItems()==QStringList{"plain"},"select only");
        if (!first) {
          favoriteAction(&context,pane)->trigger();
          require(bookmarkList(key).isEmpty() && visitFile(pane,fileScope(pane),file),"remove only");
        }
        require(!visitFile(pane,fileScope(pane),base+"/missing") &&
                !visitFile(pane,"disconnected",file),"unavailable favorites");
        pane->selectNames({"Projects"});
        favoriteAction(&context,pane)->trigger();
        require(bookmarkList(bookmarkScope(pane)).contains(base+"/Projects"),"folder bookmark");
        favoriteAction(&context,pane)->trigger();
        require(!bookmarkList(bookmarkScope(pane)).contains(base+"/Projects"),"remove folder");
      }
      right->onActivated();
      qInfo("PASS favorites");
      if (!i) {
        if (first) {
          left->navigate(local+"/global");
          right->navigate("/first");
          auto editPair = [&](QString name, QAction * item) {
            QTimer::singleShot(0,&window,[&] {
              auto * d=QApplication::activeModalWidget();
              d->findChild<QLineEdit *>("pairName")->setText(name);
              d->findChild<QDialogButtonBox *>()->button(QDialogButtonBox::Save)->click();
            });
            item->trigger();
          };
          pairs->aboutToShow();
          editPair("One",pairs->actions().first());
          pairs->aboutToShow();
          editPair("Project",pairs->actions()[1]->menu()->actions().first());
          require(directoryPairs::store(scope,{},{"Other",local+"/common","/second"}),"other pair");
          require(!directoryPairs::store(scope,{},{"project",local,"/"}),"duplicate rejected");
          require(directoryPairs::store(scope,{},{"Temporary",local,"/"}) &&
                  directoryPairs::store(scope,"Temporary",{}),"remove pair");
        }
        pairs->aboutToShow();
        require(directoryPairs::read(scope).size()==2,"restored pairs");
        actSync->setChecked(true);
        const auto priorJob=nextJob;
        for (auto name : {"Other","Project"}) {
          for (auto * item : pairs->actions()) if (item->data()==name) item->trigger();
          const bool project=QString(name)=="Project";
          require(left->path()==local+(project?"/global":"/common") && right->path()==(project?"/first":"/second"),"open pair");
        }
        require(actSync->isChecked() && nextJob==priorJob,"no other operation");
        actSync->setChecked(false);
        auto failed=directoryPairs::open(left,right,{"bad",local+"/missing","/second"});
        require(failed.contains("local") && failed.contains(local+"/missing"),"local error");
        failed=directoryPairs::open(left,right,{"bad",local+"/common","/missing"});
        require(failed.contains("remote") && failed.contains("/missing"),"remote error");
        require(left->path()==local+"/global" && right->path()=="/first" && !QFile::exists(local+"/missing"),"unchanged");
      } else require(directoryPairs::read(scope).isEmpty(),"separate pairs");
      if (first && !i) {
        for (auto * pane : {left,right}) {
          const auto root = pane==left ? qEnvironmentVariable("SYNC_ROOT")+"/a/right" : QString();
          const auto projects = root+"/Projects";
          const auto deep = projects+"/A/Images";
          pane->navigate(deep);
          auto * caption = dynamic_cast<PathCaption *>(pane->findChild<QStackedWidget *>());
          if (QApplication::platformName()=="offscreen") QApplication::setActiveWindow(&window);
          auto wait=[](int ms){QEventLoop loop; QTimer::singleShot(ms,&loop,&QEventLoop::quit); loop.exec();};
          caption->startEdit();
          auto *input=caption->findChild<QLineEdit*>();
          auto press=[&](int key){
            QKeyEvent ev(QEvent::KeyPress,key,Qt::NoModifier);
            QApplication::sendEvent(input,&ev);
          };
          auto visible=[&]() -> QListWidget* {
            for (auto *list:window.findChildren<QListWidget*>("folderSuggestions"))
              if (list->isVisible()) return list;
            return nullptr;
          };
          const auto slow=root+"/slow/Gr";
          input->setText(slow+"/Leaf");
          input->setCursorPosition(slow.size());
          wait(760);
          require(visible() && visible()->count()==2,"matching folders");
          press(Qt::Key_Down);
          require(visible()->currentRow()==1,"arrow");
          if (visible()->currentItem()->text()!="Grün & gelb") press(Qt::Key_Up);
          press(Qt::Key_Tab);
          require(input->text()==root+"/slow/Grün & gelb/Leaf","complete middle segment");
          press(Qt::Key_Return);
          require(pane->path()==input->text(),"confirmed path");
          caption->startEdit();
          input->setText(slow);
          wait(760);
          require(visible(),"suggest again");
          press(Qt::Key_Escape);
          require(!visible() && caption->editing(),"dismiss first");
          press(Qt::Key_Escape);
          require(!caption->editing(),"cancel second");
          caption->startEdit();
          input->setText(root+"/denied/Test");
          wait(300);
          require(!visible() && caption->editing(),"free editing");
          auto list=caption->onChildren;
          bool superseded=false;
          caption->onChildren=[&](const QString &level,bool &ok) {
            input->setText(root+"/missing/zzz");
            superseded=true;
            return list(level,ok);
          };
          caption->invalidate();
          input->setText(slow);
          wait(760);
          caption->onChildren=list;
          require(superseded && !visible(),"stale reply");
          press(Qt::Key_Escape);
          pane->navigate(deep);
          qInfo("PASS path completion");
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
    if (first) {
      for (auto * pane : {left,right}) {
        const auto base = pane==left ? qEnvironmentVariable("SYNC_ROOT")+"/a/right" : QString();
        auto jump = [&](bool forward,int index,QStringList expected) {
          auto * button = pane->findChild<QToolButton *>(forward ? "historyForward" : "historyBack");
          require(button && button->isEnabled(),"direction");
          button->customContextMenuRequested(QPoint(3,3));
          auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
          require(menu && menu->actions().size()>=expected.size(),"history menu");
          for (int i=0; i<expected.size(); ++i)
            require(menu->actions()[i]->data()==base+expected[i],"nearest first");
          if (index>=0) menu->actions()[index]->trigger();
          menu->close();
        };
        for (QString p : {"/first","/second","/global","/common"}) pane->navigate(base+p);
        jump(false,-1,{"/global","/second"});
        require(pane->path()==base+"/common","cancel");
        jump(false,1,{"/global","/second","/first"});
        require(pane->path()==base+"/second","direct jump");
        jump(true,0,{"/global","/common"});
        pane->goBack();
        pane->navigate(base+"/first");
        require(!pane->findChild<QToolButton *>("historyForward")->isEnabled(),"new branch");
        jump(false,1,{"/second","/first"});
        pane->goForward();
        require(pane->path()==base+"/second","repeat distinct");
        const auto tab = tabBar->currentIndex();
        auto original=pane->history;
        tabBar->setCurrentIndex(tab-1);
        require(original!=pane->history,"different history");
        tabBar->setCurrentIndex(tab);
        require(original==pane->history && pane->path()==base+"/second","restored history");
        jump(true,0,{"/first"});
        if (pane==left) {
          const auto missing=base+"/removed";
          require(QDir().mkdir(missing),"fixture");
          pane->navigate(missing);
          pane->navigate(base+"/common");
          require(QDir().rmdir(missing),"removed");
          const auto before=pane->history->index;
          auto report=pane->onListError;
          pane->onListError=nullptr;
          pane->goBack();
          pane->onListError=report;
          require(before==pane->history->index && pane->path()==base+"/common","failed jump");
        }
      }
      qInfo() << "PASS history directions, cancellation, repeated visits, tab restoration, branching and unreachable target";
    }
    auto *recentMenu=window.findChild<QMenu*>("recentTargets");
    require(recentMenu && !recentScope(right).isEmpty(),"recent endpoint");
    recentTargets::clear();
    left->onActivated();
    require(left->navigate(localBase+"/common") && left->navigate(localBase),"visit local");
    const auto beforeOpen=recentTargets::list();
    auto previousOpen=systemOpen;
    left->selectNames({"plain"});
    systemOpen=[](QString){return false;};
    doOpen();
    require(recentTargets::list()==beforeOpen,"no failed opens");
    systemOpen=[](QString path){return QFileInfo(path).isFile();};
    doOpen();
    doOpen();
    systemOpen=previousOpen;
    require(recentTargets::list().first()==priorFile && recentTargets::list().count(priorFile)==1,"dedupe");
    recentMenu->aboutToShow();
    auto *firstTarget=recentMenu->actions().at(3)->menu();
    left->selectNames({"beta"});
    firstTarget->actions().first()->trigger();
    require(left->selectedItems()==QStringList{"plain"},"locate file");
    const auto favorites=bookmarkList();
    const auto index=left->history->index;
    firstTarget->actions().last()->trigger();
    require(!recentTargets::list().contains(priorFile),"forget one");
    recentMenu->actions().at(1)->trigger();
    recentMenu->actions().first()->trigger();
    require(!recentTargets::enabled() && recentTargets::list().isEmpty() &&
        index==left->history->index && bookmarkList()==favorites,"independent history");
    right->navigate("/global");
    require(recentTargets::list().isEmpty(),"disabled history");
    recentMenu->actions().first()->trigger();
    for (int i=0;i<35;i++) recentTargets::add("local","/fixture/"+QString::number(i),false);
    require(recentTargets::list().size()==30,"history bound");
    recentTargets::clear();
    right->navigate("/common");
    require(recentTargets::list().first().toStringList()[0]==recentScope(right),"remote identity");
    left->onActivated();
    left->selectNames({"plain"});
    systemOpen=[](QString path){return QFileInfo(path).isFile();};
    doOpen();
    systemOpen=previousOpen;
    right->onActivated();
    qInfo("PASS recent files and folders");
    if (!first) {
      deleteSite("Second");
      require(bookmarkScope(right).isEmpty() && bookmarkList()==QStringList{"/global"},"global only");
      require(saveSite("Second",options),"replace");
      open("Second");
      require(bookmarkList(bookmarkScope(right)).isEmpty(),"no inheritance");
    }
  };
