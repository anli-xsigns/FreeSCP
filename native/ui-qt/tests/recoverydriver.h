#ifdef Q_OS_MACOS
  uiCmd["sidebar-test"]=[&](const QStringList &){
    using syncTest::require;
    require(macServices::sidebarCommand("at.sidebar.Sidebar","n",true,false) &&
      !macServices::sidebarCommand("other","n",true,false) &&
      !macServices::sidebarCommand("at.sidebar.Sidebar","n",false,false) &&
      !macServices::sidebarCommand("at.sidebar.Sidebar","n",true,true),"origin and shortcut");
    auto before=companions.size();
    sidebarStartup.restart();
    sidebarWindow();require(companions.size()==before,"cold");
    sidebarWindow();require(companions.size()==before+1,"warm");
    auto action=window.findChild<QAction*>("dockNewWindow");
    for(auto a:window.actions()) if(a->objectName()=="dockNewWindow") action=a;
    require(action,"Dock action");action->trigger();
    require(companions.size()==before+2,"one more");
    engine::credentialsLocked=true;
    sidebarWindow();require(companions.size()==before+2,"locked");
    engine::credentialsLocked=false;
    auto windows=companions.values();
    auto one=windows.first(),two=windows.last();
    auto home=QDir::homePath();
    auto title=two->windowTitle();
    attachPage(one,{-1,"Sidebar fixture",{},{},{},{}},home,home);
    auto check=[&](Companion *w,QString expected){
      require(w->windowTitle()==expected,"independent title");
      if(QGuiApplication::platformName()=="cocoa")
        require(nativeWindowTitle(w->winId())==expected,"native independent title");
    };
    check(one,"Sidebar fixture — FreeSCP");check(two,title);
    one->pages->setCurrentIndex(0);check(one,title);check(two,title);
    one->showMinimized();require(one->isMinimized() && !two->isMinimized(),"minimize one");
    one->showNormal();require(!one->isMinimized(),"restore");
    require(one->close() && companions.size()==before+1 && two->isVisible(),"close one");
    two->close();
    qInfo()<<"PASS sidebar source, cold and warm routes, Dock menu and lock";
  };
#endif
  uiCmd["structured-test"]=[&](const QStringList &){
    using syncTest::require;
    auto parse=[](QString mode,QString s){return structured::parse(mode,s,"  ",2);};
    auto json=parse("JSON","{\"π\":[9007199254740993,false,\"a\\nb\",null]}");
    require(json.output && json.output->contains("\n  \"π\": [\n    9007199254740993,"),"JSON tokens");
    require(!parse("JSON","{\n  \"a\": }\n").error.isEmpty() && !parse("JSON","1,2").error.isEmpty(),"JSON errors");
    auto xml=parse("XML","<root><name>  Ä &amp; 🐟  </name><empty/></root>");
    require(xml.output && xml.output->contains("\n  <name>  Ä &amp; 🐟  </name>"),"XML values");
    require(!parse("XML","<p> a <b/> b </p>").output && !parse("XML","<p xml:space=\"preserve\">  </p>").output,"XML preserve");
    require(!parse("XML","<!DOCTYPE a SYSTEM 'file:///absent'><a/>").error.isEmpty() &&
            !parse("XML","<a>\n</bad>").error.isEmpty(),"XML errors");
    auto yaml=parse("YAML","title:\n    name: 'Ä' # note\n    bool: true\nbody: |\n  line one\n  line two\n");
    require(yaml.output && *yaml.output=="title:\n  name: 'Ä' # note\n  bool: true\nbody: |\n  line one\n  line two\n","YAML preserved");
    require(!parse("YAML","a: [1,\n 2").error.isEmpty() && !parse("YAML","a: &a foo\nb: *a").output,"YAML limits");
    for(QString mode:{"JSON","XML","YAML"}){
      QString deep=mode=="XML"?QString("<r>").repeated(90)+QString("</r>").repeated(90):QString(90,'[')+QString(90,']');
      require(!parse(mode,deep).error.isEmpty() && !parse(mode,QString(1048577,'x')).error.isEmpty(),"resource limits");
    }
    QString reason;
    std::unique_ptr<EditorWindow> ed(EditorWindow::create(&window,"text.yml","a:\n    b: 42\n",&reason));
    ed->show();
    auto text=ed->findChild<QPlainTextEdit*>();
    require(text->property("syntaxMode")=="YAML","auto language");
    for(bool apply:{false,true}){
      QTimer::singleShot(50,ed.get(),[&]{
        auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(dialog && dialog->objectName()=="changeReview","preview");
        if(apply) dialog->accept();else dialog->reject();
      });
      ed->findChild<QAction*>("structuredFormat")->trigger();
      require(ed->text()==(apply?"a:\n        b: 42\n":"a:\n    b: 42\n"),"confirm only");
    }
    text->undo();require(ed->text()=="a:\n    b: 42\n","undo");
    auto syntax=ed->findChild<QComboBox*>("syntax");syntax->setCurrentIndex(syntax->findData("XML"));
    ed->setText("<a>\n</bad>");
    QTimer::singleShot(30,ed.get(),[&]{
      auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      require(box,"syntax warning");
      for(auto b:box->buttons()) if(box->buttonRole(b)==QMessageBox::ActionRole){b->click();return;}
    });
    ed->findChild<QAction*>("checkSyntax")->trigger();
    require(text->textCursor().blockNumber()==1 && ed->text()=="<a>\n</bad>","jump error");
    qInfo()<<"PASS structured formats, preservation, XML external denial, limits, navigation and undo";
  };
  uiCmd["formatter-test"]=[&](const QStringList &){
    using syncTest::require;
    QString refusal,error;
    std::unique_ptr<EditorWindow> ed(EditorWindow::create(&window,"fixture.js","a hello b\r\n",&refusal));
    ed->show();
    auto text=ed->findChild<QPlainTextEdit*>();
    auto root=qEnvironmentVariable("SYNC_ROOT");
    formatter::Rule r{"*.js",root+"/program $ ; test",{"upper","two words; $x"},true,1};
    formatter::store({r});
    require(formatter::rules().first().args==r.args && !QFileInfo::exists(root+"/marker"),"manual only");
    auto c=text->textCursor();c.setPosition(2);c.setPosition(7,QTextCursor::KeepAnchor);text->setTextCursor(c);
    QTimer::singleShot(30,ed.get(),[&]{
      auto d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto dir=qEnvironmentVariable("DASH_SHOT");
      if(!dir.isEmpty()) for(int w:{550,900}){
        d->resize(w,400);d->grab().save(dir+"/format"+QString::number(w)+".png");
      }
      d->reject();
    });
    ed->findChild<QAction*>("externalFormatter")->trigger();
    QTimer accept;
    QObject::connect(&accept,&QTimer::timeout,ed.get(),[&]{
      auto d=QApplication::activeModalWidget();if(d && d->objectName()=="changeReview") d->findChild<QPushButton*>("applyReview")->click();
    });
    accept.start(20);
    require(formatter::execute(text,r,true,error) && ed->text()=="a HELLO b\n","selection");
    text->undo();require(ed->text()=="a hello b\n","undo");
    require(formatter::execute(text,r,false,error) && ed->text()=="A HELLO B\n" &&
            ed->kind().eol==editorlogic::Eol::CrLf,"document");
    accept.stop();
    for(QString mode:{"fail","invalid","slow","cancel","edit"}){
      r.args[0]=mode;
      if(mode=="cancel") QTimer::singleShot(50,ed.get(),[]{
        for(auto w:QApplication::topLevelWidgets()) if(auto p=qobject_cast<QProgressDialog*>(w)) p->cancel();
      });
      if(mode=="edit") QTimer::singleShot(40,ed.get(),[&]{ed->setText("changed");});
      require(!formatter::execute(text,r,false,error) && (error.isEmpty()==(mode=="cancel")),"error handling");
    }
    r.program=root+"/missing";
    require(!formatter::execute(text,r,false,error) && ed->text()=="changed","stale and missing");
    qInfo()<<"PASS explicit formatter, literal arguments, selection, CRLF, undo, failure, timeout, cancellation and stale edit";
  };
  uiCmd["editorversions-test"]=[&](const QStringList &){
    using syncTest::require;
    qputenv("DRAFT_TEST_KEY",QByteArray(64,'b'));
    QString refusal;
    QByteArray initial="PRIVATE-INITIAL";
    std::unique_ptr<EditorWindow> ed(EditorWindow::create(&window,"hello.txt",initial,&refusal));
    drafts::Record draft;
    draft.path="/same/file";draft.profile="profile";draft.endpoint="server1";draft.site="id1";
    history::Target t{draft.path,draft.profile,draft.site,draft.endpoint},other=t;
    other.endpoint="server2";
    require(!history::enabled() && history::record(t,initial) && t.list().isEmpty(),"off");
    QSettings settings;
    settings.setValue("history/enabled",true);
    history::attach(ed.get(),draft,initial);
    ed->setText("PRIVATE-PENDING");ed->onSave=[](auto){return false;};
    require(!ed->save() && t.list().size()==1,"no failed version");
    ed->onSave=[](auto){return true;};
    require(ed->save() && ed->save() && t.list().size()==2,"dedup");
    require(history::record(other,initial) && other.list().size()==1,"servers");
    drafts::Key key;
    history::Version v;
    auto f=t.list().first();
    require(key.unlock(false,true) && history::read(t,f,key,v) && v.data=="PRIVATE-PENDING","saved version");
    QFile in(f.filePath());
    require(in.open(QIODevice::ReadOnly) && !in.readAll().contains("PRIVATE"),"ciphertext");in.close();
    auto savedRoot=portable::root;
    portable::root=qEnvironmentVariable("SYNC_ROOT")+"/other";
    require(t.list().isEmpty() && !history::read(t,f,key,v),"isolated profile");
    portable::root=savedRoot;
    key.value.fill(0);require(!history::read(t,f,key,v),"wrong key");
    engine::credentialsLocked=true;
    require(!history::record(t,"fail") && !history::erase(t,""),"locked");
    engine::credentialsLocked=false;
    QTimer::singleShot(50,ed.get(),[&]{
      auto dialog=ed->findChild<QDialog*>();
      require(dialog && dialog->findChild<QListWidget*>()->count()==2,"history list");
      auto dir=qEnvironmentVariable("DASH_SHOT");
      if(!dir.isEmpty()) for(int w:{550,900}){
        dialog->resize(w,460);dialog->grab().save(dir+"/history"+QString::number(w)+".png");
      }
      dialog->reject();
    });
    ed->findChild<QAction*>("history")->trigger();
    ed->setText("draft\nkeep\nnew");
    require(history::record(t,"prior\nkeep\nold"),"prior");
    auto preview=[&](int mode){
      QTimer::singleShot(20,ed.get(),[&]{
        auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if(mode==0) dialog->findChild<QComboBox*>("compareTarget")->setCurrentIndex(2);
        QTimer::singleShot(20,dialog,[&]{
          auto review=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto tree=review->findChild<QTreeWidget*>();
          require(tree && review->objectName()=="changeReview","comparison");
          if(mode==0 || mode==1){
            require(bool(review->findChild<QPushButton*>("applyReview"))==bool(mode),"historical readonly");
            review->reject();return;
          }
          require(tree->topLevelItemCount()==2,"two blocks");
          if(mode==2){
            tree->topLevelItem(1)->setCheckState(0,Qt::Unchecked);
            auto dir=qEnvironmentVariable("DASH_SHOT");
            if(!dir.isEmpty()) for(int w:{550,900}){
              review->resize(w,360);review->grab().save(dir+"/preview"+QString::number(w)+".png");
            }
          }
          review->findChild<QPushButton*>("applyReview")->click();
        });
        dialog->findChild<QPushButton*>("compareVersion")->click();
        dialog->reject();
      });
      ed->findChild<QAction*>("history")->trigger();
    };
    preview(0);preview(1);require(ed->text()=="draft\nkeep\nnew","cancel comparison");
    preview(2);require(ed->text()=="prior\nkeep\nnew" && t.list().size()==3,"partial draft");
    ed->findChild<QPlainTextEdit*>()->undo();require(ed->text()=="draft\nkeep\nnew","restore undo");
    preview(3);require(ed->text()=="prior\nkeep\nold","whole version");
    ed->findChild<QPlainTextEdit*>()->undo();
    ed->setText("PRIVATE-PENDING");require(ed->save() && t.list().size()==4,"new version");
    auto bad=t.list().first();QFile broken(bad.filePath());
    require(broken.open(QIODevice::WriteOnly) && broken.write("bad")==3,"damage");broken.close();
    require(key.unlock(false,true) && !history::read(t,bad,key,v) && ed->text()=="PRIVATE-PENDING","unreadable");
    settings.setValue("history/count",2);
    require(history::record(t,"third") && t.list().size()==2,"count");
    require(history::erase(t,t.list().first().fileName()) && t.list().size()==1,"delete one");
    QFile old(t.list().first().filePath());
    require(old.open(QIODevice::ReadWrite) && old.setFileTime(QDateTime::currentDateTimeUtc().addDays(-40),QFile::FileModificationTime),"age");
    old.close();require(history::trim() && t.list().isEmpty(),"expiry");
    settings.setValue("history/MiB",1);
    require(history::record(t,QByteArray(600000,'a')) && history::record(t,QByteArray(600000,'b')) &&
            t.list().size()==1 && other.list().size()==1,"budget");
    require(key.unlock(false,true) && history::read(t,t.list().first(),key,v) && v.data==QByteArray(600000,'b'),"newest kept");
    require(history::erase(t,"") && t.list().isEmpty() && ed->text()=="PRIVATE-PENDING","clear");
    qInfo()<<"PASS editor history, profile and server isolation, lock, failed upload, retention and deletion";
  };
  uiCmd["code-test"]=[&](const QStringList &){
    using syncTest::require;
    for(QString ext:{"js","php","txt"}) {
      QString refusal;
      std::unique_ptr<EditorWindow> ed(EditorWindow::create(&window,"fixture."+ext,"sample",&refusal));
      require(bool(ed),"code editor");
      ed->show();
      auto *text=ed->findChild<QPlainTextEdit*>();
      auto *list=text->findChild<QListWidget*>("completions");
      auto send=[&](int key,QString value={}){
        QKeyEvent press(QEvent::KeyPress,key,Qt::NoModifier,value);
        QApplication::sendEvent(text,&press);
      };
      auto set=[&](QString value){text->setPlainText(value);text->moveCursor(QTextCursor::End);};
      auto run=[&](QString name){auto a=ed->findChild<QAction*>(name);require(a,"editor action");a->trigger();};
      bool code=ext!="txt";
      if(ext=="js") {
        set("{\nold\n}\nkeep\nremoved\nlast");
        ed->onSave=[](const QByteArray &){return true;};require(ed->save(),"baseline");
        text->selectAll();text->insertPlainText("{\nnew\n}\nkeep\nlast\nadded");
        text->moveCursor(QTextCursor::Start);run("foldAll");run("nextChange");
        auto g=text->findChild<QWidget*>("lineNumbers");
        auto count=[&]{return g->property("changeBlocks").toInt();};
        require(count()==3 && text->textCursor().blockNumber()==1 && text->textCursor().block().isVisible(),"change jump");
        run("previewChange");
        auto view=text->findChild<QPlainTextEdit*>("originalLines");
        require(view && view->toPlainText()=="old\n","original lines");view->close();QApplication::processEvents();text->setFocus();
        run("prevChange");require(text->textCursor().blockNumber()==5,"wrap previous");
        text->undo();run("nextChange");require(count()==0,"undo marks");
        text->redo();run("nextChange");require(count()==3,"redo marks");
        ed->onSave=[](const QByteArray &){return false;};
        require(!ed->save() && count()==3,"failed upload retains marks");
        ed->onSave=[](const QByteArray &){return true;};
        require(ed->save() && count()==0,"reset marks");
        run("eol-CRLF");run("nextChange");require(count()==0 && ed->isModified(),"format only");
        run("eol-LF");require(ed->save(),"save format");
      }
      set("\t{");send(Qt::Key_Return,"\r");
      require(text->toPlainText()==(code?"\t{\n\t\t":"\t{\n\t"),"tab newline");
      run("spaces");run("indent2");
      set("  {}");text->moveCursor(QTextCursor::Left);send(Qt::Key_Return,"\r");
      require(text->toPlainText()==(code?"  {\n    \n  }":"  {\n  }"),"space pair");
      QString sample="function sample() {\n  if (ready) {\n    work('}'); // }\n  }\n  /* } */\n}\n// {\n\"{\"\n/* {\n*/\n}\nunfinished {\n";
      set(sample);text->moveCursor(QTextCursor::Start);
      auto visible=[&](int n){return text->document()->findBlockByNumber(n).isVisible();};
      run("foldAll");
      require(visible(1)!=code && visible(6) && visible(7) && visible(9) && visible(12),"fold syntax");
      if(code) {
        require(!ed->isModified(),"clean fold");
        run("fold");require(visible(1) && !visible(2) && visible(4),"nested state");
        run("fold");ed->goToLine(3);require(visible(2),"reveal goto");
        text->moveCursor(QTextCursor::Start);run("foldAll");
        require(ed->findNext("work",true) && visible(2),"reveal find");
        text->moveCursor(QTextCursor::Start);run("foldAll");run("expandAll");
        require(visible(2),"expand");
        auto gutter=text->findChild<QWidget*>("lineNumbers");
        QMouseEvent click(QEvent::MouseButtonPress,QPointF(7,8),QPointF(7,8),Qt::LeftButton,Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(gutter,&click);require(!visible(2),"fold click");
        send(Qt::Key_X,"x");require(visible(2),"invalidate");
        run("foldAll");
        QByteArray saved;
        ed->onSave=[&](const QByteArray &bytes){saved=bytes;return true;};
        require(ed->save() && saved==("x"+sample).toUtf8(),"save full");
        ed->onSave={};
        run("expandAll");
      }
      set("  if (ready) {\n    testAlpha testBeta\n    t");send(Qt::Key_E,"e");
      require(list->isVisible() && list->count()==2,"local identifiers");
      send(Qt::Key_Down);
      auto dir=qEnvironmentVariable("DASH_SHOT");
      if(ext=="js" && !dir.isEmpty()) for(int w:{550,900}){
        ed->resize(w,410);QApplication::processEvents();
        ed->grab().save(dir+"/code"+QString::number(w)+".png");
      }
      send(Qt::Key_Return,"\r");require(text->toPlainText().endsWith("testBeta"),"selected");
      text->undo();require(text->toPlainText().endsWith("te"),"undo completion");
      set(ext=="php"?"e":"a");send(ext=="php"?Qt::Key_C:Qt::Key_S,ext=="php"?"c":"s");
      require(list->isVisible()==code,"language completion");
      auto prior=text->toPlainText();send(Qt::Key_Escape);
      require(!list->isVisible() && prior==text->toPlainText(),"dismiss");
      set("sample sa");send(Qt::Key_M,"m");require(list->isVisible(),"suggest");
      text->hide();text->show();require(!list->isVisible(),"switch clears");
      run("completion");set("sample sa");send(Qt::Key_M,"m");require(!list->isVisible(),"off");
      set("  x");send(Qt::Key_Return,"\r");require(text->toPlainText()=="  x\n  ","independent");
      run("autoIndent");set("  x");send(Qt::Key_Return,"\r");send(Qt::Key_Tab,"\t");
      require(text->toPlainText()=="  x\n  ","manual tab");
      run("autoIndent");run("completion");text->setReadOnly(true);
      send(Qt::Key_Return,"\r");send(Qt::Key_Tab,"\t");require(text->toPlainText()=="  x\n  ","readonly");
    }
  };
  uiCmd["search-docs"]=[&](const QStringList &){
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT"),tree=root+"/tree";
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.user="fixture";o.port=qgetenv("TEST_PORTS").split(',')[0].toInt();
    o.password="fixture";o.localDir=s8(tree);
    require(connectWith(o),"login");
    left->navigate(tree);left->selectNames({"open.txt"});left->onActivated();
    editFile(true);
    auto *ed=editorTabs->current();
    require(ed,"source");
    ed->setText("draft\nhit");
    documentSearch::Review d(&window,editorTabs,tree,"/search",visibleSession(),"Alpha",{},transfer::endpointId(tabSessions[curTab].endpoint));
    configureSearch(d);
    d.show();
    auto *mode=ed->findChild<QCheckBox*>("regex");
    auto *input=ed->findChild<QPlainTextEdit*>();
    require(mode && input,"pattern controls");
    const QString original="Ä1\nB\nä2\nB\n.*";
    ed->setText(original);
    require(ed->findNext(".*",true) && input->textCursor().selectionStart()==10,"literal");
    mode->setChecked(true);
    QString expr="(ä)(\\d)\\nB",value="$2$$$1";
    require(ed->findNext(expr,false) && input->textCursor().selectionStart()==0,"unicode multiline");
    require(ed->findNext(expr,false,true) && input->textCursor().selectionStart()==5,"reverse");
    require(ed->findNext(expr,true) && input->textCursor().selectionStart()==5,"sensitive");
    require(!ed->findNext("([",false) && !ed->replaceAll(expr,"$7",false) && ed->text()==original,"invalid");
    d.mode->setChecked(true);d.needle->setText(expr);d.replacement->setText(value);
    d.backward->setChecked(true);d.search();
    require(d.docs.size()==1 && d.docs.front().hits.size()==2 &&
        d.docs.front().item->child(0)->text(0)=="3" && d.docs.front().hits.first().item->text(3)=="1$Ä","reverse preview");
    d.commit();
    require(ed->text()=="1$Ä\n2$ä\n.*","group expansion");
    input->undo();require(ed->text()==original,"group undo");
    require(ed->replaceAll("(?=B)","!",true)==2,"zero width");input->undo();
    require(ed->text()==original,"single undo");
    d.replacement->setText("$9");d.search();require(!d.apply->isEnabled(),"invalid capture");
    QProgressDialog progress;
    progress.cancel();
    auto stopped=matchPlan::Pattern(".*","",true,true).run(original,1000,progress);
    require(stopped.cancelled && stopped.hits.isEmpty(),"cancel before replace");
    progress.reset();
    QTimer::singleShot(0,&progress,&QProgressDialog::cancel);
    auto interrupted=matchPlan::Pattern("(?=.)","x",true,true).run(QString(2000000,'a'),100000,progress);
    require(interrupted.cancelled && interrupted.hits.isEmpty() && ed->text()==original,"cancel while running");
    d.mode->setChecked(false);d.backward->setChecked(false);mode->setChecked(false);
    ed->setText("draft\nhit");
    qInfo()<<"PASS regex parity, Unicode, groups, dollar, reverse, zero width and undo";
    d.needle->setText("hit");d.replacement->setText("new");d.exclude->setText("*.tmp");
    d.search();
    require(d.docs.size()==1 && d.docs[0].source.editor==ed,"draft once");
    d.jump(d.docs[0].source,d.docs[0].hits[0].offset);
    require(ed->viewportState()["cursor"].toInt()==6,"jump");
    d.scope->setCurrentIndex(1);d.search();
    require(d.docs.size()==6 && d.results->topLevelItemCount()==8,"tree");
    for (auto &doc:d.docs) if (doc.source.path.endsWith("/closed.txt")) {
      require(doc.hits.size()==2 && doc.hits.front().item->text(3)=="new hit","preview");
      doc.hits[1].item->setCheckState(0,Qt::Unchecked);
    }
    for(int width:{720,1040}) {
      d.resize(width,520);QApplication::processEvents();
      d.grab().save(qEnvironmentVariable("DASH_SHOT")+"/search"+QString::number(width)+".png");
    }
    QFile changed(tree+"/change.txt");
    require(changed.open(QIODevice::WriteOnly) && changed.write("later")==5,"change");changed.close();
    require(protectedPaths::save(false,tree+"/locked",true,false),"protection");
    bool approve=false;
    int decisions=0;
    QTimer answer;
    QObject::connect(&answer,&QTimer::timeout,&window,[&]{
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!box || !box->button(QMessageBox::Yes)) return;
      ++decisions;
      box->button(approve?QMessageBox::Yes:QMessageBox::Cancel)->click();
    });
    answer.start(10);d.commit();
    require(decisions==1 && ed->text()=="draft\nhit","decline");
    approve=true;d.commit();
    require(ed->isModified() && ed->text()=="draft\nnew" && d.summary->text().contains("2 skipped"),"partial");
    d.scope->setCurrentIndex(2);approve=false;d.search();
    require(!QFile::exists(root+"/read-started") && d.docs.isEmpty(),"no remote before consent");
    approve=true;d.search();
    require(d.docs.size()==1 && QFile::exists(root+"/read-started"),"approved read");
    d.commit();
    require(d.summary->text().contains("1 changed"),"write");
    answer.stop();d.hide();
    qInfo()<<"PASS search preview, current buffer, partial writes, stale originals, consent";
  };
  uiCmd["edit-tabs"]=[&](const QStringList &){
    using syncTest::require;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    auto open=[&](FilePanel *pane,QString dir){
      require(pane->navigate(dir),"path");
      pane->onActivated();pane->selectNames({"same.txt"});editFile(true);
      return editorTabs->current();
    };
    auto *one=open(left,root+"/first"),*two=open(left,root+"/second");
    require(one && two && one!=two && open(left,root+"/first")==one && editorTabs->count()==2,"one local per path");
    auto *input=one->findChild<QPlainTextEdit*>();
    input->insertPlainText("draft");
    auto cursor=input->textCursor();
    cursor.setPosition(1);cursor.setPosition(4,QTextCursor::KeepAnchor);input->setTextCursor(cursor);
    EditorWindow *remote[2]={};
    for (int i=0;i<2;++i) {
      engine::ConnectOptions o;
      o.host="127.0.0.1";o.user="fixture";o.port=qgetenv("TEST_PORTS").split(',')[i].toInt();
      o.password="fixture";
      require(connectWith(o),"connect");
      remote[i]=open(right,"/");
      require(remote[i] && open(right,"/")==remote[i],"remote duplicate");
    }
    require(editorTabs->count()==4 && remote[0]!=remote[1] && remote[0]->text()=="Alpha" &&
            remote[1]->text()=="Beta","distinct servers");
    auto *strip=editorTabs->findChild<QTabBar*>("primaryDocuments");
    require(strip && strip->tabText(0).startsWith("*") && strip->tabText(2)!=strip->tabText(3),"labels");
    editorTabs->activate(one);
    require(input->textCursor().selectedText()=="raf" && input->document()->isUndoAvailable(),"selection undo");
    input->undo();
    require(one->text()=="first\n","undo first");
    editorTabs->activate(two);
    two->setText("edited\n");
    auto *host=newWindow();
    editorTabs->attach(host,240);
    QApplication::processEvents();
    require(editorTabs->owner()==host && editorTabs->count()==4,"dock");
    auto *text=two->findChild<QPlainTextEdit*>();
    auto key=[&](Qt::Key code,Qt::KeyboardModifiers mods=Qt::NoModifier){
      QKeyEvent press(QEvent::KeyPress,code,mods);
      QApplication::sendEvent(text,&press);
      QKeyEvent release(QEvent::KeyRelease,code,mods);
      QApplication::sendEvent(text,&release);
    };
    text->moveCursor(QTextCursor::Start);key(Qt::Key_Delete);
    require(two->text()=="dited\n","text delete");
    key(Qt::Key_Z,Qt::ControlModifier);
    require(two->text()=="edited\n","text undo");
    key(Qt::Key_S,Qt::ControlModifier);
    require(!two->isModified(),"save once");
    key(Qt::Key_F,Qt::ControlModifier);
    bool search=false;
    for (auto *line:two->findChildren<QLineEdit*>()) if(line->isVisible()) search=true;
    require(search,"find");
    auto *dock=host->findChild<QDockWidget*>("documentDock");
    require(dock,"dock exists");
    host->resizeDocks({dock},{210},Qt::Vertical);
    QApplication::processEvents();
    auto measured=dock->height();
    workspace::Layout rows;
    require(addWindows(rows)==0,"saved companion");
    auto restored=workspace::decode(workspace::encode(rows));
    require(!restored.isEmpty() && restored.last().frame.dockHeight==measured,"workspace dock");
    for(int width:{780,1100}) {
      host->resize(width,650);QApplication::processEvents();
      host->grab().save(qEnvironmentVariable("DASH_SHOT")+"/dock"+QString::number(width)+".png");
    }
    dock->hide();
    require(editorTabs->concealed() && two->text()=="edited\n","hide");
    editorTabs->activate(two);
    editorTabs->attach(&window);
    require(editorTabs->owner()==&window && editorTabs->current()==two,"switch host");
    editorTabs->attach(host);
    require(host->close() && !editorTabs->owner() && editorTabs->current()==two &&
            editorTabs->page(0)==one,"detach on host close");
    qInfo()<<"PASS dock, editor keys, hide, workspace geometry, change host and detach";
    editorTabs->activate(remote[0]);
    remote[0]->setText("changed");require(remote[0]->save(),"save original session");
    remote[1]->setText("retain");
    editorTabs->activate(remote[1]);
    for (int width:{680,1180}) {
      editorTabs->resize(width,410);QApplication::processEvents();
      editorTabs->grab().save(qEnvironmentVariable("DASH_SHOT")+"/tabs"+QString::number(width)+".png");
    }
    strip->moveTab(2,0);
    require(editorTabs->page(0)==remote[0] && editorTabs->current()==remote[1],"tab order");
    QTimer cancel;
    QObject::connect(&cancel,&QTimer::timeout,&window,[]{
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (box && box->button(QMessageBox::Cancel)) box->button(QMessageBox::Cancel)->click();
    });
    cancel.start(10);
    require(!remote[1]->closeForSession() && remote[1]->isModified() && editorTabs->count()==4,"close veto");
    cancel.stop();
    require(two->close() && editorTabs->count()==3 && remote[1]->text()=="retain","close one only");
    auto *second=remote[1]->findChild<QPlainTextEdit*>();
    QString wide,shorter;
    for (int i=1;i<=240;++i) {
      wide+=QString("Long file · %1\n").arg(i);
      if (i<=80) shorter+=QString("Short file · %1\n").arg(i);
    }
    one->setText(wide);remote[1]->setText(shorter);
    editorTabs->activate(one);
    editorTabs->activate(remote[1]);
    editorTabs->moveCurrent();
    editorTabs->activate(one);
    auto *firstScroll=input->verticalScrollBar(),*otherScroll=second->verticalScrollBar();
    for (int docked:{0,1}) {
      if (docked) editorTabs->attach(&window,360);
      QApplication::processEvents();
      require(editorTabs->split() && one->isVisible() && remote[1]->isVisible(),"two sides");
      firstScroll->setValue(0);otherScroll->setValue(0);
      firstScroll->setValue(20);require(!otherScroll->value(),"not linked");
      editorTabs->link(true);firstScroll->setValue(24);
      require(otherScroll->value()==24,"same line");
      firstScroll->setValue(210);
      require(otherScroll->value()==otherScroll->maximum(),"short document limit");
      otherScroll->setValue(8);require(firstScroll->value()==8,"reverse scroll");
      editorTabs->link(false);otherScroll->setValue(13);
      require(firstScroll->value()==8,"unlink");
      editorTabs->activate(remote[1]);
      second->insertPlainText("edit");
      second->undo();
      require(remote[1]->text()==shorter && one->text()==wide,"independent undo");
      editorTabs->grab().save(qEnvironmentVariable("DASH_SHOT")+"/panes"+QString::number(docked)+".png");
    }
    editorTabs->join();
    require(!editorTabs->split() && editorTabs->count()==3 && remote[1]->isModified() && one->isModified(),"join preserves");
    qInfo()<<"PASS split, both hosts, linked and independent scroll, undo and join";
    qInfo()<<"PASS four tabs, identity, undo, selection, active target, cancel";
  };
  uiCmd["screens-test"]=[&](const QStringList &){
    using syncTest::require;
    using namespace displayLayout;
    QRect mainArea(0,24,1440,850),secondary(-1920,25,1920,1040),saved(-1650,90,1150,650);
    require(choose(saved,{mainArea,secondary},mainArea)==secondary &&
            fit(saved,secondary,{4,28,4,4})==saved,"negative monitor");
    auto fallback=choose(saved,{mainArea},mainArea);
    require(mainArea.contains(fit(saved,fallback,{4,28,4,4}).marginsAdded({4,28,4,4})),"unplug");
    workspace::Tab row{"","Window","","/","/",true,false,true};
    row.frame.bounds=saved;row.frame.number=0;
    auto bytes=workspace::encode({row});
    QSettings().setValue("workspaces/Screens",bytes);
    auto *w=newWindow();
    auto *p=w->current();
    auto root=qEnvironmentVariable("SYNC_ROOT");
    p->local->navigate(root);p->local->selectNames({"sample.txt"});
    QString problem;
    auto *ed=EditorWindow::create(w,"example","contents",&problem);
    require(ed,"editor");
    ed->show();QApplication::processEvents();
    auto viewport=ed->viewportState();
    require(viewport.value("logicalRect").toRect().isValid(),"editor logical geometry");
    for (auto area:{secondary,mainArea,QRect(0,0,800,540),secondary}) {
      constrain(w,saved,area);
      constrain(ed,saved,area);
      require(area.contains(w->frameGeometry()) && area.contains(ed->frameGeometry()),"visible frames");
      require(w->current()==p && p->local->selected(true).contains("sample.txt"),"selection");
    }
    require(w->geometry()==saved && QSettings().value("workspaces/Screens").toByteArray()==bytes,"restore without overwrite");
    QDialog dialog(w);
    auto *form=new QVBoxLayout(&dialog);
    form->addWidget(new QLabel("FreeSCP"));
    auto *actions=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    form->addWidget(actions);
    dialog.show();QApplication::processEvents();
    require(dialog.rect().contains(actions->geometry()) &&
      !actions->button(QDialogButtonBox::Ok)->geometry().intersects(actions->button(QDialogButtonBox::Cancel)->geometry()),"dialog actions");
    auto *screen=QGuiApplication::primaryScreen();
    qInfo()<<"PASS screen"<<screen->geometry()<<screen->devicePixelRatio()<<"negative, disconnect, reconnect, editor, selection and dialog";
    dialog.close();ed->close();w->close();
  };
  uiCmd["layout-test"]=[&](const QStringList &args){
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto key="workspaces/Lab";
    if (args.first()=="layout-isolated") {
      require(!QSettings().contains(key),"test profile isolated");
      qInfo()<<"PASS settings isolation";return;
    }
    auto save=[&]{
      QTimer::singleShot(0,[&]{
        auto *input=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        require(input,"name dialog");
        input->setTextValue("Lab");input->accept();
      });
      saveWorkspace();
    };
    if (args.first()=="layout-seed") {
      engine::ConnectOptions o;
      o.host="127.0.0.1";o.user="fixture";o.port=qgetenv("TEST_PORTS").split(',')[0].toInt();
      o.localDir=s8(root+"/first");o.password="fixture";
      require(saveSite("Profile",o) && loadSite("Profile",o),"site");
      addLocalTab();
      left->navigate(root+"/second");setTabTitle(curTab,"Initial");
      auto *w=newWindow();
      w->resize(1000,550);w->move(22,38);
      w->login(o);
      require(w->pages->count()==2,"first page");
      w->current()->other->navigate("/");
      w->pages->setTabText(1,"One");
      o.remoteDir="/loaded";
      w->login(o);
      require(w->pages->count()==3,"second page");
      w->pages->setTabText(2,"Two");
      w->pages->setCurrentIndex(1);
      w->current()->setSizes({350,650});
      w->current()->other->onActivated();
      w->current()->local->setTreeVisible(true);
      editorTabs->attach(w,235);
      lastBrowser=w;
      save();
      auto raw=QSettings().value(key).toByteArray();
      auto saved=workspace::decode(raw);
      require(saved.size()==4 && saved[2].profile==saved[3].profile &&
              saved[2].frame.number==1 && saved[2].frame.leftTree && saved[2].frame.right &&
              !raw.contains("fixture") && !raw.contains("127.0.0.1") && !raw.contains("password"),"safe layout");
      qInfo()<<"PASS multiple saved windows";return;
    }
    auto layout=workspace::decode(QSettings().value(key).toByteArray());
    require(layout.size()==4,"read after restart");
    auto legacy=layout;
    for (auto &row:legacy) row.frame={};
    require(workspace::decode(workspace::encode(legacy)).front().frame.number==-1,"legacy read");
    int questions=0;bool approve=false;
    QTimer answer;
    QObject::connect(&answer,&QTimer::timeout,&window,[&]{
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!box) return;
      if (box->button(QMessageBox::Yes)) {
        ++questions;box->button(approve?QMessageBox::Yes:QMessageBox::Cancel)->click();
      } else box->accept();
    });
    answer.start(10);
    restoreLayout(layout);
    auto verify=[&]{
      require(companions.size()==1 && tabBar->count()==1 && left->path()==root+"/second","one main");
      auto *w=*companions.begin();
      require(editorTabs->owner()==w && editorTabs->panelHeight()==235,"workspace editor restored");
      require(w->pages->count()==3 && w->pages->currentIndex()==1 &&
        w->pages->tabText(1)=="One" && w->pages->tabText(2)=="Two" &&
        w->page(1)->other->path()=="/" && w->page(2)->other->path()=="/loaded" &&
        w->page(1)->info.sessionId!=w->page(2)->info.sessionId,"duplicate profile paths");
      qInfo()<<"layout state"<<layout[2].frame.split<<w->current()->sizes()<<w->current()->local->treeVisible()<<(w->current()->side==w->current()->other)<<w->size();
      require(w->current()->local->treeVisible() && w->current()->side==w->current()->other &&
              w->current()->sizes().first()<w->current()->sizes().last(),"view restored");
      return w;
    };
    auto *original=verify();
    restoreLayout(layout);
    require(questions==1 && original==verify(),"cancel preserves");
    approve=true;
    QString refusal;
    auto *ed=EditorWindow::create(&window,"fixture","old",&refusal);
    require(ed,"draft editor");
    editors.append(ed);ed->show();ed->setText("NOT_IN_LAYOUT");
    restoreLayout(layout);
    require(questions==1 && ed->isModified() && companions.contains(original),"editor veto");
    save();
    require(!QSettings().value(key).toByteArray().contains("NOT_IN_LAYOUT"),"no draft in layout");
    ed->hide();ed->deleteLater();
    int before=questions;
    pauseAll->trigger();
    submit({root+"/Alpha/same.txt"},root+"/second",false,false,false);
    require(pendingTransfers.size()==1,"queued");
    restoreLayout(layout);
    require(questions==before && pendingTransfers.size()==1 && companions.contains(original),"queue veto");
    cancelJobs({pendingTransfers.front()});
    resumeAll->trigger();
    uiCmd.at("wait")({"100"});
    require(openJobs().isEmpty(),"canceled fixture");
    require(questions==before,"no replacement prompt");
    restoreLayout(layout);
    require(questions==before+1 && original!=verify(),"replace once");
    save();
    auto again=workspace::decode(QSettings().value(key).toByteArray());
    require(again.size()==4 && again[2].right=="/" && again[3].right=="/loaded","roundtrip");
    auto broken=again;broken[3].profile="missing";
    restoreLayout(broken);
    require(companions.size()==1 && (*companions.begin())->pages->count()==2,"missing profile skip");
    answer.stop();
    qInfo()<<"PASS restart, legacy, duplicate profile, cancel, repeat, missing profile";
  };
  uiCmd["handoff-test"]=[&](const QStringList &){
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.user="fixture";o.port=qgetenv("TEST_PORTS").split(',')[0].toInt();
    o.localDir=s8(root+"/first");o.password="fixture";
    require(connectWith(o),"login");
    right->navigate("/");right->navigate("/loaded");right->goBack();
    right->onActivated();right->selectNames({"same.txt"});
    editFile(true);
    require(!editors.isEmpty(),"editor");
    auto *editor=editors.last().data();
    int session=engine::activeSessionId();
    int n=curTab;
    auto identity=tabSessions[n].identity;
    tabSessions[n].color="#117766";tabSessions[n].symbol="A";
    setTabTitle(n,"Same");tabBar->togglePin(n);
    right->selectNames({"same.txt"});
    right->view()->verticalScrollBar()->setValue(12);
    auto top=right->view()->rowAt(0);
    require(top>0,"fixture scrolled");
    auto history=right->history;
    auto position=history->index;
    auto settleSpace=[] {
      QEventLoop loop;QTimer::singleShot(950,&loop,&QEventLoop::quit);loop.exec();
      FilePanel::spaceWorkers().waitForDone();
    };
    settleSpace();
    auto before=QFileInfo(root+"/logins").size();
    QMenu menu;
    windowTargets(&menu,tabBar,curTab);
    menu.actions().at(1)->trigger();
    require(companions.size()==1,"new window");
    auto *a=*companions.begin();
    auto *page=a->current();
    require(page && page->info.identity==identity && page->info.sessionId==session &&
      page->info.color=="#117766" && page->info.symbol=="A" && page->info.pinned &&
      page->other->history==history && history->index==position && page->local->path()==root+"/first" &&
      page->other->path()=="/" && a->pages->tabText(0)=="Same" && page->other->selected(true).contains("same.txt"),"metadata");
    settleSpace();
    require(page->other->view()->rowAt(0)==top,"scroll anchor");
    require(QFileInfo(root+"/logins").size()==before,"no login on initial handoff");
    QByteArray content;QString error;
    require(editor->onReload(content,&error) && content=="Alpha","editor follows");
    settleSpace();
    before=QFileInfo(root+"/logins").size();
    auto *b=newWindow();
    auto *c=newWindow();
    auto *bar=a->pages->tabBar();
    auto *dest=b->pages->tabBar();
    auto *stale=c->pages->tabBar();
    require(c->close() && !movePage(bar,identity,stale,0) && a->current()==page,"closed destination");
    require(QFileInfo(root+"/logins").size()==before,"no login on move");
    QFile gate(root+"/gate");require(gate.open(QIODevice::WriteOnly),"gate");gate.close();
    QTimer yes;
    QObject::connect(&yes,&QTimer::timeout,&window,[]{
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (box && box->button(QMessageBox::Yes)) box->button(QMessageBox::Yes)->click();
    });
    yes.start(10);
    a->copy(page,page->other,{"same.txt"});
    yes.stop();
    QElapsedTimer elapsed;elapsed.start();
    while (!QFile::exists(root+"/started") && elapsed.elapsed()<6000) {QApplication::processEvents();QThread::msleep(5);}
    require(running.size()==1 && queueNavigation,"live isolated transfer");
    auto job=*running.begin();
    const auto previousFrame=a->geometry();
    displayLayout::constrain(a,QRect(-1700,45,1100,630),QRect(0,0,1100,680));
    require(running.contains(job) && a->current()==page && page->other->selected(true).contains("same.txt"),"unplug during transfer");
    a->setGeometry(previousFrame);
    before=QFileInfo(root+"/logins").size();
    handoff.source=bar;handoff.identity=identity;
    QMimeData mime;handoff.payload=&mime;
    mime.setData("application/x-freescp-tab","tab");
    QPoint point=dest->tabRect(0).topLeft()+QPoint(4,5);
    QDragEnterEvent enter(point,Qt::MoveAction,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(dest,&enter);
    require(enter.isAccepted() && a->current()==page,"cancel preserves");
    QDropEvent drop(point,Qt::MoveAction,&mime,Qt::LeftButton,Qt::NoModifier);
    QApplication::sendEvent(dest,&drop);
    handoff.payload.clear();handoff.identity=0;
    require(drop.isAccepted() && b->page(0)==page && a->pages->count()==1 && a->current()!=page &&
        running.contains(job) && records[job].session==session && dialogOwner(records[job])==b,"live drag");
    gate.remove();
    elapsed.restart();
    while (gTransferRunning.load() && elapsed.elapsed()<8000) {QApplication::processEvents();QThread::msleep(5);}
    qInfo()<<"after move"<<elapsed.elapsed()<<running.size()<<gTransferRunning.load()<<before<<QFileInfo(root+"/logins").size()<<queueModel->item(0,6)->text()<<QFile::exists(root+"/gate");
    require(!gTransferRunning.load() && QFileInfo(root+"/logins").size()==before &&
            queueModel->item(0,6)->text()=="done","worker preserved");
    QMenu choices;
    windowTargets(&choices,dest,0);
    choices.actions().front()->menu()->actions().front()->menu()->actions().front()->trigger();
    require(curTab==0 && tabSessions[0].identity==identity && right->selected(true).contains("same.txt") &&
        tabBar->tabText(0)=="Same" && engine::activeSessionId()==session,"back to first");
    settleSpace();
    require(QFileInfo(root+"/logins").size()==before && editor->onReload(content,&error) && content=="Alpha","editor after return");
    editor->close();
    qInfo()<<"PASS menu, stale target, drag during active job, pin, history, selection, identity, editor, no extra login";
  };
  uiCmd["windows-test"]=[&](const QStringList &args){
    gLimits.global=args.first()=="parallel"?2:1;
    using syncTest::require;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    auto *a=newWindow(),*b=newWindow();
    int initial=engine::activeSessionId();
    int i=0;
    for (auto *w:{a,b}) {
      engine::ConnectOptions o;
      o.host="127.0.0.1";o.user="fixture";o.port=qgetenv("TEST_PORTS").split(',')[i].toInt();
      o.localDir=s8(root+(i?"/second":"/first"));o.password="fixture";
      w->login(o);
      require(w->pages->count()==2 && engine::activeSessionId()==initial,"isolated login");
      auto *p=w->current();
      p->other->navigate("/");
      p->other->selectNames({"same.txt"});
      p->other->onActivated();
      require(p->other->selected(true)==QStringList{"same.txt"},"selection");
      ++i;
    }
    require(a->windowTitle()==b->windowTitle() && a->current()->info.sessionId!=b->current()->info.sessionId,"same titles");
    a->current()->local->setTreeVisible(true);
    b->current()->local->setTreeVisible(false);
    b->pages->setCurrentIndex(0);
    b->current()->local->navigate(root);
    require(a->current()->other->selected(true).size()==1 && a->current()->local->treeVisible(),"independent");
    b->pages->setCurrentIndex(1);
    require(!b->current()->local->treeVisible() && b->current()->local->path()==root+"/second","restore");
    for(int width:{980,1320}) {
      a->resize(width,590);
      QApplication::processEvents();
      a->grab().save(qEnvironmentVariable("DASH_SHOT")+"/window"+QString::number(width)+".png");
    }
    QTimer answer;
    int questions=0;
    QObject::connect(&answer,&QTimer::timeout,&window,[&]{
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!box) return;
      if (box->button(QMessageBox::Yes)) {
        ++questions;
        b->current()->local->onActivated();
        box->button(QMessageBox::Yes)->click();
      } else box->reject();
    });
    answer.start(15);
    pauseAll->trigger();
    for (auto *w:{a,b}) {
      w->current()->other->onActivated();
      bool hit=false;
      for (auto *action:w->findChildren<QAction*>()) if (action->shortcut()==QKeySequence("F5")) {
        action->trigger();hit=true;break;
      }
      require(hit,"copy action");
    }
    require(questions==2 && pendingTransfers.size()==2 && queueModel->rowCount()==2 &&
            queueModel->item(0,9)->text()!=queueModel->item(1,9)->text(),"queue identity");
    require(dialogOwner(records[pendingTransfers[0]])==a && dialogOwner(records[pendingTransfers[1]])==b,"dialog owner");
    require(!a->close() && a->isVisible(),"keep pending");
    window.close();
    require(!window.isVisible() && a->isVisible() && b->isVisible(),"first window hidden");
    doQuit();
    require(a->isVisible() && b->isVisible() && openJobs().size()==2,"cancel quit");
    window.close();
    answer.stop();
    resumeAll->trigger();
    QElapsedTimer elapsed;elapsed.start();
    while ((!openJobs().isEmpty() || gTransferRunning.load()) && elapsed.elapsed()<15000) {
      QApplication::processEvents();QThread::msleep(5);
    }
    require(openJobs().isEmpty() && QFile::exists(root+"/first/same.txt") &&
            QFile::exists(root+"/second/same.txt"),"both downloads");
    require(a->close(),"close first");
    settleTabs();
    require(b->current()->other->navigate("/loaded") && b->current()->other->entryNamed("note.txt"),"remaining session");
    require(b->close() && companions.isEmpty(),"close second");
    qInfo()<<"PASS two windows, identical titles, session routing, queue, close, index change";
  };
  uiCmd["listing-cache-test"]=[&](const QStringList &args){
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    if (args.first()=="seed") {
      require(!offlineList::enabled(),"off by default");
      QSettings().setValue("offline/listings",true);
      for (int i=0;i<2;++i) {
        QString name=i?"Beta":"Alpha";
        engine::ConnectOptions o;
        o.host="127.0.0.1";o.user="fixture";o.port=qgetenv("TEST_PORTS").split(',')[i].toInt();
        require(saveSite(name,o) && siteMetadata(name,o),"metadata");o.password="fixture";
        require(connectWith(o),"connect");
        right->navigate("/");right->navigate("/loaded");
      }
      QSettings().sync();
      qInfo()<<"PASS successful foreground capture";return;
    }
    offlineList::Browser d(&window);
    d.submit=queueOffline;
    require(d.sites.size()==2,"saved sites");
    int a=d.profile->findText("Alpha",Qt::MatchStartsWith);
    int b=d.profile->findText("Beta",Qt::MatchStartsWith);
    require(a>=0 && b>=0,"profiles");
    auto choose=[&](int index){
      d.profile->setCurrentIndex(index);
      require(d.paths->count()==2,"only loaded folders");
      d.paths->setCurrentText("/");
    };
    if (args.first()=="changed") {
      choose(a);
      require(d.tree->findItems("added",Qt::MatchExactly).isEmpty(),"old before refresh");
      engine::ConnectOptions o;
      require(siteMetadata("Alpha",o),"site");o.password="fixture";
      require(connectWith(o),"login");
      d.reload();d.paths->setCurrentText("/");
      require(d.tree->findItems("added",Qt::MatchExactly).size()==1,"fresh");
      auto before=d.tree->topLevelItemCount();
      QString error;
      require(!right->navigate("/missing",&error),"missing");
      d.reload();d.paths->setCurrentText("/");
      require(d.tree->topLevelItemCount()==before,"kept");
      require(offlineList::prune(d.sites[a].id) && offlineList::read(d.sites[a]).isEmpty() &&
              !offlineList::read(d.sites[b]).isEmpty(),"clear one");
      for (auto name:QDir(offlineList::folder()).entryList({"*.list"},QDir::Files)) {
        QFile f(offlineList::folder()+"/"+name);
        require(f.open(QIODevice::ReadWrite) && f.setFileTime(QDateTime::currentDateTime().addDays(-8),
                 QFileDevice::FileModificationTime),"age");
      }
      require(offlineList::read(d.sites[b]).isEmpty(),"expiry");
      qInfo()<<"PASS successful replacement, failed navigation, per-profile clear and expiry";return;
    }
    choose(b);
    require(d.tree->findItems("Beta.txt",Qt::MatchExactly).size()==1,"Beta");
    choose(a);
    require(d.tree->findItems("Beta.txt",Qt::MatchExactly).isEmpty() &&
            d.tree->findItems("Alpha.txt",Qt::MatchExactly).size()==1,"no crossing");
    auto unknown=d.tree->findItems("unknown",Qt::MatchExactly);
    require(unknown.size()==1 && unknown.first()->text(1).contains("unknown"),"unknown");
    d.tree->sortByColumn(0,Qt::DescendingOrder);
    d.filter->setText("alpha");require(unknown.first()->isHidden(),"filter");
    d.filter->clear();
    d.show();
    for (int width:{510,860}) {
      d.resize(width,430);QCoreApplication::processEvents();
      d.grab().save(qEnvironmentVariable("DASH_SHOT")+"/cache"+QString::number(width)+".png");
    }
    d.tree->itemActivated(d.tree->findItems("loaded",Qt::MatchExactly).first(),0);
    require(d.paths->currentText()=="/loaded","offline navigation");
    auto files=d.tree->findItems("note.txt",Qt::MatchExactly);
    require(files.size()==1,"download row");d.tree->setCurrentItem(files.first());
    require(d.queue(root+"/out") && pendingTransfers.size()==1 &&
            records[pendingTransfers.first()].pause->individual,"staged manual");
    engine::credentialsLocked=true;
    QEventLoop lock;QTimer::singleShot(330,&lock,&QEventLoop::quit);lock.exec();
    require(!d.isVisible() && d.tree->topLevelItemCount()==0 && offlineList::read(d.sites[a]).isEmpty(),"lock");
    engine::credentialsLocked=false;
    qInfo()<<"PASS encrypted offline navigation, filtering, profile separation, lock and download intent";
  };
  uiCmd["offline-test"]=[&](const QStringList &args){
    using syncTest::require;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    qint64 now=2000000000;
    startClock=[&]{return now;};
    auto cleanup=qScopeGuard([&]{startClock=[] {return QDateTime::currentSecsSinceEpoch();};});
    auto wait=[&]{
      QElapsedTimer elapsed;elapsed.start();
      while (gTransferRunning.load() && elapsed.elapsed()<10000) {
        QEventLoop loop;QTimer::singleShot(20,&loop,&QEventLoop::quit);loop.exec();
      }
      require(!gTransferRunning.load(),"queue idle");
    };
    if (args.first()=="create") {
      for (int i=0;i<2;++i) {
        engine::ConnectOptions o;
        o.host="127.0.0.1";o.port=qgetenv("TEST_PORTS").split(',')[i].toInt();o.user="fixture";
        require(saveSite(i?"Beta":"Alpha",o),"site");
      }
      offline::Dialog d(&window);
      require(d.sites.size()==2,"metadata");
      d.local->setText(root+"/input");d.remote->setText("/");
      d.show();
      for (int width:{500,820}) {
        d.resize(width,355);QCoreApplication::processEvents();
        d.grab().save(qEnvironmentVariable("DASH_SHOT")+"/offline"+QString::number(width)+".png");
      }
      d.hide();
      auto add=[&](QString name,bool automatic,bool up,int site=0){
        transfer::Job j;
        require(offline::prepare(j,d.sites[site],up,up?root+"/"+name:root+"/out",up?"/":"/"+name,now+60,automatic),"prepare");
        require(queueOffline(j),"persist");
      };
      add("input",true,true);add("changed",true,true);add("manual",false,true);
      add("download",true,false,1);add("never",true,true);
      queueView->selectRow(4);removeSelected->trigger();
      require(pendingTransfers.size()==4 && !gTransferRunning.load(),"offline remove");
      require(!engine::remoteConnected(),"no login");
      QSettings().sync();
      qInfo()<<"PASS offline prepare and remove";
      return;
    }
    require(pendingTransfers.size()==4 && !queuePaused,"restart");
    dueTransfers();
    require(!gTransferRunning.load(),"no slot");
    auto login=[&](QString name){
      engine::ConnectOptions o;
      require(siteMetadata(name,o),"identity");o.password="fixture";
      require(connectWith(o),"login");
    };
    login("Alpha");
    auto remote=root+"/Alpha/";
    auto selected=records.value(pendingTransfers.first());
    selected.site=QUuid::createUuid().toString();
    require(!offlineReady(selected) && !offline::profile(selected),"replaced profile");
    dueTransfers();require(!gTransferRunning.load(),"not before time");
    now+=61;
    int changes=0,downloads=0;
    QTimer answer;
    QObject::connect(&answer,&QTimer::timeout,&window,[&]{
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      if (!box) return;
      require(box->objectName()=="offlineReview","source decision");
      if (box->text().contains("/changed")) {++changes;box->button(QMessageBox::No)->click();}
      else {++downloads;box->button(QMessageBox::Yes)->click();}
    });
    answer.start(10);
    networkState.update(true);dueTransfers();
    require(!gTransferRunning.load(),"hold during outage");
    networkState.update(false);networkState.update(false);
    QEventLoop loop;QTimer::singleShot(2300,&loop,&QEventLoop::quit);loop.exec();
    wait();
    require(changes==1 && !downloads && QFile::exists(remote+"input") &&
            !QFile::exists(remote+"changed") && !QFile::exists(remote+"manual"),"manual and changed");
    queueView->selectRow(2);resumeSelected->trigger();wait();
    require(QFile::exists(remote+"manual"),"manual resume");
    login("Beta");dueTransfers();wait();dueTransfers();wait();
    require(downloads==1 && QFile::exists(root+"/out/download") && changes==1,"download once");
    qInfo()<<"PASS server identity, schedule, manual approval, changed upload, downtime and confirmed download";
  };
// Test commands registered inside main, with the same controls as the production queue.
  uiCmd["recover-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto phase = args.first(), root = qEnvironmentVariable("SYNC_ROOT");
    auto status = [&](int row) { return queueModel->item(row, 6)->text(); };
    auto choose = [&](int r) { queueView->selectRow(r); };
    auto wait = [&] {
      QElapsedTimer elapsed;
      elapsed.start();
      while (gTransferRunning.load() && elapsed.elapsed() < 15000) {
        QEventLoop loop;
        QTimer::singleShot(20, &loop, &QEventLoop::quit);
        loop.exec();
      }
      require(!gTransferRunning.load(), "restored transfer completed");
    };
    require(!engine::remoteConnected() && !gTransferRunning.load(), "offline startup");
    if (qEnvironmentVariableIsSet("RECOVERY_FIXTURE")) {
      if (phase=="seed" || phase=="kill") {
        require(!checkpoint.crashed,"clean launch");
        addLocalTab();
        left->navigate(root);left->onActivated();left->selectNames({"one"});
        editFile(true);
        auto *ed=editors.last().data();
        QSettings().setValue("editor/secureDrafts",true);
        ed->setText("private edits");
        require(drafts::Session::find(ed)->flush(),"draft");
        addLocalTab();left->navigate(root+"/out");
        saveCheckpoint();
        if (phase=="seed") {
          submit({root+"/five"},root+"/out",false,false,false);
          wait();
          require(QFile::exists(root+"/out/five"),"completed");
          pauseAll->trigger();
          for (auto name:{"two","three"}) submit({root+"/"+name},root+"/out",false,false,false);
          saveQueue();
          QSaveFile incomplete(checkpoint.layout);
          require(incomplete.open(QFile::WriteOnly) && incomplete.write("[")>0,"unfinished checkpoint");
          QFile marker(root+"/terminate");require(marker.open(QFile::WriteOnly),"marker");marker.close();
          for (;;) QThread::msleep(100);
        }
      } else if (phase=="normal") {
        require(!checkpoint.crashed && !reviewing,"normal exit");
        return;
      } else {
        require(reviewing && !engine::remoteConnected(),"preview before login");
        if (phase=="selected") require(checkpoint.interrupted,"interrupted preview detected");
        auto old=tabBar->count();
        restoreCheckpoint();
        require(!reviewing && !engine::remoteConnected(),"no automatic login");
        if (phase=="empty") {
          require(tabBar->count()==old && editors.isEmpty() && pendingTransfers.isEmpty() &&
                  !drafts::files().isEmpty(),"start empty and retain");
        } else {
          require(tabBar->count()==old+(phase=="damaged"?0:1),"tab selection");
          require(editors.size()==1 && editors.first()->text()=="private edits","draft selection");
          require(pendingTransfers.size()==1 && queuePaused &&
                  records[pendingTransfers.first()].interrupted && records[pendingTransfers.first()].confirm,"paused review");
          require(!QFileInfo::exists(root+"/out/two"),"no replay");
        }
        qInfo()<<"PASS selective recovery"<<phase;
        checkpoint.clean();
        std::_Exit(0);
      }
    }
    if (phase.startsWith("timed")) {
      const QTimeZone berlin("Europe/Berlin");
      require(!transfer::timed::instant({2026,3,29},{2,30},berlin) &&
              !transfer::timed::instant({2026,10,25},{2,30},berlin),"reject DST gaps and folds");
      qint64 now=1999999980;
      startClock=[&]{return now;};
      auto resetClock=qScopeGuard([&]{startClock=[] {return QDateTime::currentSecsSinceEpoch();};});
      const auto path=root+"/out/one";
      if (phase=="timed-restore") {
        require(!queuePaused && !QFile::exists(path),"armed after restart");
        now+=3600;
        dueTransfers();
        wait();
        require(QFile::exists(path) && pendingTransfers.empty(),"overdue once");
        return;
      }
      const bool remote=phase=="timed-server";
      if (remote) {
        engine::ConnectOptions o;
        o.host="127.0.0.1";
        o.port=qEnvironmentVariableIntValue("TEST_PORT");
        o.user="Fixture";
        o.password="do-not-store";
        o.remoteDir="/";
        require(saveSite("Original",o) && loadSite("Original",o),"profile");
        o.password="do-not-store";
        require(connectWith(o),"login");
      }
      pauseAll->trigger();
      submit({root+"/one"},remote?"/":root+"/out",false,remote,false);
      auto change=[&](int minutes,QString button={}) {
        choose(0);
        refreshActions();
        require(timeSelected->isEnabled(),"schedule action");
        QTimer::singleShot(0,&window,[&] {
          auto *dialog=QApplication::activeModalWidget();
          require(dialog && dialog->findChild<QDateEdit*>("startDate"),"time dialog");
          if (!button.isEmpty()) {dialog->findChild<QPushButton*>(button)->click();return;}
          const auto target=QDateTime::fromSecsSinceEpoch(now+minutes*60);
          dialog->findChild<QDateEdit*>("startDate")->setDate(target.date());
          dialog->findChild<QTimeEdit*>("startTime")->setTime(target.time());
          if (phase.startsWith("timed-agent")) {
            auto *box=dialog->findChild<QCheckBox*>("closedStart");
            require(box->isEnabled(),"background eligible");
            box->setChecked(true);
          }
          dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        timeSelected->trigger();
      };
      change(3);
      change(0,"removeTime");
      require(!records.value(pendingTransfers.first()).startAt,"time removed");
      change(2);
      change(5);
      if (phase=="timed-agent-pause") return;
      resumeAll->trigger();
      now+=240;
      dueTransfers();
      require(!gTransferRunning.load() && !QFile::exists(path) && !QFile::exists(root+"/remote/one"),"not early");
      if (phase=="timed-agent-lock")
        require(protectedPaths::save(false,root+"/out",true,false),"protect destination after scheduling");
      if (phase=="timed-save" || phase.startsWith("timed-agent")) return;
      if (phase=="timed-remove") {choose(0);removeSelected->trigger();}
      if (phase=="timed-now") {change(0,"startNow");wait();require(QFile::exists(path),"start now");}
      if (!remote && phase=="timed-local") {
        submit({root+"/two"},root+"/out",false,false,false);
        wait();
        require(!QFile::exists(path) && QFile::exists(root+"/out/two"),"no head of line blocking");
      }
      now+=60;
      dueTransfers();
      wait();
      dueTransfers();
      require(pendingTransfers.empty() && !gTransferRunning.load(),"no replay");
      return;
    }
    if (phase.startsWith("exit-")) {
      app.setQuitOnLastWindowClosed(false);
      auto chooseExit = [&](QString choice) {
        QTimer::singleShot(0, &window, [choice] {
          auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          syncTest::require(box && box->defaultButton()->text() == "Keep working" &&
              box->escapeButton() == box->defaultButton() && box->informativeText().contains("Paused:"),
              "safe default and states");
          if (choice.isEmpty()) { box->reject(); return; }
          for (auto * action : box->buttons()) if (action->text() == choice) { action->click(); return; }
          qFatal("missing quit action");
        });
      };
      if (phase == "exit-upload") {
        engine::ConnectOptions o;
        o.host = "127.0.0.1";
        o.port = qEnvironmentVariableIntValue("TEST_PORT");
        o.user = "Fixture";
        o.password = "do-not-store";
        o.remoteDir = "/";
        require(saveSite("Original", o) && loadSite("Original", o), "save profile");
        o.password = "do-not-store";
        require(connectWith(o), "login");
        auto settings = engine::transferSettings();
        settings.speedLimitKB = 512;
        settings.resume = 0;
        engine::setTransferSettings(settings);
        submit({root + "/payload"}, "/", false, true, false);
        uiCmd.at("wait")({"800"});
        require(!running.isEmpty(), "active transfer");
        QTimer::singleShot(0, &window, [] {
          auto * msg = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          syncTest::require(msg, "background confirmation");
          for (auto * button : msg->buttons())
            if (button->text() == "Continue in background") { button->click(); return; }
          qFatal("missing background action");
        });
        closeTab(tabBar->currentIndex());
        require(!tabBar->count() && !running.isEmpty(), "hidden transfer");
        const QString file = queueDirectory + "/queue-v1.json";
        QTimer simulateFailure;
        bool blocked = false;
        QObject::connect(&simulateFailure, &QTimer::timeout, [&] {
          if (!savingExit) return;
          if (!blocked) {
            require(QFile::rename(file, file + ".original") && QDir().mkdir(file), "block final write");
            blocked = true;
          }
          auto * msg = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          if (!msg) return;
          require(msg->text().contains("write access"), "final verification error");
          simulateFailure.stop();
          msg->accept();
        });
        simulateFailure.start(5);
        chooseExit("Save for later and quit");
        doQuit();
        require(window.isVisible() && running.isEmpty() && queuePaused && pendingTransfers.size() == 1,
                "interrupted job survives final verification failure");
        require(QDir().rmdir(file) && QFile::rename(file + ".original", file), "restore snapshot");
        chooseExit("Save for later and quit");
        doQuit();
        require(!window.isVisible() && running.isEmpty() && pendingTransfers.size() == 1, "controlled save");
      } else if (phase == "exit-restore") {
        restoreLayout({{{}, "Test", {}, root, root + "/out", true, false, true}});
        uiCmd.at("wait")({"100"});
        require(tabBar->count() == 1 && workspace::restoreEnabled() && queuePaused && pendingTransfers.size() == 1 &&
                !QFileInfo::exists(root + "/out/three"), "manual resume with restore preference");
        resumeAll->trigger();
        wait();
        require(status(0) == "done", "resume exactly once");
        require(window.close(), "no prompt for empty queue");
      } else {
        pauseAll->trigger();
        const auto input = phase == "exit-fail" ? "/missing" : phase == "exit-wait" ? "/four" : "/three";
        submit({root + input}, root + "/out", false, false, false);
        chooseExit({});
        require(!window.close() && queuePaused && pendingTransfers.size() == 1, "escape");
        chooseExit("Keep working");
        QEvent quitEvent(QEvent::Quit);
        QApplication::sendEvent(&app, &quitEvent);
        require(!quitEvent.isAccepted(), "application quit vetoed");
        require(window.isVisible() && !quitAfterQueue, "keep working");
        chooseExit("Quit when finished");
        doQuit();
        uiCmd.at("wait")({"80"});
        require(quitAfterQueue && queuePaused && stay->isVisible(), "wait preserves pause");
        stay->click();
        require(!quitAfterQueue, "withdraw scheduled quit");
        if (phase == "exit-save") {
          QString refusal;
          auto * ed = EditorWindow::create(&window, "draft", "before", &refusal);
          require(ed, "open editor");
          editors.append(ed);
          ed->show();
          ed->setText("unsaved");
          chooseExit("Save for later and quit");
          QTimer::singleShot(30, &window, [] {
            auto * msg = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            syncTest::require(msg && msg->button(QMessageBox::Cancel), "editor prompt");
            msg->button(QMessageBox::Cancel)->click();
          });
          const auto script = qgetenv("WINSCP_UITEST");
          qunsetenv("WINSCP_UITEST");
          qunsetenv("QT_QPA_PLATFORM");
          doQuit();
          qputenv("WINSCP_UITEST", script);
          qputenv("QT_QPA_PLATFORM", "offscreen");
          require(window.isVisible() && ed->isVisible() && ed->isModified() && pendingTransfers.size() == 1, "editor veto");
          ed->onSave = [](const QByteArray &) { return true; };
          require(ed->save() && ed->close(), "resolve editor");
          const QString file = queueDirectory + "/queue-v1.json";
          require(QFile::rename(file, file + ".old") && QDir().mkdir(file), "block atomic write");
          chooseExit("Save for later and quit");
          QTimer::singleShot(30, &window, [] {
            auto * msg = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            syncTest::require(msg && msg->text().contains("write access"), "visible storage failure");
            msg->accept();
          });
          doQuit();
          require(window.isVisible() && pendingTransfers.size() == 1, "preserve on save error");
          require(QDir().rmdir(file) && QFile::rename(file + ".old", file), "unblock write");
          workspace::setRestoreEnabled(true);
          chooseExit("Save for later and quit");
          require(window.close(), "successful retry");
        } else {
          chooseExit("Quit when finished");
          doQuit();
          const auto id = pendingTransfers.first();
          records[id].retryAt = QDateTime::currentMSecsSinceEpoch() + 250;
          resumeAll->trigger();
          uiCmd.at("wait")({"300"});
          require(window.isVisible() && quitAfterQueue && !running.contains(id), "wait through retry delay");
          records[id].retryAt = 0;
          dispatch();
          wait();
          uiCmd.at("wait")({"320"});
          require(!quitAfterQueue && window.isVisible() == (phase == "exit-fail"), "only quit on success");
        }
      }
    } else if (phase == "corrupt") {
      require(!queueError.isEmpty() && !queueModel->rowCount(), "corruption rejected");
    } else if (phase == "empty") {
      require(!queueModel->rowCount(), "no completed or removed rows");
    } else if (phase == "save") {
      pauseAll->trigger();
      for (const QString name : {"one", "two", "three", "four", "five"})
        submit({root + "/" + name}, root + "/out", false, false, false);
      choose(0);
      pauseSelected->trigger();
      choose(4);
      cancelSelected->trigger();
      choose(3);
      removeSelected->trigger();
      choose(1);
      high->trigger();
      require(queueModel->item(0, 1)->text() == "two", "saved order");
      records[pendingTransfers.first()].retries = 2;
      saveQueue();
      QSaveFile unfinished(queueDirectory + "/queue-v1.json");
      require(unfinished.open(QIODevice::WriteOnly) && unfinished.write("incomplete") > 0, "unfinished save");
      unfinished.cancelWriting();
    } else if (phase == "local") {
      require(queueModel->rowCount() == 3 && queueModel->item(0, 10)->text() == FscText::tr("High") &&
              status(1).contains("paused") && status(0).contains("2/3"), "restart state");
      choose(2);
      removeSelected->trigger();
      resumeAll->trigger();
      wait();
      require(status(0) == "done" && status(1).contains("paused"), "individual hold");
      choose(1);
      resumeSelected->trigger();
      wait();
      require(status(1).contains("changed"), "source changed while offline");
    } else {
      engine::ConnectOptions o;
      o.host = "127.0.0.1";
      o.port = qEnvironmentVariableIntValue("TEST_PORT");
      o.user = "Fixture";
      o.password = "do-not-store";
      o.remoteDir = "/";
      if (phase == "kill") {
        require(saveSite("Original", o) && loadSite("Original", o), "save profile");
        o.password = "do-not-store";
        require(connectWith(o), "connect original");
        auto settings = engine::transferSettings();
        settings.speedLimitKB = 512;
        settings.resume = 0;
        engine::setTransferSettings(settings);
        QSettings().sync();
        submit({root + "/payload"}, "/", false, true, false);
        QEventLoop loop;
        QTimer::singleShot(16000, &loop, &QEventLoop::quit);
        loop.exec();
        require(false, "expected process termination");
      }
      require(queueModel->rowCount() == 1 && status(0).contains("interrupted"), "interrupted job");
      const auto job = records.value(pendingTransfers.first());
      require(job.settings.speedLimitKB == 512 && !job.site.isEmpty(), "settings and profile");
      o.siteId = job.site.toStdString();
      if (phase == "replace") o.siteId = "replacement";
      QSettings().remove("sites/Original");
      const QString name = phase == "replace" ? "Original" : "Renamed";
      QSettings().setValue("sites/" + name + "/siteId", u8(o.siteId));
      require(saveSite(name, o) && loadSite(name, o), "load profile");
      o.password = "do-not-store";
      require(connectWith(o), "connect after restart");
      int assignments = 0, partials = 0, conflicts = 0;
      QTimer dialog;
      QObject::connect(&dialog, &QTimer::timeout, [&] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (d && d->objectName() == "overwrite") { ++conflicts; d->reject(); return; }
        if (!box) return;
        if (box->text().startsWith("Use ")) {
          ++assignments;
          box->button(QMessageBox::No)->click();
        } else if (box->text().startsWith("Restart from")) {
          ++partials;
          box->button(QMessageBox::Yes)->click();
        }
      });
      dialog.start(20);
      resumeAll->trigger();
      wait();
      if (phase == "replace") {
        require(assignments == 1 && !partials && !conflicts, "reject replacement");
        choose(0);
        removeSelected->trigger();
      } else if (phase == "conflict") require(!assignments && conflicts == 1, "target rechecked");
      else require(!assignments && partials == 1 && status(0) == "done", "safe restart");
    }
    qInfo() << "PASS recovery" << phase;
  };
