  auto folderPreference=[&](bool enabled) {
    QTimer::singleShot(0,&window,[&]{
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *option=d?d->findChild<QCheckBox*>("foldersByName"):nullptr;
      syncTest::require(option && option->isChecked()!=enabled,"folder preference state");
      option->click();
      d->accept();
    });
    showPreferences();
    syncTest::require(QSettings().value("prefs/foldersByName",false).toBool()==enabled,"saved folder preference");
  };
  uiCmd["folder-preference"]=[&](const QStringList &){
    folderPreference(true);
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    using syncTest::require;
    require(fileTemplates::store({{},"First","a.txt",{}},root+"/sample.txt"),"import");
    auto stored=fileTemplates::items();
    require(stored.size()==1,"one template");
    auto item=stored.first();
    item.label="Test & Copy";
    item.name="copy.txt";
    require(fileTemplates::store(item,root+"/sample.txt") &&
            !fileTemplates::store(item,root+"/empty"),"atomic replacement");
  };
  uiCmd["list-names"]=[&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    {
      const auto dir=root+"/operations";
      require(QDir().mkpath(dir+"/tree/sub"),"source tree");
      QString error;
      std::string reason;
      auto read=[](QString path){QFile f(path);return f.open(QIODevice::ReadOnly)?f.readAll():QByteArray();};
      auto write=[&](QString path,QByteArray data){
        QFile f(path);require(f.open(QIODevice::WriteOnly|QIODevice::NewOnly) && f.write(data)==data.size(),"fixture");
      };
      for (QString name:QStringList{"a:x.txt","b:x.txt","a\\x.txt"}) {
        auto p=dir+"/"+name;
        write(p,name.toUtf8());
        require(localCopyOrMove(p,p+".copy",false,&error) &&
                localCopyOrMove(p+".copy",p+".moved",true,&error) &&
                read(p+".moved")==name.toUtf8() && read(p)==name.toUtf8(),"distinct copy and move");
      }
      require(QFile::link(dir+"/tree/sub",dir+"/alias") &&
              !localCopyOrMove(dir+"/tree",dir+"/alias/nested",false,&error) &&
              !QFileInfo::exists(dir+"/tree/sub/nested"),"recursive alias");
      require(QFile::link(dir+"/a:x.txt",dir+"/link") &&
              !engine::localRename(dir.toStdString(),"link","a:x.txt",&reason) &&
              QFileInfo(dir+"/link").isSymLink() && read(dir+"/a:x.txt")=="a:x.txt","link over target");
      require(engine::localRename(dir.toStdString(),"a:x.txt","A:x.txt",&reason) &&
              read(dir+"/A:x.txt")=="a:x.txt","case change");
      transfer::Job race;
      race.source=dir+"/b:x.txt";
      race.destination=dir+"/race";
      int checks=0;
      require(!race.copyLocal([&]{
        if (++checks==3) write(race.destination,"new");
        return false;
      },reason) && read(race.destination)=="new" && read(race.source)=="b:x.txt","late file during queued copy");
      require(!QFileInfo::exists(dir+"/late"),"preflight");
      write(dir+"/late","late");
      require(engine::renameToNew((dir+"/b:x.txt").toStdString(),(dir+"/late").toStdString())==EEXIST &&
              read(dir+"/late")=="late" && read(dir+"/b:x.txt")=="b:x.txt","late conflict");
    }
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    require(connectWith(o),"name SFTP");
    gShowHidden=true;
    window.show();
    auto key=[](QWidget *target,int code,QString text={}) {
      QPointer<QWidget> receiver(target);
      for (auto type:{QEvent::KeyPress,QEvent::KeyRelease}) {
        if (!receiver) break; // modal loops can dispose the name editor on press
        QKeyEvent event(type,code,Qt::NoModifier,text);
        QApplication::sendEvent(target,&event);
      }
    };
    for (auto *pane:{left,right}) {
      const auto base=root+(pane==left?"/left/":"/right/");
      require(pane->navigate(pane==left?root+"/left":"/"),"fixture");
      pane->refresh();
      auto *view=pane->view();
      // Dispatch through the window so Qt must route each key to the real focus widget.
      auto typeKey=[&](int code,QString text={},Qt::KeyboardModifiers modifiers=Qt::NoModifier) {
        for (auto type:{QEvent::KeyPress,QEvent::KeyRelease}) {
          auto *receiver=QGuiApplication::focusWindow();
          require(receiver && receiver==window.windowHandle(),"active window");
          QKeyEvent event(type,code,modifiers,text);
          QApplication::sendEvent(receiver,&event);
        }
        QApplication::processEvents();
      };
      window.activateWindow();
      view->setFocus();
      pane->onActivated();
      pane->changeSort(0,true);
      QApplication::processEvents();
      const auto original=pane->path();
      require(pane->navigate(QDir(original).filePath("numbers")),"numeric fixtures");
      QStringList folders,movies;
      for (int n:{1,2,9,10,11,100}) {
        folders<<"Folder "+QString::number(n);
        movies<<"Fast and Furious "+QString::number(n)+".mkv";
      }
      auto rows=[&] {
        QStringList result;
        for (int row=0;row<view->model()->rowCount();++row)
          result<<view->model()->index(row,0).data().toString();
        return result;
      };
      QStringList files=QStringList{"AAA"}+movies+QStringList{
        "Long "+QString(80,'9'),"Long 1"+QString(80,'0'),
        "S2E9.mkv","S2E10.mkv","S10E1.mkv","Teil 2","Teil 02"};
      const auto parent=rows().value(0)==".."?QStringList{".."}:QStringList{};
      const auto expected=parent+folders+files;
      require(rows()==expected,"natural ascending");
      pane->refresh();
      require(rows()==expected,"stable refresh");
      pane->changeSort(1,true);
      require(rows().mid(parent.size()+folders.size(),movies.size())==movies && rows().last()=="AAA","size then natural names");
      require(QSettings().value("prefs/foldersByName",false).toBool(),"preference after restart");
      pane->selectNames({movies.first()});
      for (int column:{1,pane->isRemote()?2:3}) for (bool ascending:{true,false}) {
        pane->changeSort(column,ascending);
        require(rows().startsWith("..") && rows().mid(1,folders.size())==folders &&
                pane->selectedItems()==QStringList{movies.first()},"independent natural folder order");
        if (column==1) require((rows().at(1+folders.size())=="AAA")==!ascending,"file direction");
      }
      pane->changeSort(1,false);
      folderPreference(false);
      require(rows().at(1)==folders.last() && pane->selectedItems()==QStringList{movies.first()},"restore folder sort");
      folderPreference(true);
      require(rows().at(1)==folders.first() && pane->selectedItems()==QStringList{movies.first()},"apply folder sort");
      pane->changeSort(0,false);
      std::reverse(files.begin(),files.end());
      std::reverse(folders.begin(),folders.end());
      require(rows()==parent+folders+files,"natural descending");
      pane->changeSort(0,true);
      window.activateWindow();
      view->setFocus();
      pane->onActivated();
      QApplication::processEvents();
      pane->selectNames({movies.first()});
      typeKey(Qt::Key_F2);
      typeKey(Qt::Key_F,"Fast and Furious 20");
      typeKey(Qt::Key_Tab);
      require(rows().indexOf("Fast and Furious 20.mkv")==expected.indexOf(movies.first()),"unchanged during sequence");
      typeKey(Qt::Key_Escape);
      require(rows().indexOf("Fast and Furious 20.mkv")==expected.indexOf(movies[4]),"natural order after sequence");
      qInfo()<<"PASS natural names, folders, episodes, padding, long numbers, ties and deferred ordering"<<pane->isRemote();
      require(pane->navigate(QDir(original).filePath("sequence")),"sequence folder");
      auto visible=[&] {
        QStringList files;
        for (const auto &item:pane->entries()) if (!item.isDir && !item.isParent) files<<u8(item.name);
        return files.join(",");
      };
      auto editing=[&](QString stem) {
        auto *line=qobject_cast<QLineEdit*>(QApplication::focusWidget());
        require(line && line->selectedText()==stem && line->text()==stem+".txt" &&
                pane->selectedItems()==QStringList{line->text()},"sequence selection");
        return line;
      };
      auto backtab=[&]{ typeKey(Qt::Key_Backtab,{},Qt::ShiftModifier); };
      pane->selectNames({"A.txt"});
      typeKey(Qt::Key_F2);
      editing("A");
      typeKey(Qt::Key_Z,"Z");
      typeKey(Qt::Key_Tab);
      editing("B");
      require(visible()=="Z.txt,B.txt,C.txt" && QFileInfo::exists(base+"sequence/Z.txt"),"stable order after write");
      typeKey(Qt::Key_Tab);
      editing("C");
      backtab();
      editing("B");
      typeKey(Qt::Key_X,"X");
      typeKey(Qt::Key_Escape);
      require(view->hasFocus() && visible()=="B.txt,C.txt,Z.txt" && pane->selectedItems()==QStringList{"B.txt"},"cancel current only");
      typeKey(Qt::Key_F2);
      backtab();
      require(view->hasFocus() && !pane->editingName(),"first file boundary");
      pane->selectNames({"Z.txt"});
      typeKey(Qt::Key_F2);
      typeKey(Qt::Key_D,"D");
      typeKey(Qt::Key_Tab);
      require(view->hasFocus() && visible()=="B.txt,C.txt,D.txt","last file boundary");
      require(pane->setFilter("*.txt"),"sequence mask");
      pane->selectNames({"B.txt"});
      typeKey(Qt::Key_F2);
      auto *line=editing("B");
      line->setText("C.txt");
      typeKey(Qt::Key_Tab);
      require(line->hasFocus() && line->text()=="C.txt","tab conflict");
      line->setText("bad/path");
      typeKey(Qt::Key_Tab);
      require(line->hasFocus(),"tab invalid");
      line->setText("out.bin");
      typeKey(Qt::Key_Tab);
      editing("C");
      require(visible()=="out.bin,C.txt,D.txt","deferred filter");
      typeKey(Qt::Key_E,"E");
      typeKey(Qt::Key_Return);
      require(view->hasFocus() && visible()=="D.txt,E.txt" && pane->selectedItems()==QStringList{"E.txt"},"end filter");
      typeKey(Qt::Key_F2);
      require(QFile::remove(base+"sequence/D.txt"),"remove previous");
      backtab();
      require(view->hasFocus() && !pane->editingName() && visible()=="E.txt","missing neighbor");
      pane->setFilter({});
      pane->selectNames({"out.bin"});
      typeKey(Qt::Key_F2);
      auto *removed=qobject_cast<QLineEdit*>(QApplication::focusWidget());
      require(removed && removed->text()=="out.bin","selected source");
      require(QFile::remove(base+"sequence/out.bin"),"remove source");
      removed->setText("lost.bin");
      typeKey(Qt::Key_Tab);
      require(removed->hasFocus() && !QFileInfo::exists(base+"sequence/lost.bin"),"failed rename stays editable");
      typeKey(Qt::Key_Escape);
      pane->selectNames({"E.txt"});
      typeKey(Qt::Key_F2);
      require(pane->navigate(original),"leave sequence");
      require(!pane->editingName(),"directory change cancels sequence");
      qInfo()<<"PASS Tab/Backtab, immediate writes, deferred filter and sort, boundaries and missing neighbor"<<pane->isRemote();
      pane->selectNames({"focus-z.txt"});
      QApplication::processEvents();
      for (bool down:{true,false}) {
        const auto before=view->currentIndex().row();
        typeKey(Qt::Key_F2);
        auto *input=qobject_cast<QLineEdit*>(QApplication::focusWidget());
        require(input && input->selectedText()==(down?"focus-z":"focus-b"),"F2 stem");
        const QString stem=down?"focus-b":"focus-bb";
        typeKey(Qt::Key_F,stem);
        typeKey(down?Qt::Key_Return:Qt::Key_Enter);
        require(QApplication::focusWidget()==view,"list focus after rename");
        const int row=view->currentIndex().row();
        require(row>=0 && (!down || row!=before) && u8(pane->entries().at(row).name)==stem+".txt" &&
                pane->selectedItems()==QStringList{stem+".txt"},"current renamed row after sort");
        typeKey(down?Qt::Key_Down:Qt::Key_Up);
        const QString neighbor=down?"focus-c.txt":"focus-a.txt";
        require(view->currentIndex().row()==row+(down?1:-1) && pane->selectedItems()==QStringList{neighbor},"first arrow");
        typeKey(Qt::Key_F2);
        input=qobject_cast<QLineEdit*>(QApplication::focusWidget());
        require(input && input->text()==neighbor,"neighbor F2");
        typeKey(Qt::Key_Escape);
        if (down) typeKey(Qt::Key_Up);
      }
      auto *other=(pane==left?right:left)->view();
      other->setFocus();
      QTimer::singleShot(0,pane,[pane]{ pane->refresh(); });
      QApplication::processEvents();
      require(other->hasFocus(),"refresh respects focus change");
      qInfo()<<"PASS Return/down/F2, Enter/up/F2, delayed refresh"<<pane->isRemote();
      auto click=[&](int ms,QEvent::Type type=QEvent::MouseButtonPress,int col=0,Qt::KeyboardModifiers mods=Qt::NoModifier) {
        auto *port=view->viewport();
        const auto pos=view->visualRect(view->currentIndex().siblingAtColumn(col)).center();
        for (auto step:{type,QEvent::MouseButtonRelease}) {
          QMouseEvent event(step,QPointF(pos),QPointF(port->mapToGlobal(pos)),Qt::LeftButton,
                            step==QEvent::MouseButtonRelease?Qt::NoButton:Qt::LeftButton,mods);
          event.setTimestamp(ms);
          QApplication::sendEvent(port,&event);
        }
      };
      auto check=[&](QString name,QString selection,QString result={},bool menu=false,bool all=false,int gap=0) {
        window.activateWindow();
        view->setFocus();
        pane->onActivated();
        pane->selectNames({name});
        QApplication::processEvents();
        require(pane->selectedItems()==QStringList{name},"selected");
        if (gap) {
          click(5000);
          click(5000+gap);
          QApplication::processEvents();
        } else if (menu) {
          QTimer::singleShot(0,&window,[&] {
            auto *popup=qobject_cast<QMenu*>(QApplication::activePopupWidget());
            require(popup,"context menu");
            for (auto *action:popup->actions()) if (action->text().contains("F2")) {
              popup->close();
              // Offscreen has no window manager to reactivate the parent.
              window.activateWindow();
              QApplication::processEvents();
              action->trigger();
              return;
            }
            require(false,"rename action");
          });
          view->customContextMenuRequested(view->visualRect(view->currentIndex()).center());
        } else key(view,Qt::Key_F2);
        QApplication::processEvents();
        auto *edit=qobject_cast<QLineEdit*>(QApplication::focusWidget());
        require(edit && edit->objectName()=="listName" && !QApplication::activeModalWidget(),"inline field");
        require(edit->text()==name && edit->selectedText()==selection,"initial selection");
        if (all) edit->selectAll();
        key(edit,Qt::Key_F,"Film");
        require(edit->text()==(result.isEmpty()?"Film"+name.mid(selection.size()):result),"replacement");
        key(edit,result.isEmpty()?Qt::Key_Escape:Qt::Key_Return);
        if (!result.isEmpty()) require(pane->selectedItems()==QStringList{result},"new selection");
        require(QFileInfo::exists(base+(result.isEmpty()?name:result)) &&
                QFileInfo::exists(base+name)==result.isEmpty(),"disk result");
      };
      const auto interval=QApplication::doubleClickInterval();
      for (int delay:{220,530}) {
        QApplication::setDoubleClickInterval(delay);
        check("archiv.tar.gz","archiv.tar",{},false,false,delay+1);
        check("Fotos.2026","Fotos.2026",{},false,false,delay+1000);
        int count=0;
        auto original=pane->onRename;
        pane->onRename=[&]{++count;};
        auto reset=[&] {
          pane->selectNames({"README"});
          pane->selectNames({"archiv.tar.gz"});
          view->setFocus();
          click(10000);
        };
        reset(); click(10000+delay);
        reset(); click(11001+delay);
        reset(); click(10001+delay,QEvent::MouseButtonPress,1);
        reset(); click(10001+delay,QEvent::MouseButtonPress,0,Qt::ShiftModifier);
        reset(); view->clearFocus(); view->setFocus(); click(10001+delay);
        reset(); pane->selectNames({"README"}); click(10001+delay);
        reset(); pane->refresh(); pane->selectNames({"archiv.tar.gz"}); click(10001+delay);
        QApplication::processEvents();
        require(!count,"timing, focus, selection, modifiers and column");
        pane->selectNames({"Fotos.2026"});
        click(15000);
        click(15020,QEvent::MouseButtonDblClick);
        QApplication::processEvents();
        require(!count && pane->path().endsWith("/Fotos.2026"),"double click opens");
        pane->goUp();
        pane->onRename=original;
      }
      QApplication::setDoubleClickInterval(interval);
      qInfo()<<"PASS slow clicks and double click"<<pane->isRemote();
      check("vector-transporter-h1080p.mkv","vector-transporter-h1080p");
      check("vector-transporter-h1080p.mkv","vector-transporter-h1080p","Film.mkv",true);
      check("archiv.tar.gz","archiv.tar");
      check(".env.local",".env");
      for (auto name:{"README",".gitignore","Name.","Fotos.2026"}) check(name,name);
      check("Film.mkv","Film","Film",false,true);
      pane->selectNames({"README"});
      key(view,Qt::Key_F2);
      auto *edit=qobject_cast<QLineEdit*>(QApplication::focusWidget());
      require(edit && edit->objectName()=="listName","error editor");
      for (auto invalid:{"","../lost","Film"}) {
        edit->setText(invalid);
        key(edit,Qt::Key_Return);
        require(edit->hasFocus() && QFileInfo::exists(base+"README"),"invalid name retained");
      }
      edit->setText("lost");
      view->setFocus();
      require(!edit->isVisible() && !QFileInfo::exists(base+"lost"),"blur cancels");
      key(view,Qt::Key_F2);
      require(pane->editingName(),"restart");
      pane->refresh();
      require(!pane->editingName(),"reload cancels");
      pane->selectNames({"README","Film"});
      QTimer::singleShot(0,&window,[&] {
        auto *dialog=dynamic_cast<BatchRename*>(QApplication::activeModalWidget());
        require(dialog,"batch rename");
        dialog->reject();
      });
      key(view,Qt::Key_F2);
      window.activateWindow();
      view->setFocus();
      QApplication::processEvents();
      auto draft=[&] {
        key(view,Qt::Key_F7);
        auto *line=qobject_cast<QLineEdit*>(QApplication::focusWidget());
        require(line && line->selectedText()=="New folder" && !line->actions().isEmpty(),"F7 draft");
        return line;
      };
      auto *folder=draft();
      auto permissionAction=[](QLineEdit *edit)->QAction*{
        for (auto *a:edit->actions()) if (a->objectName()=="folderPermissions") return a;
        return nullptr;
      };
      require(bool(permissionAction(folder))==pane->isRemote(),"only capable remote draft");
      folder->setText("discard");
      view->setFocus();
      require(!pane->editingName() && !QFileInfo::exists(base+"discard"),"discard on blur");
      folder=draft();
      for (auto bad:{"","..","a/b","README"}) {
        folder->setText(bad);
        key(folder,Qt::Key_Return);
        require(folder->hasFocus(),"correctable folder error");
      }
      if (pane->isRemote()) {
        auto rights=[&](QString mode){
          auto *action=permissionAction(folder);
          require(action && !action->icon().isNull(),"rights action");
          QTimer::singleShot(0,&window,[&]{
            auto *dialog=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            require(dialog && dialog->objectName()=="folderMode","rights dialog");
            dialog->setTextValue(mode);
            dialog->accept();
          });
          action->trigger();
          window.activateWindow();
          QApplication::processEvents();
          require(pane->editingName() && folder->hasFocus(),"return to draft");
        };
        folder->setText("invalid-mode");
        rights("0888");
        key(folder,Qt::Key_Return);
        require(pane->editingName() && !QFileInfo::exists(base+"invalid-mode"),"invalid mode");
        rights("0750");
        key(folder,Qt::Key_Escape);
        require(!QFileInfo::exists(base+"invalid-mode"),"cancel mode");
        for (QString name:{"mode-ok","mode-denied"}) {
          folder=draft();
          folder->setText(name);
          rights("0750");
          key(folder,Qt::Key_Return);
          require(!pane->editingName() && QFileInfo(base+name).isDir(),"server folder");
          if (name=="mode-ok") require(u8(engine::remoteFileOctal(s8(name))).endsWith("750"),"displayed rights");
        }
        folder=draft();
        folder->setText("mode-ok");
        rights("0700");
        key(folder,Qt::Key_Return);
        require(pane->editingName(),"reject existing folder");
        key(folder,Qt::Key_Escape);
        folder=draft();
      }
      folder->setText("Reise");
      key(folder,Qt::Key_Return);
      require(QFileInfo(base+"Reise").isDir() && pane->selectedItems()==QStringList{"Reise"},"folder created");
      require(pane->navigate(pane==left?root+"/left/Reise":"/Reise") && pane->setFilter("*.txt"),"empty filter");
      folder=draft();
      folder->setText("nested");
      key(folder,Qt::Key_Return);
      require(QFileInfo(base+"Reise/nested").isDir(),"filtered creation");
      pane->setFilter({});
      draft();
      pane->goUp();
      require(!pane->editingName() && !QFileInfo::exists(base+"Reise/New folder"),"navigation cancels");
      qInfo()<<"PASS folder drafts"<<pane->isRemote();
      const auto prior=gEditors;
      gEditors={{exteditor::External,s8("\""+root+"/mockeditor\""),"*.test"}};
      auto fileDraft=[&] {
        window.activateWindow();
        view->setFocus();
        pane->onActivated();
        QApplication::processEvents();
        QKeyEvent shortcut(QEvent::KeyPress,Qt::Key_F4,Qt::ShiftModifier);
        QApplication::sendEvent(view,&shortcut);
        auto *line=qobject_cast<QLineEdit*>(QApplication::focusWidget());
        require(line && line->selectedText()=="New file","Shift F4");
        return line;
      };
      const auto items=fileTemplates::items();
      require(items.size()==1 && items.first().label=="Test & Copy" && items.first().name=="copy.txt","template restart");
      const auto item=items.first();
      auto fromTemplate=[&](fileTemplates::Item source) {
        window.activateWindow();
        view->setFocus();
        pane->onActivated();
        QApplication::processEvents();
        newFileFrom(source);
        auto *line=qobject_cast<QLineEdit*>(QApplication::focusWidget());
        require(line && line->selectedText()=="copy.txt" && !QFileInfo::exists(base+"copy.txt"),"proposal only");
        return line;
      };
      key(fromTemplate(item),Qt::Key_Escape);
      auto *draftFile=fromTemplate(item);
      draftFile->setText("Film");
      key(draftFile,Qt::Key_Return);
      require(pane->editingName() && !editorTabs->count(),"template conflict");
      key(draftFile,Qt::Key_Escape);
      auto absent=item;
      absent.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
      draftFile=fromTemplate(absent);
      key(draftFile,Qt::Key_Return);
      require(!editorTabs->count() && pane->editingName(),"missing template");
      key(draftFile,Qt::Key_Escape);
      if (pane->isRemote()) {
        draftFile=fromTemplate(item);
        draftFile->setText("refused.txt");
        key(draftFile,Qt::Key_Return);
        require(!editorTabs->count() && !QFileInfo::exists(base+"refused.txt"),"no editor on failure");
        if (pane->editingName()) key(draftFile,Qt::Key_Escape);
      }
      key(fromTemplate(item),Qt::Key_Return);
      auto *opened=editorTabs->current();
      require(opened && editorTabs->count()==1 && opened->text().contains("$HOME") && opened->close(),"template editor");
      if (pane->isRemote()) require(fileTemplates::remove(item) && fileTemplates::items().isEmpty(),"remove template");
      auto *file=fileDraft();
      file->setText("discard");
      key(file,Qt::Key_Escape);
      require(!QFileInfo::exists(base+"discard") && !editorTabs->count(),"cancel file");
      file=fileDraft();
      file->setText("Film");
      key(file,Qt::Key_Return);
      require(file->hasFocus() && !editorTabs->count(),"conflict");
      key(file,Qt::Key_Escape);
      file=fileDraft();
      QFile concurrent(base+"concurrent");
      require(concurrent.open(QIODevice::NewOnly|QIODevice::WriteOnly) && concurrent.write("keep")==4,"late fixture");
      concurrent.close();
      file->setText("concurrent");
      key(file,Qt::Key_Return);
      require(concurrent.open(QIODevice::ReadOnly) && concurrent.readAll()=="keep" && !editorTabs->count(),"late conflict");
      if (pane->editingName()) key(file,Qt::Key_Escape);
      require(pane->setFilter("*.bin"),"hide new file");
      file=fileDraft();
      file->setText("notizen.txt");
      key(file,Qt::Key_Return);
      auto *editor=editorTabs->current();
      require(editor && editorTabs->count()==1 && editor->text().isEmpty(),"new internal editor");
      editor->setText("memo");
      require(editor->save() && editor->close(),"save new file");
      QFile doc(base+"notizen.txt");
      require(doc.open(QIODevice::ReadOnly) && doc.readAll()=="memo","stored contents");
      pane->setFilter({});
      file=fileDraft();
      file->setText(pane==left?"left.test":"right.test");
      key(file,Qt::Key_Return);
      for (int n=0;n<100;++n) {
        QFile log(root+"/opened");
        if (log.open(QIODevice::ReadOnly) && log.readAll().contains(pane==left?"left.test":"right.test")) break;
        QApplication::processEvents();
        QThread::msleep(10);
      }
      gEditors=prior;
      auto link=[&](QString name,QString target,bool browse,bool hard,bool cancel) {
        window.activateWindow();
        view->setFocus();
        pane->onActivated();
        pane->selectNames({"notizen.txt"});
        QApplication::processEvents();
        doNewLink();
        auto *line=qobject_cast<QLineEdit*>(window.focusWidget());
        require(line && line->selectedText()=="New link","link name");
        line->setText(name);
        key(line,Qt::Key_Return);
        QApplication::processEvents();
        auto *bar=window.focusWidget()->parentWidget();
        require(!QApplication::activeModalWidget() && bar->objectName()=="linkBar" && !QFileInfo(base+name).isSymLink(),"target bar");
        auto *edit=bar->findChild<QLineEdit*>("target");
        auto *type=bar->findChild<QCheckBox*>("hard");
        require(edit && edit->text()=="notizen.txt" && type && !type->isChecked(),"target proposal");
        if (hard) { require(type->isEnabled(),"hard links"); type->setChecked(true); }
        if (browse) {
          QTimer ready;
          QObject::connect(&ready,&QTimer::timeout,bar,[&] {
            auto *picker=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            if (!picker) return; // SFTP listing may process events before the picker opens
            ready.stop();
            auto *list=picker->findChild<QListWidget*>("linkChoices");
            require(list && list->findItems(target,Qt::MatchExactly).size()==1,"browse target");
            list->setCurrentItem(list->findItems(target,Qt::MatchExactly).first());
            picker->findChild<QPushButton*>("dialogOk")->click();
          });
          ready.start(10);
          bar->findChild<QPushButton*>("browseLink")->click();
          require(edit->text()==QDir(pane->path()).filePath(target),"absolute path");
        } else if (name=="manual") edit->setText(target);
        else {
          auto pick=[&](QString item) {
            int row=0;
            for (auto &entry:pane->entries()) {
              if (u8(entry.name)==item) break;
              ++row;
            }
            require(row<int(pane->entries().size()),"clickable target");
            auto index=view->model()->index(row,0);
            view->scrollTo(index);
            auto *port=view->viewport();
            const auto pos=view->visualRect(index).center();
            for (auto step:{QEvent::MouseButtonPress,QEvent::MouseButtonRelease}) {
              QMouseEvent event(step,QPointF(pos),QPointF(port->mapToGlobal(pos)),Qt::LeftButton,
                                step==QEvent::MouseButtonPress?Qt::LeftButton:Qt::NoButton,Qt::NoModifier);
              QApplication::sendEvent(port,&event);
            }
          };
          pick("Reise");
          require(edit->text()==(hard?"notizen.txt":QDir(pane->path()).filePath("Reise")),"directory eligibility");
          pick("Film");
          pick(target);
          require(edit->text()==QDir(pane->path()).filePath(target) && pane->selectedItems()==QStringList{target},"changed target");
          pane->changeSort(0,true);
          require(edit->text()==QDir(pane->path()).filePath(target),"stable target after sort");
        }
        if (cancel) key(view,Qt::Key_Escape);
        else if (name=="clicked") key(view,Qt::Key_Return);
        else bar->findChild<QPushButton*>("createLink")->click();
        require(!bar->isVisible(),"link mode ended");
        QFileInfo info(base+name);
        if (cancel) require(!info.isSymLink() && !info.exists(),"link cancelled");
        else {
          require(pane->selectedItems()==QStringList{name},"link selected");
          if (!hard) require(info.isSymLink() && info.canonicalFilePath()==QFileInfo(base+target).canonicalFilePath(),"symlink");
          else require(info.isFile() && !info.isSymLink(),"hard link");
        }
      };
      link("cancel-link","notizen.txt",false,false,true);
      link("manual","notizen.txt",false,false,false);
      link("browsed","Reise",true,false,false);
      link("clicked","notizen.txt",false,false,false);
      link("folder-link","Reise",false,false,false);
      if (pane==left) link("hard","notizen.txt",false,true,false);
      qInfo()<<"PASS link clicks, switch, sort, confirmation and escape"<<pane->isRemote();
      qInfo()<<"PASS link draft, browse, manual, cancel"<<pane->isRemote();
      qInfo()<<"PASS new file, save and external editor"<<pane->isRemote();
      qInfo()<<"PASS rename selection, typing, cancel, context and F2"<<pane->isRemote();
    }
  };
