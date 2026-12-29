  uiCmd["list-names"]=[&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    require(connectWith(o),"name SFTP");
    gShowHidden=true;
    window.show();
    auto key=[](QWidget *target,int code,QString text={}) {
      for (auto type:{QEvent::KeyPress,QEvent::KeyRelease}) {
        QKeyEvent event(type,code,Qt::NoModifier,text);
        QApplication::sendEvent(target,&event);
      }
    };
    for (auto *pane:{left,right}) {
      const auto base=root+(pane==left?"/left/":"/right/");
      require(pane->navigate(pane==left?root+"/left":"/"),"fixture");
      pane->refresh();
      auto *view=pane->view();
      auto check=[&](QString name,QString selection,QString result={},bool menu=false,bool all=false) {
        window.activateWindow();
        view->setFocus();
        pane->onActivated();
        pane->selectNames({name});
        QApplication::processEvents();
        require(pane->selectedItems()==QStringList{name},"selected");
        bool seen=false;
        QTimer timer;
        QObject::connect(&timer,&QTimer::timeout,[&] {
          auto *d=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
          if (!d) return;
          auto *edit=d->findChild<QLineEdit*>();
          if (!edit || !edit->hasFocus()) return;
          timer.stop();
          seen=true;
          require(edit->text()==name && edit->selectedText()==selection,"initial selection");
          if (all) edit->selectAll();
          key(edit,Qt::Key_F,"Film");
          require(edit->text()==(result.isEmpty()?"Film"+name.mid(selection.size()):result),"replacement");
          key(edit,result.isEmpty()?Qt::Key_Escape:Qt::Key_Return);
        });
        timer.start(15);
        if (menu) {
          QTimer::singleShot(0,&window,[&] {
            auto *popup=qobject_cast<QMenu*>(QApplication::activePopupWidget());
            require(popup,"context menu");
            for (auto *action:popup->actions()) if (action->text().contains("F2")) {
              popup->close();
              action->trigger();
              return;
            }
            require(false,"rename action");
          });
          view->customContextMenuRequested(view->visualRect(view->currentIndex()).center());
        } else key(view,Qt::Key_F2);
        require(seen,"rename dialog");
        require(QFileInfo::exists(base+(result.isEmpty()?name:result)) &&
                QFileInfo::exists(base+name)==result.isEmpty(),"disk result");
      };
      check("vector-transporter-h1080p.mkv","vector-transporter-h1080p");
      check("vector-transporter-h1080p.mkv","vector-transporter-h1080p","Film.mkv",true);
      check("archiv.tar.gz","archiv.tar");
      check(".env.local",".env");
      for (auto name:{"README",".gitignore","Name.","Fotos.2026"}) check(name,name);
      check("Film.mkv","Film","Film",false,true);
      qInfo()<<"PASS rename selection, typing, cancel, context and F2"<<pane->isRemote();
    }
  };
