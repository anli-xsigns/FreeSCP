  uiCmd["appearance-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto stage = args.first();
    const int tabs = tabBar->count();
    QString refusal;
    std::unique_ptr<EditorWindow> editor(EditorWindow::create(&window,"first","text",&refusal));
    auto *edit = editor->findChild<QPlainTextEdit*>();
    edit->appendPlainText("draft");
    auto choose = [&](Appearance::Mode mode, bool accept = true) {
      QTimer::singleShot(0, &window, [&] {
        auto *dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(dialog != nullptr, "preferences");
        auto *combo = dialog->findChild<QComboBox*>("appearance");
        require(combo && combo->currentIndex() == appearance.mode(), "current mode");
        combo->setCurrentIndex(mode);
        if (accept) dialog->accept(); else dialog->reject();
      });
      showPreferences();
    };
    auto capture = [&](QWidget *widget, QString name) {
      const auto image = widget->grab().toImage();
      require(image.width() > 100 && image.height() > 100 &&
              image.save(qEnvironmentVariable("SYNC_ROOT") + "/" + stage + "-" + name + ".png"), "capture");
      int low = 255, high = 0;
      for (int y=0; y<image.height(); y+=3)
        for (int x=0; x<image.width(); x+=3) {
          int gray = qGray(image.pixel(x,y));
          low = qMin(gray,low);
          high = qMax(gray,high);
        }
      require(high-low > 100, "image contrast");
    };
    auto check = [&](bool dark) {
      QApplication::processEvents();
      for (QWidget *w : QList<QWidget*>{&window, left, right, queueView, edit}) {
        const auto p = w->palette();
        require((p.base().color().lightness()<128) == dark, "background");
        require(qAbs(p.base().color().lightness()-p.text().color().lightness())>130, "text");
        require(qAbs(p.highlight().color().lightness()-p.highlightedText().color().lightness())>100, "selection");
      }
      require(tabBar->count()==tabs && editor->isModified() && editor->text().contains("draft"), "preserve state");
    };
    auto simulate = [](bool dark) {
      QPalette p(dark ? Qt::black : Qt::white);
      p.setColor(QPalette::Base, dark ? Qt::black : Qt::white);
      p.setColor(QPalette::Text, dark ? Qt::white : Qt::black);
      QApplication::setPalette(p);
    };
    if (stage=="system") {
      require(appearance.mode()==Appearance::System, "default");
      choose(Appearance::Dark,false);
      require(!QSettings().contains("prefs/appearance"), "cancel");
      simulate(true); check(true);
      simulate(false); check(false);
      capture(&window,"main");
      choose(Appearance::Dark); check(true);
    } else {
      const bool dark = stage=="dark";
      require(appearance.mode()==(dark ? Appearance::Dark : Appearance::Light), "restart");
      check(dark);
      simulate(!dark); check(dark);
      capture(&window,"main");
      capture(editor.get(),"editor");
      QTimer::singleShot(0,&window,[&] {
        auto *dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(dialog && (dialog->palette().base().color().lightness()<128)==dark,"login");
        capture(dialog,"login");
        dialog->reject();
      });
      showLoginDialog(&window);
      choose(dark ? Appearance::Light : Appearance::System);
      if (!dark) { simulate(true); check(true); }
    }
    qInfo() << "PASS appearance" << stage;
  };

  uiCmd["styles-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const bool initial=args.first()=="initial";
    const QStringList keys{"editor","lists","log","queue"};
    auto change=[&](bool reset,bool accept) {
      QTimer::singleShot(0,&window,[&] {
        auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(dialog!=nullptr,"preferences");
        if (reset) dialog->findChild<QPushButton*>("listsReset")->click();
        else for (int i=0;i<keys.size();++i) {
          auto key=keys[i];
          dialog->findChild<QSpinBox*>(key+"Size")->setValue(18+i);
          auto setColor=[&](QString role,QColor color) {
            QTimer::singleShot(0,dialog,[color] {
              auto *picker=qobject_cast<QColorDialog*>(QApplication::activeModalWidget());
              syncTest::require(picker!=nullptr,"color dialog");
              picker->setCurrentColor(color);
              picker->accept();
            });
            dialog->findChild<QPushButton*>(key+role)->click();
          };
          setColor("Text",QColor("#fefded"));
          setColor("Background",QColor("#151820"));
          auto *sample=dialog->findChild<QLabel*>(key+"Sample");
          require(sample->hasSelectedText() && sample->font().pointSize()==18+i,"preview");
        }
        if (accept) dialog->accept(); else dialog->reject();
      });
      showPreferences();
    };
    editorfont::Style invalid("lists",QApplication::font());
    invalid.text=invalid.background=Qt::red;
    require(!invalid.valid(),"low contrast");
    if (initial) {
      change(false,false);
      require(!QSettings().contains("lists/size"),"cancel");
      change(false,true);
    }
    QString refusal;
    std::unique_ptr<EditorWindow> editor(EditorWindow::create(&window,"test.cpp","int a;",&refusal));
    auto *edit=editor->findChild<QPlainTextEdit*>();
    for (auto mode : {Appearance::Dark,Appearance::Light}) {
      appearance.save(mode);
      int i=0;
      for (auto *widget : QList<QWidget*>{edit,left->view(),logView,queueView}) {
        require(widget->font().pointSize()==18+i++,"area font");
        require(widget->palette().text().color()==QColor("#fefded") &&
                widget->palette().base().color()==QColor("#151820"),"area colors");
      }
      for (auto *table : QList<QTableView*>{left->view(),right->view(),queueView})
        require(table->verticalHeader()->defaultSectionSize()>=table->fontMetrics().height(),"height");
    }
    if (!initial) {
      editor->findChild<QAction*>("larger")->trigger();
      change(true,true);
      require(!QSettings().contains("lists/size") && !QSettings().contains("lists/text") &&
              edit->font().pointSize()==19 && logView->font().pointSize()==20,"independent reset and zoom");
    }
    qInfo()<<"PASS area fonts, colors, rows and reset"<<initial;
  };
