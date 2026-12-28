  // Disposable macOS VM only. The guest driver supplies real mouse and modifier events.
  uiCmd["drag-test"]=[&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto parent=root+"/Target", child=parent+"/Source";
    window.showNormal();
    window.setGeometry(10,60,1040,660);
    window.raise();
    window.activateWindow();
    require(left->navigate(child),"fixture");
    left->selectNames({"sample.txt"});
    const bool folder=args.contains("folder");
    const auto destination=folder ? child+"/Inbox" : parent;
    auto *view=left->view();
    auto *port=view->viewport();
    auto *bar=dynamic_cast<PathCaption*>(left->findChild<QStackedWidget*>())->currentWidget();
    bool confirmed=false;
    QTimer timer;
    QObject::connect(&timer,&QTimer::timeout,&window,[&]{
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      if (!d || !d->findChild<QComboBox*>("transferPreset")) return;
      require(d->findChild<QLineEdit*>()->text()==destination,"resolved target");
      require(d->windowTitle()==(args.contains("move")?"Move":"Copy"),"displayed action");
      confirmed=true;
      d->reject();
    });
    timer.start(20);
    QElapsedTimer elapsed;
    elapsed.start();
    bool ready=false;
    while (!confirmed && elapsed.elapsed()<10000) {
      QApplication::processEvents(QEventLoop::AllEvents,40);
      if (!ready && elapsed.elapsed()>800) {
        auto start=port->mapToGlobal(view->visualRect(view->currentIndex()).center());
        QPoint target;
        for (auto *button:bar->findChildren<QToolButton*>())
          if (button->isVisible() && button->accessibleName()==parent)
            target=bar->mapToGlobal(button->geometry().topLeft()+QPoint(8,8));
        if (args.contains("row")) {
          require(left->entries().front().isParent,"parent entry");
          target=port->mapToGlobal(QPoint(port->width()/2,view->rowHeight(0)/2));
        }
        if (folder) {
          for (int row=0;row<int(left->entries().size());++row)
            if (left->entries()[row].name=="Inbox")
              target=port->mapToGlobal(QPoint(port->width()/2,view->rowViewportPosition(row)+view->rowHeight(row)/2));
        }
        require(!target.isNull(),"parent segment");
        QFile coords(root+"/points");
        require(coords.open(QIODevice::WriteOnly),"points");
        coords.write(QString("%1 %2 %3 %4\n").arg(start.x()).arg(start.y()).arg(target.x()).arg(target.y()).toUtf8());
        ready=true;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    require(confirmed && QFileInfo::exists(child+"/sample.txt") && !QFileInfo::exists(destination+"/sample.txt"),"cancel");
    qInfo()<<"PASS real drag and cancelled dialog"<<args;
  };
