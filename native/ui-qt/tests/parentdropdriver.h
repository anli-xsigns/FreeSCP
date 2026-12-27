  uiCmd["parent-drop"]=[&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=engine::Protocol::Sftp;
    require(connectWith(o),"test connection");
    const auto local=qEnvironmentVariable("SYNC_ROOT")+"/local";
    auto drop=[&](FilePanel *src,FilePanel *dst,QStringList names,bool move,bool cancel=false,bool reject=false) {
      auto *view=src->view();
      auto *port=view->viewport();
      auto *target=dst->view();
      auto *area=target->viewport();
      const auto from=src->path(),to=dst->path();
      const auto parent=QFileInfo(to).path();
      qInfo()<<"parent"<<names<<to<<move;
      if (to!="/") require(!dst->entries().empty() && dst->entries().front().isParent,"parent row");
      src->selectNames(names);
      const auto start=view->visualRect(view->currentIndex()).center();
      QMouseEvent press(QEvent::MouseButtonPress,QPointF(start),QPointF(port->mapToGlobal(start)),
                        Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
      QApplication::sendEvent(port,&press);
      const auto prior=nextJob;
      bool confirmed=false,dragged=false;
      src->testDrag=[&] {
        dragged=true;
        QMimeData mime;
        mime.setData("application/x-winscp-files","1");
        const auto actions=Qt::CopyAction|Qt::MoveAction;
        const auto flags=move?Qt::ShiftModifier:Qt::NoModifier;
        const auto expected=move?Qt::MoveAction:Qt::CopyAction;
        QDragEnterEvent enter(QPoint(5,target->rowHeight(0)+4),actions,&mime,Qt::LeftButton,flags);
        QApplication::sendEvent(area,&enter);
        require(enter.isAccepted(),"track list entry");
        for (int x:{2,area->width()/2,area->width()-2}) {
          QDragMoveEvent over(QPoint(x,5),actions,&mime,Qt::LeftButton,flags);
          QApplication::sendEvent(area,&over);
          if (reject) { require(!over.isAccepted(),"invalid target"); continue; }
          require(over.isAccepted() && over.dropAction()==expected,"full parent width");
        }
        QDropEvent release(QPointF(area->width()-2,5),actions,&mime,Qt::LeftButton,flags);
        QApplication::sendEvent(area,&release);
        if (reject) { require(!release.isAccepted(),"reject drop"); return; }
        require(release.isAccepted() && release.dropAction()==expected,"parent action");
      };
      const auto end=start+QPoint(42,0);
      QMouseEvent drag(QEvent::MouseMove,QPointF(end),QPointF(port->mapToGlobal(end)),
                       Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
      QApplication::sendEvent(port,&drag);
      src->testDrag={};
      require(dragged,"drag started");
      QTimer reply;
      QObject::connect(&reply,&QTimer::timeout,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!d) return;
        if (d->objectName()=="overwrite") { d->findChild<QPushButton*>("skipButton")->click(); return; }
        if (!d->findChild<QComboBox*>("transferPreset")) return;
        require(d->findChild<QLineEdit*>()->text()==parent && d->windowTitle()==(move?"Move":"Copy"),"target");
        confirmed=true;
        if (cancel) d->reject(); else d->accept();
      });
      reply.start(10);
      QApplication::processEvents();
      if (reject) { require(!confirmed && prior==nextJob,"no transfer"); return; }
      require(confirmed && (!cancel || prior==nextJob),"confirmation");
      uiCmd.at("waitidle")({});
      require(src->path()==from && dst->path()==to,"unchanged paths");
      if (src==dst && !cancel && !names.contains("conflict"))
        for (const auto &name:names) require(src->contains(name)!=move,"source refresh");
    };
    require(left->navigate(local+"/child") && right->navigate("/child"),"test paths");
    for (auto *pane:{left,right}) {
      drop(pane,pane,{"cancel"},true,true);
      drop(pane,pane,{"copy","folder"},false);
      drop(pane,pane,{"move","moved"},true);
    }
    drop(left,left,{"alias"},true,false,true);
    drop(left,left,{"conflict"},true);
    drop(left,right,{"cross"},false);
    require(right->navigate("/"),"root");
    drop(right,right,{"copy"},false,false,true);
    left->view()->selectionModel()->select(left->view()->model()->index(0,0),
        QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
    require(left->selectedItems().isEmpty(),"parent is never a source");
    left->view()->doubleClicked(left->view()->model()->index(0,0));
    require(left->path()==local,"double click");
    qInfo()<<"PASS parent drop navigation and confirmations";
  };
