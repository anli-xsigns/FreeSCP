  auto cloudFixture=[](cloudPanel::Panel &b,auto test){
    using syncTest::require;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    portable::root=root+"/private";
    auto wait=[&]{
      QElapsedTimer timer;timer.start();
      while(b.busy && timer.elapsed()<12000) QCoreApplication::processEvents(QEventLoop::AllEvents,20);
      require(!b.busy,"cloud timeout");
    };
    QUrl login;
    b.open=[&](QUrl url){login=url;return true;};
    b.app->setText(b.dropbox()?"fixture":"fixture.apps.googleusercontent.com");
    auto reply=[&](QString code,bool valid=true){
      QUrlQuery q(login);
      require(q.queryItemValue("code_challenge_method")=="S256" &&
              q.queryItemValue("code_challenge").size()==43,"PKCE");
      QTcpSocket s;
      s.connectToHost(QHostAddress::LocalHost,b.auth.listener.serverPort());
      require(s.waitForConnected(1000),"callback");
      auto state=valid?q.queryItemValue("state").toUtf8():QByteArray("invalid");
      s.write("GET /?code="+code.toUtf8()+"&state="+state+" HTTP/1.1\r\nHost: localhost\r\n\r\n");
      s.flush();
      QElapsedTimer timer;timer.start();
      while (!s.bytesAvailable() && timer.elapsed()<1000) QCoreApplication::processEvents();
      require(s.readAll().contains(valid?"200 OK":"400 Bad"),"callback state");
    };
    auto sign=[&](QString code){
      b.secret->setText("PRIVATE-SECRET");b.signIn();reply(code);wait();
    };
    b.secret->setText("PRIVATE-SECRET");b.signIn();reply("foreign",false);b.cancel();
    require(!b.auth.listener.isListening() && b.token.isEmpty(),"cancel callback");
    sign("owner");require(!b.user.isEmpty() && !b.rows.empty(),"identity and list");
    b.remember();require(b.saved->count()>=2,"profile");
    b.show();
    for(int width:{820,540}) {
      b.resize(width,620);QCoreApplication::processEvents();
      auto path=qEnvironmentVariable("DASH_SHOT");
      if(!path.isEmpty()) b.grab().save(path+QString::number(width)+".png");
    }
    test(root,wait);
    b.disconnectAccount();require(b.token.isEmpty() && b.rows.empty(),"disconnect");
    sign("other");require(b.user.isEmpty() && b.token.isEmpty(),"account binding");
  };
  uiCmd["gcs-test"]=[&](const QStringList &){
    using syncTest::require;
    cloudPanel::Bucket b;
    b.project->setText("optional");b.bucket->setText("first");b.root->setText("dir/");
    cloudFixture(b,[&](QString root,auto wait){
      require(b.rows.size()==2 && b.rows[0].folder && b.cursor=="more","prefix");
      b.more->click();wait();require(b.rows.size()==3 && b.rows.last().name=="Ä #+.txt","page two");
      auto obj=b.rows.last();
      b.enqueue("get",[&]{b.get(obj,root+"/out",{});});
      b.enqueue("put",[&]{b.put(root+"/new",{});});wait();
      require(b.queue->topLevelItem(1)->text(1)=="Completed","upload");
      b.enqueue("race",[&]{b.put(root+"/"+obj.name,obj);});wait();
      require(b.status->text().contains("changed"),"race");
      b.enqueue("delete",[&]{b.erase(obj);});wait();
      require(b.status->text().contains("changed"),"stale delete");
      b.enqueue("delete",[&]{b.erase(b.rows[1]);});wait();
      require(b.status->text()=="Completed","delete");
      b.browse("dir/denied/");wait();require(b.status->text()=="Access denied","denied");
      b.browse("dir/");b.cancel();require(b.status->text()=="Cancelled","cancel");
      b.browse("dir/expired/");wait();require(b.user.isEmpty() && b.status->text().contains("expired"),"expiry");
      require(b.saved->itemData(1).toStringList().mid(1,3)==QStringList{"optional","first","dir/"},"saved scope");
    });
    cloudPanel::Bucket other;other.bucket->setText("second");other.root->setText("dir/");
    cloudFixture(other,[&](QString root,auto wait){
      auto obj=other.rows.last();other.enqueue("second",[&]{other.get(obj,root+"/second",{});});wait();
    });
    qInfo()<<"PASS GCS: scope, paging, Unicode, queue, conflict, deletion, denial, expiry, cancellation and account binding";
  };
  uiCmd["gdrive-test"]=[&](const QStringList &){
    using syncTest::require;
    cloudPanel::Drive b;b.root->setText("start");
    cloudFixture(b,[&](QString root,auto wait){
      b.more->click();wait();
      require(b.rows.size()==5 && b.rows[0].name==b.rows[1].name && b.rows[1].id=="two","duplicates");
      require(!b.rows[2].folder && !b.rows[2].downloadable && !b.rows[3].downloadable,"shortcut and no export");
      require(b.rows[4].formats.contains("application/pdf"),"export options");
      b.enqueue("binary",[&]{b.get(b.rows[1],root+"/out",{});});
      b.enqueue("export",[&]{b.get(b.rows[4],root+"/pdf","application/pdf");});wait();
      b.enqueue("cancel",[&]{b.get(b.rows[4],root+"/cancel","application/pdf");});b.cancel();
      b.enqueue("upload",[&]{b.put(root+"/new",{});});
      b.enqueue("mkdir",[&]{b.edit({},"folder");});
      b.enqueue("rename",[&]{b.edit(b.rows[1],"renamed");});
      b.enqueue("trash",[&]{b.erase(b.rows[0]);});wait();
      require(b.status->text()=="Completed","mutations");
      b.enqueue("conflict",[&]{b.edit({},"taken");});wait();
      require(b.status->text().contains("changed"),"conflict");
      b.browse("forbidden");wait();require(b.rows.empty() && b.status->text()=="Access denied","no fallback");
      cloudPanel::Drive restart;restart.saved->setCurrentIndex(1);restart.saved->activated(1);
      require(restart.initial()=="start","restore folder");
    });
    qInfo()<<"PASS Google Drive: object IDs, paging, shortcut, export, transfer, folder, rename, trash, conflict and restart";
  };
  uiCmd["dbx-test"]=[&](const QStringList &){
    using syncTest::require;
    cloudPanel::Dropbox b;
    cloudFixture(b,[&](QString root,auto wait){
      require(b.cursor=="page2","cursor");b.more->click();wait();
      require(b.rows.size()==3 && b.rows[1].name=="Ä #+.txt","unicode page");
      auto file=b.rows[1];
      b.enqueue("get",[&]{b.get(file,root+"/out",{});});
      b.enqueue("mkdir",[&]{b.edit({},"folder");});
      b.enqueue("rename",[&]{b.edit(b.rows[0],"Case");});
      b.enqueue("small",[&]{b.put(root+"/new",{});});
      b.enqueue("large",[&]{b.put(root+"/large",{});});wait();
      require(b.status->text()=="Completed","uploads");
      b.enqueue("revision",[&]{b.put(root+"/"+file.name,file);});wait();
      require(b.status->text().contains("changed"),"stale revision");
      b.enqueue("delete",[&]{b.erase(file);});wait();require(b.status->text()=="Completed","delete");
      b.enqueue("cancel",[&]{b.edit({},"pause");});
      QElapsedTimer timer;timer.start();
      while(!b.resumeAt && timer.elapsed()<2000) QCoreApplication::processEvents();
      require(b.resumeAt>0,"throttle");b.cancel();
      b.enqueue("retry",[&]{b.edit({},"pause");});wait();
      require(b.status->text()=="Completed","retry");
      b.enqueue("limit",[&]{b.edit({},"limit");});wait();
      require(b.status->text().contains("429"),"bounded retry");
      cloudPanel::Dropbox restart;restart.saved->setCurrentIndex(1);restart.saved->activated(1);
      require(restart.app->text()=="fixture" && restart.app->isReadOnly() && restart.initial().isEmpty(),"saved scope");
      restart.app->setText("another");restart.signIn();
      require(!restart.busy && !restart.auth.listener.isListening(),"scope substitution");
    });
    qInfo()<<"PASS Dropbox: scope, cursor, Unicode, case rename, CRUD, revision, chunks, throttle, cancel and retry cap";
  };
