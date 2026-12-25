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
