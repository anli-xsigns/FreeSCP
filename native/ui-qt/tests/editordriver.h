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

  uiCmd["syntax-test"] = [&](const QStringList &) {
    using syncTest::require;
    const QMap<QString,QString> examples{
      {"php","echo 'value'; // comment"},{"html","<img src=\"https://invalid/\">"},
      {"css","body { color: #123; }"},{"js","const value = 'a';"},
      {"json","{\"test\":true}"},{"xml","<a id=\"b\"/>"},{"sh","echo 'abc' # comment"}};
    for (auto ext : examples.keys()) {
      QString refusal;
      auto bytes=examples[ext].toUtf8();
      std::unique_ptr<EditorWindow> ed(EditorWindow::create(&window,"fixture."+ext+"  —  /data",bytes,&refusal));
      auto edit=ed->findChild<QPlainTextEdit*>();
      auto list=ed->findChild<QComboBox*>("syntax");
      require(list && list->currentIndex()>0,"suffix mode");
      ed->findChild<QAction*>("larger")->trigger();
      const auto font=edit->font();
      require(ed->findNext(examples[ext].left(2),true,false),"search");
      auto selection=edit->textCursor().selectedText();
      for (bool dark : {true,false}) {
        auto palette=edit->palette();
        palette.setColor(QPalette::Base,dark ? Qt::black : Qt::white);
        edit->setPalette(palette);
        QApplication::processEvents();
        QSet<QRgb> colors;
        for (auto range : edit->document()->firstBlock().layout()->formats()) {
          auto color=range.format.foreground().color();
          require((color.lightness()>128)==dark,"palette");
          colors.insert(color.rgb());
        }
        require(colors.size()>=2,"syntax categories");
      }
      const int index=list->currentIndex();
      list->setCurrentIndex(0);
      require(edit->document()->firstBlock().layout()->formats().isEmpty(),"disabled");
      list->setCurrentIndex(index);
      require(!ed->isModified() && !edit->document()->isUndoAvailable() && edit->font()==font &&
              edit->textCursor().selectedText()==selection && ed->text().toUtf8()==bytes,"presentation only");
    }
    QString refusal;
    std::unique_ptr<EditorWindow> ed(EditorWindow::create(&window,"fixture.unknown","/*\nabc\n*/",&refusal));
    auto list=ed->findChild<QComboBox*>("syntax");
    require(list->currentIndex()==0,"unknown");
    list->setCurrentText("JavaScript");
    auto edit=ed->findChild<QPlainTextEdit*>();
    require(!edit->document()->findBlockByNumber(1).layout()->formats().isEmpty(),"continuation");
    ed->setText("x\nabc\n*/");
    QApplication::processEvents();
    require(edit->document()->findBlockByNumber(1).layout()->formats().isEmpty(),"removed continuation");
    qInfo() << "PASS syntax in seven languages, both palettes, selection, zoom, continuation, no undo";
  };

  uiCmd["lines-test"] = [&](const QStringList &) {
    using syncTest::require;
    QString refusal;
    std::unique_ptr<EditorWindow> ed(EditorWindow::create(&window,"fixture","aa\nbb\ncc",&refusal));
    auto edit=ed->findChild<QPlainTextEdit*>();
    auto gutter=edit->findChild<QWidget*>("lineNumbers");
    auto action=[&](QString name){ ed->findChild<QAction*>(name)->trigger(); };
    auto key=[&](bool out) {
      QKeyEvent event(QEvent::KeyPress,out?Qt::Key_Backtab:Qt::Key_Tab,out?Qt::ShiftModifier:Qt::NoModifier);
      QApplication::sendEvent(edit,&event);
    };
    ed->show();
    edit->selectAll();
    key(false);
    require(ed->text()=="\taa\n\tbb\n\tcc","tabs");
    edit->undo();
    require(!ed->isModified() && ed->text()=="aa\nbb\ncc","one undo");
    action("spaces"); action("indent2");
    edit->selectAll();
    key(false);
    require(ed->text()=="  aa\n  bb\n  cc","spaces");
    key(true);
    require(ed->text()=="aa\nbb\ncc","outdent");
    edit->undo();
    require(ed->text()=="  aa\n  bb\n  cc","undo outdent");
    ed->setText("a{[()]}b\n(");
    auto cursor=edit->textCursor();
    cursor.setPosition(1); edit->setTextCursor(cursor);
    auto marks=edit->extraSelections();
    require(marks.size()==3 && marks.last().cursor.selectionStart()==6,"nested pair");
    ed->goToLine(2);
    require(edit->extraSelections().size()==2 && ed->info().contains("line=2"),"unmatched");
    int before=gutter->width();
    ed->setText(QString("abc\n").repeated(2000)+QString(3000,'x'));
    edit->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    action("larger");
    ed->goToLine(2001);
    QApplication::processEvents();
    require(gutter->width()>before && edit->blockCount()==2001 && ed->info().contains("line=2001"),"wrapped long text");
    require(!gutter->grab().isNull(),"paint gutter");
    action("numbers");
    require(gutter->isHidden(),"hide gutter");
    qInfo() << "PASS navigation, wraps, tabs, spaces, undo, gutter and pairs";
  };
