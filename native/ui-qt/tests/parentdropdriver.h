  uiCmd["parent-drop"]=[&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=engine::Protocol::Sftp;

    window.resize(1250,1000);
    QApplication::processEvents();
    const auto local=qEnvironmentVariable("SYNC_ROOT")+"/local";
    auto drop=[&](FilePanel *src,FilePanel *dst,QStringList names,bool move,bool cancel=false,bool reject=false,
                  QString folder={},QString change={}) {
      auto *view=src->view();
      auto *port=view->viewport();
      auto *target=dst->view();
      auto *area=target->viewport();
      const auto from=src->path(),to=dst->path();
      auto dest=change=="blank" || folder=="conflict" ? to : folder.isEmpty()?QFileInfo(to).path():QDir(to).filePath(folder);
      int row=0;
      if (!folder.isEmpty()) {
        while (row<int(dst->entries().size()) && u8(dst->entries()[row].name)!=folder) ++row;
        require(row<int(dst->entries().size()),"visible target");
      }
      src->selectNames(names);
      view->scrollTo(view->currentIndex());
      target->scrollTo(target->model()->index(row,0));
      const bool blank=change=="blank";
      const int y=blank?area->height()-3:target->rowViewportPosition(row)+5;
      if (blank) require(target->rowAt(y)<0,"empty space");
      require(y>=0 && y<area->height(),"in viewport");
      qInfo()<<"drop"<<names<<folder<<move<<change;
      if (to!="/") require(!dst->entries().empty() && dst->entries().front().isParent,"parent row");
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
        QList<int> points{2,area->width()/2,area->width()-2};
        if (folder=="conflict") {
          QDragMoveEvent subfolder(QPoint(5,target->rowViewportPosition(1)+4),actions,&mime,Qt::LeftButton,flags);
          QApplication::sendEvent(area,&subfolder);
          require(subfolder.isAccepted(),"folder before file");
          for (int col=0;col<target->model()->columnCount();++col) {
            const int x=target->columnViewportPosition(col)+2;
            if (!target->isColumnHidden(col) && x>=0 && x<area->width()) points<<x;
          }
        }
        if (blank || folder=="conflict") {
          for (bool shift:{false,true,false}) {
            QDragMoveEvent toggle(QPoint(4,y),actions,&mime,Qt::LeftButton,shift?Qt::ShiftModifier:Qt::NoModifier);
            QApplication::sendEvent(area,&toggle);
            require(toggle.isAccepted() && toggle.dropAction()==(shift?Qt::MoveAction:Qt::CopyAction),"Shift toggle");
            require(QToolTip::text().contains(shift?"Move":"Copy") && QToolTip::text().contains(dest),"preview");
          }
          QDragMoveEvent denied(QPoint(4,y),Qt::CopyAction,&mime,Qt::LeftButton,Qt::ShiftModifier);
          QApplication::sendEvent(area,&denied);
          require(!denied.isAccepted(),"unsupported move");
        }
        for (int x:points) {
          QDragMoveEvent over(QPoint(x,y),actions,&mime,Qt::LeftButton,flags);
          QApplication::sendEvent(area,&over);
          if (reject) { require(!over.isAccepted(),"invalid target"); continue; }
          require(over.isAccepted() && over.dropAction()==expected,"full parent width");
        }
        if (change.startsWith("hover")) {
          const auto wait=[&](int ms) {uiCmd.at("wait")({QString::number(ms)});};
          auto point=[&](QString child){
            int n=0;
            while (n<int(dst->entries().size()) && u8(dst->entries()[n].name)!=child) ++n;
            require(n<int(dst->entries().size()),"hover child");
            QDragMoveEvent over(QPoint(4,target->rowViewportPosition(n)+4),actions,&mime,Qt::LeftButton,flags);
            QApplication::sendEvent(area,&over);
            require(over.isAccepted() && over.dropAction()==expected,"hover action");
          };
          wait(480);
          require(!dst->contains("Deep"),"not before threshold");
          point("Other");
          wait(300);
          require(dst->contains("Inbox"),"new target gets full delay");
          point("Inbox");
          wait(820);
          if (change=="hoverOff" || change=="hoverLate") {
            require(dst->contains("Inbox"),"disabled or stale listing");
            return;
          }
          require(dst->contains("Deep") && nextJob==prior,"first level without submission");
          point("Deep");
          wait(820);
          require(dst->contains("marker") && nextJob==prior,"second level without submission");
          if (change=="hoverEsc") return;
          dest+="/Deep";
        }
        if (change=="refresh") dst->refresh();
        if (change=="sort") dst->changeSort(0,true);
        QDropEvent release(QPointF(area->width()-2,y),actions,&mime,Qt::LeftButton,flags);
        QApplication::sendEvent(area,&release);
        if (reject || change=="sort" || change=="refresh") { require(!release.isAccepted(),"reject drop"); return; }
        require(release.isAccepted() && release.dropAction()==expected,"parent action");
      };
      const auto end=start+QPoint(42,0);
      QMouseEvent drag(QEvent::MouseMove,QPointF(end),QPointF(port->mapToGlobal(end)),
                       Qt::NoButton,Qt::LeftButton,Qt::NoModifier);
      QApplication::sendEvent(port,&drag);
      src->testDrag={};
      require(dragged,"drag started");
      if (change.startsWith("hover") && change!="hover") {
        require(dst->contains("Inbox") && src->path()==from && nextJob==prior,"restore after drag ended");
        return;
      }
      QTimer reply;
      QObject::connect(&reply,&QTimer::timeout,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!d) return;
        if (d->objectName()=="overwrite") { d->findChild<QPushButton*>("skipButton")->click(); return; }
        if (!d->findChild<QComboBox*>("transferPreset")) return;
        require(d->findChild<QLineEdit*>()->text()==dest && d->windowTitle()==(move?"Move":"Copy"),"target");
        confirmed=true;
        if (change=="navigate") require(dst->navigate(QFileInfo(to).path()),"switch target");
        if (change=="remove") require(QDir().rmdir(dest),"removed during confirmation");
        if (cancel) d->reject(); else d->accept();
      });
      reply.start(10);
      QApplication::processEvents();
      if (reject || change=="sort" || change=="refresh") { require(!confirmed && prior==nextJob,"no transfer"); return; }
      require(confirmed && (!cancel || prior==nextJob),"confirmation");
      uiCmd.at("waitidle")({});
      if (change=="navigate") require(dst->navigate(to),"return");
      require(src->path()==from && dst->path()==to,"unchanged paths");
      if (blank) {
        require(nextJob>prior,"normal list transfer");
        return;
      }
      if (change=="remove" || change=="navigate") {
        require(prior==nextJob && src->contains(names.first()),"no fallback after removal");
        return;
      }
      if (!cancel && !names.contains("conflict"))
        for (const auto &name:names) require(src->contains(name)!=move,"source refresh");
    };
    auto across=[&](QString first,QString second) {
      require(left->navigate(first) && right->navigate(second),"opposing folders");
      for (auto *src:{left,right}) {
        auto *dst=src==left ? right : left;
        dst->changeSort(0,false);
        require(dst->setFilter("* | excluded"),"target filter");
        drop(src,dst,{"cancel"},true,true,false,"Inbox");
        drop(src,dst,{"cancel"},true,false,false,"Inbox","refresh");
        drop(src,dst,{"cancel"},true,false,false,"Inbox","navigate");
        drop(src,dst,{"cancel"},false,true,false,"conflict");
        drop(src,dst,{"cancel"},false,false,false,"conflict","refresh");
        drop(src,dst,{"conflict"},false,false,false,"conflict");
        const auto id=QFileInfo(src->path()).fileName();
        drop(src,dst,{"cancel"},true,true,false,"conflict");
        drop(src,dst,{"conflict"},true,false,false,"conflict");
        drop(src,dst,{"shift"+id},true,false,false,"conflict");
        drop(src,dst,{"folder"+id,"extra"+id},true,false,false,{},"blank");
        drop(src,dst,{"one"+id},false,false,false,"conflict");
        drop(src,dst,{"tree"+id,"many"+id},false,false,false,"conflict");
        drop(src,dst,{"single"},false,false,false,"Inbox");
        drop(src,dst,{"bundle","mixed"},false,false,false,"Inbox");
        drop(src,dst,{"file","sent"},true,false,false,"Inbox");
        drop(src,dst,{"conflict"},true,false,false,"Inbox");
        dst->setFilter({});
      }
      QSettings().setValue("drag/openFolders",false);
      drop(left,right,{"cancel"},false,false,false,"Inbox","hoverOff");
      QSettings().setValue("drag/openFolders",true);
      drop(left,left,{"hover1","hover2"},false,false,false,"Inbox","hoverEsc");
      if (right->isRemote()) {
        right->testHoverRead=[&] {
          QDragLeaveEvent leave;
          QApplication::sendEvent(right->view()->viewport(),&leave);
        };
        drop(left,right,{"cancel"},false,false,false,"Inbox","hoverLate");
        right->testHoverRead={};
      }
      drop(left,left,{"hover1","hover2"},false,false,false,"Inbox","hover");
      drop(left,right,{"hover1","hover2"},true,false,false,"Inbox","hover");
      qInfo()<<"PASS timed folder drop, restore, two levels and multiple items";
      drop(left,right,{"blank"},false,false,false,{},"blank");
      qInfo()<<"PASS both directions"<<right->isRemote();
    };
    across(local+"/A",local+"/B");
    require(connectWith(o),"test connection");
    across(local+"/C","/D");
    require(left->navigate(local+"/child") && right->navigate("/child"),"test paths");
    for (auto *pane:{left,right}) {
      pane->changeSort(0,false);
      require(pane->setFilter("* | excluded"),"filter");
      drop(pane,pane,{"cancel"},true,true,false,"Inbox");
      drop(pane,pane,{"Inbox","cancel"},true,false,true,"Inbox");
      drop(pane,pane,{"cancel"},true,false,true,"copy");
      drop(pane,pane,{"cancel"},true,false,false,"Inbox","sort");
      drop(pane,pane,{"single"},false,false,false,"Inbox");
      drop(pane,pane,{"bundle","mixed"},false,false,false,"Inbox");
      drop(pane,pane,{"sent","file"},true,false,false,"Inbox");
      if (pane==left) {
        drop(pane,pane,{"conflict"},true,false,false,"Inbox");
        drop(pane,pane,{"cancel"},true,false,false,"Gone","remove");
      }
      pane->setFilter({});
      drop(pane,pane,{"cancel"},true,true);
      drop(pane,pane,{"copy","folder"},false);
      drop(pane,pane,{"move","moved"},true);
    }
    drop(left,left,{"alias"},true,false,true);
    drop(left,left,{"conflict"},true);
    drop(left,right,{"cross"},false);
    require(right->navigate("/"),"root");
    drop(right,right,{"copy"},false,false,true);
    for (int i=0;i<int(left->entries().size());++i) if (left->entries()[i].name=="Inbox") {
      left->view()->doubleClicked(left->view()->model()->index(i,0));
      break;
    }
    require(left->path()==local+"/child/Inbox" && left->navigate(local+"/child"),"open folder");
    left->view()->selectionModel()->select(left->view()->model()->index(0,0),
        QItemSelectionModel::ClearAndSelect|QItemSelectionModel::Rows);
    require(left->selectedItems().isEmpty(),"parent is never a source");
    left->view()->doubleClicked(left->view()->model()->index(0,0));
    require(left->path()==local,"double click");
    qInfo()<<"PASS parent drop navigation and confirmations";
  };
