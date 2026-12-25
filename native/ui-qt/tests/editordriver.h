  uiCmd["editor-test"] = [&](const QStringList &) {
    using syncTest::require;
    QString refusal;
    require(!EditorWindow::create(&window,"binary",QByteArray("a\0b",3),&refusal),"binary protected");
    const auto plain=QByteArray::fromHex("c3a90d0a");
    const QMap<QString,QByteArray> formats{
      {"UTF-8",plain},{"UTF-8 with BOM",QByteArray::fromHex("efbbbfc3a90d0a")},
      {"ISO-8859-1",QByteArray::fromHex("e90d0a")},{"UTF-16 LE",QByteArray::fromHex("fffee9000d000a00")},
      {"UTF-16 BE",QByteArray::fromHex("feff00e9000d000a")}};
    for (const auto &name : formats.keys()) {
      auto bytes=formats[name];
      int writes=0;
      std::unique_ptr<EditorWindow> ed(EditorWindow::create(&window,"fixture",bytes,&refusal));
      require(bool(ed),"open");
      ed->onSave=[&](const QByteArray &out){ bytes=out; ++writes; return true; };
      ed->onReload=[&](QByteArray &out,QString*){ out=bytes; return true; };
      auto trigger=[&](QString id) {
        auto action=ed->findChild<QAction*>(id);
        require(action!=nullptr,"encoding action");
        action->trigger();
      };
      trigger("reload-"+name);
      require(!writes && ed->text()=="é\n" && ed->info().contains(name),"decode");
      trigger("convert-"+QString(name=="UTF-8" ? "UTF-16 LE" : "UTF-8"));
      require(!writes && ed->isModified() && ed->text()=="é\n","pending format");
      trigger("convert-"+name);
      require(ed->save() && writes==1 && bytes==formats[name],"exact output");
      ed->setText("€");
      trigger("reload-"+name);
      require(ed->text()=="€" && writes==1,"decline reload");
      if (name=="ISO-8859-1") require(!ed->save() && writes==1 && bytes==formats[name] && ed->text()=="€","loss prevented");
    }
    qInfo() << "PASS all five encodings, binary, reload cancel and loss prevention";
  };

  uiCmd["endings-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o),"SFTP");
    auto root=qEnvironmentVariable("SYNC_ROOT");
    for (auto *pane : {left,right}) {
      pane->onActivated();
      pane->navigate(pane==right ? "/" : root+"/local");
      for (QString name : {"untouched","mixed","windows","unix.txt"}) {
        pane->selectNames({name});
        editFile(true);
        auto ed=lastEditor();
        require(ed && !ed->isModified(),"open");
        if (name!="untouched") {
          auto text=ed->text();
          auto action=ed->findChild<QAction*>(name=="windows" ? "eol-LF" : "eol-CRLF");
          require(action!=nullptr,"line ending menu");
          action->trigger();
          require(ed->isModified() && ed->text()==text,"only format pending");
          if (name=="mixed") {
            auto answer=[&](bool yes) {
              QTimer::singleShot(0,ed,[yes] {
                auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
                require(box && box->text().contains("CR/LF"),"mixed warning");
                box->button(yes ? QMessageBox::Yes : QMessageBox::Cancel)->click();
              });
            };
            answer(false);
            require(!ed->save() && ed->text()==text && ed->isModified() && ed->kind().mixedEol,"cancel normalization");
            answer(true);
          }
          require(ed->save() && !ed->isModified() && ed->text()==text && !ed->kind().mixedEol,"saved");
        }
        ed->close();
      }
    }
    qInfo() << "PASS normalization, mixed cancellation, no implicit save";
  };

  uiCmd["font-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const bool initial=args.first()=="initial";
    auto settings=[&](bool reset,bool accept) {
      QTimer::singleShot(0,&window,[&] {
        auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(dialog!=nullptr,"settings");
        if (reset) dialog->findChild<QPushButton*>("systemFont")->click();
        else {
          dialog->findChild<QSpinBox*>("editorSize")->setValue(17);
          require(dialog->findChild<QLabel*>("editorSample")->font().pointSize()==17,"preview");
        }
        if (accept) dialog->accept(); else dialog->reject();
      });
      showPreferences();
    };
    if (initial) {
      settings(false,false);
      require(!QSettings().contains("editor/size"),"cancel settings");
      settings(false,true);
    }
    QString refusal;
    std::unique_ptr<EditorWindow> a(EditorWindow::create(&window,"first","a\tb",&refusal));
    std::unique_ptr<EditorWindow> b(EditorWindow::create(&window,"second","second",&refusal));
    auto text=a->findChild<QPlainTextEdit*>();
    auto cursor=text->textCursor();
    cursor.select(QTextCursor::Document);
    text->setTextCursor(cursor);
    auto check=[&](int n) {
      require(text->font().pointSize()==n && b->findChild<QPlainTextEdit*>()->font().pointSize()==17,"independent zoom");
      require(text->textCursor().selectedText()=="a\tb" && !a->isModified() && a->text()=="a\tb","selection and text");
      require(text->tabStopDistance()==8*text->fontMetrics().horizontalAdvance(' '),"tabs");
    };
    check(17);
    a->findChild<QAction*>("larger")->trigger(); check(18);
    a->findChild<QAction*>("resetZoom")->trigger(); check(17);
    a->findChild<QAction*>("smaller")->trigger(); check(16);
    if (!initial) {
      QSettings().setValue("editor/family","NonexistentTestFamily");
      require(editorfont::standard().family()==editorfont::system().family(),"fallback");
      settings(true,true);
      require(!QSettings().contains("editor/size"),"reset");
    }
    qInfo() << "PASS font, zoom and persistence" << initial;
  };
