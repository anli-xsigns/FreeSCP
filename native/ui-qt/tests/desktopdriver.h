  uiCmd["desktop-test"] = [&](const QStringList &) {
    if (QApplication::platformName()!="offscreen") return;
    QEventLoop loop;
    QTimer check;
    int previews=0;
    const auto before=nextJob;
    const auto base=QDir::homePath()+"/Test ä # % &";
    bool folder=false,denied=false;
    QObject::connect(&check,&QTimer::timeout,&loop,[&]{
      if (left->path()==base) folder=true;
      if (auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
        if (box->windowTitle()!=finderUpload::uploadTitle() ||
            box->text().count(base+"/α")!=1 || box->text().count(base+"/-b")!=1)
          qFatal("Unexpected preview");
        ++previews;
        box->reject();
      }
      if (window.statusBar()->currentMessage().contains("permissions") && !denied) {
        denied=true;
        QTimer::singleShot(500,&loop,&QEventLoop::quit);
      }
    });
    check.start(40);
    QTimer::singleShot(12000,&loop,&QEventLoop::quit);
    loop.exec();
    if (previews!=1 || !folder || !denied || nextJob!=before || !inbox.pending.isEmpty())
      qFatal("desktop previews=%d folder=%d denied=%d",previews,folder,denied);
    qInfo("PASS desktop handoff");
  };
