  uiCmd["quicklook-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    require(QFile::exists(root+"/.sync-test"),"isolated fixture");
    activateQuickLookFixture();
    window.showNormal();
    window.raise();
    window.activateWindow();
    auto wait = [&](auto done) {
      QElapsedTimer t;
      t.start();
      while (!done()) {
        require(t.elapsed()<15000,"Quick Look timeout");
        QApplication::processEvents(QEventLoop::AllEvents,40);
        std::this_thread::sleep_for(std::chrono::milliseconds(15));
      }
    };
    auto key = [&](int k) {
      auto widget = QApplication::focusWidget();
      require(widget!=nullptr,"keyboard focus");
      auto text = k==Qt::Key_Space ? QString(" ") : QString();
      QKeyEvent press(QEvent::KeyPress,k,Qt::NoModifier,text);
      QApplication::sendEvent(widget,&press);
      QKeyEvent release(QEvent::KeyRelease,k,Qt::NoModifier,text);
      QApplication::sendEvent(widget,&release);
    };
    auto visible = [&](int expected) {
      wait([&]{ return quickLook.windowNumber()>0; });
      int got=-1;
      QElapsedTimer t;
      t.start();
      while (got!=expected && t.elapsed()<12000) {
        bool done=false;
        captureQuickLook(quickLook.windowNumber(),[&](int color){ got=color; done=true; });
        wait([&]{ return done; });
        if (got!=expected) std::this_thread::sleep_for(std::chrono::milliseconds(120));
      }
      qInfo() << "visible motif" << got << expected;
      require(got==expected,"visible Quick Look content");
      if (QApplication::applicationState()!=Qt::ApplicationActive) activateQuickLookFixture();
      wait([&]{ return QApplication::applicationState()==Qt::ApplicationActive; });
      require(active->view()->hasFocus(),"list focus");
    };
    auto focus = [&](FilePanel *pane,QString name) {
      activateQuickLookFixture();
      window.activateWindow();
      pane->onActivated();
      pane->selectNames({name});
      pane->view()->setFocus();
      wait([&]{ return pane->view()->hasFocus(); });
    };
    auto closed = [&](QString name) {
      require(!quickLook.windowNumber() && !quickSource && active->selectedFiles()==QStringList{name},"close and selection");
    };
    wait([&]{ return QApplication::applicationState()==Qt::ApplicationActive; });
    left->navigate(root+"/local");
    focus(left,"red.png");
    key(Qt::Key_Space);
    visible(1);
    left->selectNames({"blue.png"});
    visible(2);
    key(Qt::Key_Space);
    closed("blue.png");
    qInfo() << "PASS local image, selection, focus, space";
    left->changeSort(0,true);
    left->selectNames({"red.png","green.png","blue.png"});
    const auto chosen=left->selectedFiles();
    key(Qt::Key_Space);
    visible(2);
    const int panelNumber=quickLook.windowNumber();
    key(Qt::Key_Right);visible(3);
    key(Qt::Key_Right);visible(1);
    key(Qt::Key_Left);visible(3);
    require(panelNumber==quickLook.windowNumber(),"single native window");
    key(Qt::Key_Escape);
    require(!quickActive && left->selectedFiles()==chosen && left->view()->hasFocus(),"keep original selection");
    qInfo()<<"PASS selected images, visible order, backward, forward and focus";
    {
      QLineEdit field(&window);
      QPlainTextEdit editor(&window);
      for (auto w : QList<QWidget*>{&field,&editor}) {
        w->show();
        w->setFocus();
        key(Qt::Key_Space);
      }
      require(field.text()==" " && editor.toPlainText()==" " && !quickActive,"space in editors");
    }
    for (int i : {0,1}) {
      engine::ConnectOptions o;
      o.host="127.0.0.1";
      o.port=qgetenv("TEST_PORTS").split(',').at(i).toInt();
      o.user="test";
      o.password=qgetenv("TEST_PASS").split(',').at(i).toStdString();
      require(connectWith(o),"SFTP");
      right->navigate("/");
      focus(right,"same.pdf");
      key(Qt::Key_Space);
      visible(i ? 3 : 2);
      const auto temp=quickSource->path;
      require(QFile::exists(temp),"temporary file");
      key(Qt::Key_Escape);
      closed("same.pdf");
      require(!QFile::exists(temp),"release file");
    }
    qInfo() << "PASS remote PDF same name across servers, Escape, cleanup";
    right->changeSort(0,true);
    focus(right,"a.pdf");
    right->selectNames({"never.pdf","c.pdf","b.pdf","a.pdf"});
    const auto chosenRemote=right->selectedFiles();
    require(QFile::remove(root+"/1/right/b.pdf"),"simulate missing file");
    key(Qt::Key_Space);visible(1);
    auto first=quickSource->path;
    key(Qt::Key_Right);
    wait([&]{return quickIndex==1 && !quickSource && !quickLoading;});
    require(quickActive && !QFile::exists(first),"missing page still navigable");
    key(Qt::Key_Right);visible(2);
    key(Qt::Key_Left);key(Qt::Key_Left);visible(1);
    first=quickSource->path;
    key(Qt::Key_Escape);
    require(!QFile::exists(first) && right->selectedFiles()==chosenRemote && right->view()->hasFocus(),"remote cleanup");
    qInfo()<<"PASS remote multiple PDFs, missing file and rapid navigation";
    focus(right,"large.txt");
    right->selectNames({"large.txt","same.pdf"});
    QTimer step;
    bool advanced=false;
    QObject::connect(&step,&QTimer::timeout,&window,[&] {
      if (auto *progress=qobject_cast<QProgressDialog*>(QApplication::activeModalWidget())) {
        step.stop();
        advanced=true;
        QKeyEvent next(QEvent::KeyPress,Qt::Key_Right,Qt::NoModifier);
        QApplication::sendEvent(progress,&next);
      }
    });
    step.start(0);
    key(Qt::Key_Space);
    visible(3);
    require(advanced && quickIndex==1 && quickSource && quickSource->path.endsWith("same.pdf"),"ignore stale request");
    key(Qt::Key_Escape);
    qInfo()<<"PASS navigation during SFTP fetch, newer page retained";
    focus(right,"large.txt");
    bool stopped=false;
    QTimer cancel;
    QObject::connect(&cancel,&QTimer::timeout,&window,[&] {
      if (auto p=qobject_cast<QProgressDialog*>(QApplication::activeModalWidget())) {
        stopped=true;
        p->cancel();
      }
    });
    cancel.start(0);
    key(Qt::Key_Space);
    cancel.stop();
    require(stopped && !quickSource && !quickActive,"cancel remote");
    qInfo() << "PASS Quick Look cancel and text focus";
  };
