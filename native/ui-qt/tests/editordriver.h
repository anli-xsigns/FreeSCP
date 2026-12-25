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
