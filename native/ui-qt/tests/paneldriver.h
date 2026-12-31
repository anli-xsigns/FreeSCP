  uiCmd["servers-test"]=[&](const QStringList &args) {
    using syncTest::require;
    QList<int> tabs;
    for (int i : {0,1}) {
      engine::ConnectOptions options;
      options.host = "127.0.0.1";
      options.port = qgetenv("TEST_PORTS").split(',').at(i).toInt();
      options.user = "test";
      options.password = qgetenv("TEST_PASS").split(',').at(i).toStdString();
      options.protocol = engine::Protocol::Sftp;
      require(connectWith(options),"open session");
      tabs.append(tabBar->currentIndex());
      tabBar->setTabText(tabs.last(),"Same");
    }
    openServerSearch();
    require(serverFinder && serverFinder->servers->topLevelItemCount()==2,"two sessions");
    auto &d=*serverFinder;
    auto row=[&](int i){return d.servers->topLevelItem(i);};
    int a=tabSessions[tabs[0]].sessionId,b=tabSessions[tabs[1]].sessionId;
    auto wait=[&]{
      QElapsedTimer clock;
      clock.start();
      while (d.running() && clock.elapsed()<15000) {
        QApplication::processEvents();
        QThread::msleep(5);
      }
      require(!d.running(),"search timeout");
    };
    auto run=[&]{d.begin();wait();};
    d.paths[a]->setText("/scope");
    d.paths[b]->setText("/scope");
    row(0)->setCheckState(0,Qt::Checked);
    if (args.first()=="contents") {
      const auto root=qEnvironmentVariable("SYNC_ROOT");
      row(1)->setCheckState(0,Qt::Checked);
      d.mask->setText("*.txt");
      d.filters.text->setText("Grüße");
      d.filters.limit->setText("1");
      auto confirm=[&](bool yes) {
        QTimer::singleShot(0,&d,[yes]{
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          syncTest::require(box,"content consent");
          box->button(yes?QMessageBox::Yes:QMessageBox::Cancel)->click();
        });
        d.begin();
      };
      confirm(false);
      require(!d.running() && d.workers().isEmpty(),"refusal");
      QFile marker(root+"/allowed");
      require(marker.open(QIODevice::WriteOnly),"allow");
      marker.close();
      confirm(true);
      wait();
      int hits=0,binary=0,large=0,failed=0;
      QSet<int> seen;
      QTreeWidgetItem *last=nullptr;
      for (int i=0;i<d.results->topLevelItemCount();++i) {
        auto *item=d.results->topLevelItem(i);
        auto line=item->text(2).toInt();
        if (line) {
          require(item->text(1)=="/scope/match.txt" && (line==2 || line==3) &&
                  item->text(3).size()<=160 && item->text(3).contains("Grüße"),"excerpt");
          seen.insert(item->data(0,Qt::UserRole).toInt());
          if (line==3) last=item;
          ++hits;
        } else {
          binary+=item->text(3)==FscText::tr("Binary or invalid UTF-8");
          large+=item->text(3)==FscText::tr("Too large");
          failed+=item->text(3)==FscText::tr("Unreadable");
        }
      }
      qInfo()<<"counts"<<hits<<binary<<large<<failed;
      require(hits==4 && seen.size()==2 && binary==2 && large==2 && failed==1,"two servers and skips");
      require(last && d.focusHit(last) && visibleSession()==last->data(0,Qt::UserRole).toInt(),"line jump");
      auto *editor=editorTabs->current();
      auto *text=editor?editor->findChild<QPlainTextEdit*>():nullptr;
      require(text && text->textCursor().blockNumber()==2 && editor->close(),"line in editor");
      d.paths[b]->setText("/cancel");
      d.filters.limit->setText("9");
      row(0)->setCheckState(0,Qt::Unchecked);
      QTimer cancelRead;
      QObject::connect(&cancelRead,&QTimer::timeout,&d,[&] {
        if (QFile::exists(root+"/streaming")) {
          d.stopAll();
          cancelRead.stop();
        }
      });
      cancelRead.start(1);
      confirm(true);
      wait();
      require(!cancelRead.isActive() && d.workers().first()->stop && !d.results->topLevelItemCount(),"content cancellation");
      d.close();
      qInfo("PASS server contents");
      return;
    }
    d.mask->setText("sub");
    d.filters.kind->setCurrentIndex(2);
    row(0)->setCheckState(0,Qt::Checked);
    run();
    require(d.results->topLevelItemCount()==1 && d.results->topLevelItem(0)->text(1)=="/scope/sub","folder by name");
    d.mask->setText("*.txt");
    d.filters.kind->setCurrentIndex(1);
    d.filters.low->setText("4");
    d.filters.high->setText("6");
    d.filters.first->setText("2020-01-01");
    d.recursive->setChecked(false);
    run();
    require(d.results->topLevelItemCount()==1 && d.workers().size()==1,"selected nonrecursive filters");
    d.recursive->setChecked(true);
    row(1)->setCheckState(0,Qt::Checked);
    run();
    require(d.results->topLevelItemCount()==4,"recursive");
    for (int i=0;i<4;++i) {
      auto *hit=d.results->topLevelItem(i);
      auto path=hit->text(1);
      require(d.focusHit(hit) && visibleSession()==hit->data(0,Qt::UserRole).toInt() &&
              right->path()==QFileInfo(path).path() && right->selectedItems()==QStringList{"same.txt"},"session jump");
    }
    d.paths[b]->setText("/denied");
    run();
    require(d.results->topLevelItemCount()==2 && d.workers().last()->errors,"isolated failure");
    auto *hit=d.results->topLevelItem(0);
    hit->setData(0,Qt::UserRole,-1);
    require(!d.focusHit(hit),"expired session");
    d.paths[b]->setText("/slow");
    d.begin();
    qobject_cast<QPushButton*>(d.servers->itemWidget(row(1),3))->click();
    wait();
    require(d.workers().last()->stop && d.results->topLevelItemCount()==2,"stop one");
    d.begin();
    d.stopAll();
    wait();
    require(d.workers().first()->stop && d.workers().last()->stop,"stop all");
    d.close();
    qInfo("PASS multi-server search");
  };
  uiCmd["colors-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const bool create=args.first()=="create";
    if (create) {
      auto rules=fileColors::load();
      require(rules.isEmpty(),"no rules");
      QTimer::singleShot(0,&window,[&]{
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(d && d->objectName()=="colorRules","settings editor");
        auto click=[&](QString id){ d->findChild<QPushButton*>(id)->click(); };
        auto *mask=d->findChild<QLineEdit*>("colorMask");
        auto *color=d->findChild<QComboBox*>("ruleColor");
        auto set=[&](QString value,int id){
          mask->setText(value);mask->textEdited(value);
          color->setCurrentIndex(id-1);color->activated(id-1);
        };
        auto *ok=d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        click("addRule");set("* | * | *",1);ok->click();
        require(d->isVisible(),"invalid mask rejected");
        set("*.log",1);
        click("addRule");set("error*.log",4);click("upRule");
        click("addRule");set("*.sql",3);
        click("addRule");set("cache/",5);
        click("addRule");set("*",2);click("removeRule");
        ok->click();
      });
      fileColors::edit(&window,rules);
      require(rules.size()==4 && rules[0].color==4,"editor order");
      fileColors::save(rules);
    }
    require(fileColors::load().size()==4,"saved colors");
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.user="test";o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    require(connectWith(o),"test SFTP");
    left->navigate(root+"/local");
    for (auto *pane:{left,right}) {
      auto index=[&](QString name){
        auto *m=pane->view()->model();
        for (int i=0;i<m->rowCount();++i) if (m->index(i,0).data()==name) return m->index(i,0);
        return QModelIndex();
      };
      auto rule=[&](QString name){return index(name).data(FileNameDelegate::Rule).toInt();};
      require(rule("error.log")==4 && rule("a.log")==1 && rule("data.sql")==3 &&
              rule("cache")==5 && rule("other")==0 && rule("x.txt")==0,"ordered rules");
      pane->selectNames({"error.log"});
      pane->setMark(2);
      require(rule("error.log")==0 && index("error.log").data(FileNameDelegate::Mark)==2,"manual priority");
      pane->setMark(0);
      require(rule("error.log")==4,"fallback");
      for (auto base:{QColor("#fafafa"),QColor("#252525")}) {
        QStyleOptionViewItem opt;
        opt.palette.setColor(QPalette::Base,base);
        for (int id=1;id<=5;++id) {
          const auto fg=fileColors::luminance(fileColors::ink(id,base))+.05;
          const auto bg=fileColors::luminance(base)+.05;
          require(std::max(fg,bg)/std::min(fg,bg)>=4.5,"contrast");
        }
        opt.state|=QStyle::State_Selected;
        require(FileNameDelegate::ruleStyle(opt,index("error.log")).palette==opt.palette,"selection palette");
      }
      if (create) {
        QString why;
        if (pane==left) require(QFile::rename(root+"/local/x.txt",root+"/local/x.log"),"local rename");
        else {
          std::string error;
          require(engine::remoteRename("x.txt","x.log",&error),"remote rename");
        }
        pane->refresh();
      }
      require(rule("x.log")==1,"refresh");
    }
    qInfo()<<"PASS color rules"<<args.first();
  };
#include "cloudfixtures.h"
  uiCmd["azure-test"]=[&](const QStringList &){
    using syncTest::require;
    using namespace azure;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    portable::root=root+"/private";
    Browser b;
    auto wait=[&]{
      QElapsedTimer timer;timer.start();
      while ((b.busy || !b.pending.empty()) && timer.elapsed()<5000)
        QCoreApplication::processEvents(QEventLoop::AllEvents,25);
      require(!b.busy && b.pending.empty(),"queue timeout");
    };
    auto login=[&](QString token){
      b.sas->setText("sig="+token);b.begin();wait();
    };
    b.account->setText("fixture");b.bucket->setText("one");b.start->setText("docs");
    require(remember(b.choice()) && profiles().first().root=="docs/","profile");
    login("PRIVATE-SAS&comp=delete");require(b.client.token.isEmpty(),"unexpected SAS parameters");
    login("expired");require(b.entries.isEmpty() && b.status->text().contains("denied"),"expiry");
    login("PRIVATE-SAS");
    require(b.entries.size()==2 && b.more->isEnabled(),"first page");
    b.list(b.prefix,true);wait();
    require(b.entries.size()==3 && !b.more->isEnabled(),"marker");
    auto entry=b.entries[1];
    b.list(b.entries.first().key);wait();
    require(b.entries.size()==1 && b.entries.first().key=="docs/sub/report","folder");
    b.list("docs/");wait();
    auto path=root+"/data";
    b.enqueue(Download,entry,path);wait();
    require(b.jobs.last().failed && !QFileInfo::exists(path),"short body");
    b.retry(0);wait();
    QByteArray bytes;
    require(!b.jobs[0].failed && readFile(path,bytes) && bytes==QByteArray("a\0b",3),"binary retry");
    b.enqueue(Upload,entry,path);wait();require(b.jobs.last().failed,"read only");
    b.readonly->setChecked(false);
    b.confirm=[](QString){return false;};
    b.enqueue(DeleteBlob,entry);wait();require(b.jobs.last().failed,"declined");
    b.confirm=[](QString){return true;};
    b.enqueue(Upload,{"docs/new #+.txt",{},{}},path);
    b.enqueue(Upload,{"docs/empty",{},{}},root+"/empty");
    wait();require(!b.jobs[3].failed && !b.jobs[4].failed,"queue uploads");
    b.enqueue(Download,{"docs/empty","\"v1\"","0"},root+"/zero");wait();
    require(!b.jobs.last().failed && QFileInfo(root+"/zero").size()==0,"zero");
    b.enqueue(Upload,entry,path);wait();require(b.jobs.last().failed,"race");
    b.retry(6);wait();require(b.jobs[6].failed,"changed on retry");
    b.enqueue(Upload,{"docs/denied",{},{}},path);wait();require(b.jobs.last().failed,"permissions");
    b.enqueue(DeleteBlob,{"docs/empty","\"v1\"","0"});wait();require(!b.jobs.last().failed,"deleted");
    b.enqueue(Upload,{"docs/new #+.txt",{},{}},path);wait();require(!b.jobs.last().failed,"overwrite");
    b.show();
    for (int width:{540,850}) {
      b.resize(width,720);QCoreApplication::processEvents();
      b.grab().save(qEnvironmentVariable("DASH_SHOT")+"/azure"+QString::number(width)+".png");
    }
    b.hide();
    Browser other;
    other.account->setText("fixture");other.bucket->setText("two");other.start->setText("docs");
    other.sas->setText("sig=PRIVATE-SAS");other.begin();
    QElapsedTimer timer;timer.start();
    while (other.busy && timer.elapsed()<5000) QCoreApplication::processEvents();
    require(other.entries.size()==1 && other.entries.first().bytes=="9","container isolation");
    require(!safeKey("a/../b") && !Profile{"bad.invalid","one",""}.valid(),"endpoint");
    qInfo()<<"PASS scoped profile, expiry, paging, folders, binary, empty, interruption, retry, race, denial and deletion";
  };
  uiCmd["nextcloud-test"]=[&](const QStringList &){
    using syncTest::require;
    portable::root=qEnvironmentVariable("SYNC_ROOT")+"/private";
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.user="alpha";o.port=qEnvironmentVariableIntValue("NC_PORT");
    o.password=qgetenv("NC_SECRET").toStdString();o.protocol=engine::Protocol::WebDav;
    auto name=qEnvironmentVariable("NC_PATH");
    bool unlocked=true;
    nextcloud::Dialog d;
    auto &s=d.service;
    require(s.init(o,"/remote.php/dav/files/alpha/"+name,[&]{return unlocked;}),"init");
    d.reload();
    require(s.supported && s.trash && d.file.owner=="alpha","discover");
    require(s.favorite(true) && s.inspect(s.path).favorite=="1","favorite");
    nextcloud::Service other;
    o.user="beta";
    require(other.init(o,"/remote.php/dav/files/beta/"+name,[]{return true;}) &&
      other.discover() && other.inspect(other.path).favorite=="0","separate");
    require(s.favorite(false) && s.inspect(s.path).favorite=="0","unfavorite");
    d.reload();
    require(d.create->isEnabled(),"share enabled");
    auto expires=QDate::currentDate().addDays(3);
    require(s.create(d.file,qEnvironmentVariable("NC_PWD"),expires),"create");
    d.reload();
    require(d.urls->topLevelItemCount()==1,"list");
    auto *url=d.urls->topLevelItem(0);
    require(url->text(1)==expires.toString(Qt::ISODate) && (url->text(2)=="1" || url->text(2)=="17"),"rights expiry");
    nextcloud::Service publicDav;
    publicDav.server=s.server;
    auto token=QUrl(url->text(0)).fileName().toUtf8();
    publicDav.authorization="Basic "+(token+":invalid").toBase64();
    require(publicDav.send("GET","/public.php/webdav").status!=200,"password required");
    publicDav.authorization="Basic "+(token+":"+qgetenv("NC_PWD")).toBase64();
    require(publicDav.send("GET","/public.php/webdav").body=="original","public read");
    require(publicDav.send("PUT","/public.php/webdav","forbidden").status!=204 &&
            s.send("GET",s.files()+s.path).body=="original","public write denied");
    require(s.revoke(d.file,url->data(0,Qt::UserRole).toLongLong()),"revoke");
    d.reload();
    require(d.urls->topLevelItemCount()==0 && publicDav.send("GET","/public.php/webdav").status!=200,"revoked");
    auto path=s.files()+s.path;
    require(s.send("DELETE",path,{},d.file.etag.toUtf8()).status==204,"one native deletion");
    d.reload();
    QList<nextcloud::Deleted> rows;
    for (auto row:d.deleted) if (row.original==s.path) rows.append(row);
    require(rows.size()==1,"single native entry");
    auto row=rows.first();
    unlocked=false;
    require(!s.restore(row),"production");
    unlocked=true;
    QSettings().setValue(protectedPaths::key(true),QVariantMap{{path,true}});
    require(!s.restore(row),"path lock");
    QSettings().remove(protectedPaths::key(true));
    require(s.send("PUT",path,"conflict").status==201 && !s.restore(row) &&
            s.send("GET",path).body=="conflict","collision");
    require(s.send("MOVE",path,{},{},path+".other").status==201,"clear conflict");
    d.show();
    for (int width:{540,850}) {
      d.resize(width,560);QCoreApplication::processEvents();
      d.grab().save(qEnvironmentVariable("DASH_SHOT")+"/nc"+QString::number(width)+".png");
    }
    d.hide();
    require(s.restore(row) && s.send("GET",path).body=="original","restore");
    require(!s.restore(row),"no replay");
    o.port=qEnvironmentVariableIntValue("PLAIN_PORT");
    nextcloud::Service plain;
    require(plain.init(o,"/remote.php/dav/files/beta/"+name,[]{return true;}) &&
      !plain.discover() && !plain.restore(row) && !plain.favorite(true),"no fallback");
    qInfo()<<"PASS two accounts, favorite, password link, expiry, revoke, native trash, conflict, locks, restore and plain DAV";
  };
  uiCmd["onedrive-test"]=[&](const QStringList &){
    using syncTest::require;
    namespace d=cloudDrive;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    portable::root=root+"/private";
    d::Browser b;
    auto wait=[&]{
      QElapsedTimer timer;timer.start();
      while (b.busy && timer.elapsed()<6000) QCoreApplication::processEvents(QEventLoop::AllEvents,20);
      require(!b.busy,"drive timeout");
    };
    QUrl login;
    b.open=[&](QUrl url){login=url;return true;};
    b.app->setText("11111111-2222-3333-4444-555555555555");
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
    b.signIn();reply("private",false);
    require(!b.current.valid() && d::profiles().isEmpty(),"foreign login");
    b.stop();require(!b.auth.listener.isListening(),"cancel");
    b.signIn();reply("private");wait();
    require(b.current.drive=="private" && b.entries.size()==2 && !b.next.isEmpty(),"personal");
    b.remember->click();require(d::profiles().size()==1,"save");
    b.list(true);wait();require(b.entries.size()==3 && b.next.isEmpty(),"pagination");
    auto report=b.entries[0];
    b.parents.append(b.entries[1]);b.list();wait();
    require(b.entries.size()==1 && b.entries[0].name=="nested","navigate");
    b.parents.clear();b.list();wait();
    b.modify({},"test");wait();require(b.entries.size()==3,"mkdir");
    b.confirm=[](QString){return true;};
    b.modify(b.entries.last(),"renamed");wait();require(b.entries.last().name=="renamed","rename");
    b.confirm=[](QString){return false;};
    b.modify(b.entries.last(),{},true);require(!b.busy && b.entries.size()==3,"declined");
    b.confirm=[](QString){return true;};
    b.modify(b.entries.last(),{},true);wait();require(b.entries.size()==2,"delete");
    b.download(report,root+"/local");wait();
    require(!QFileInfo::exists(root+"/local"),"broken download");
    b.download(report,root+"/local");wait();
    QFile file(root+"/local");require(file.open(QFile::ReadOnly) && file.readAll()=="private","download");
    for (auto name:{"tiny","multi"}) {
      b.upload(root+"/"+name);wait();
      require(b.history->topLevelItem(b.history->topLevelItemCount()-1)->text(2)=="Done","upload");
    }
    b.upload(root+"/tiny");wait();
    require(b.status->text().contains("409"),"duplicate");
    b.show();
    for (int width:{550,820}) {
      b.resize(width,600);QCoreApplication::processEvents();
      b.grab().save(qEnvironmentVariable("DASH_SHOT")+"/drive"+QString::number(width)+".png");
    }
    b.hide();b.leave();
    b.saved->setCurrentIndex(1);
    b.signIn();reply("business");wait();require(!b.current.valid(),"mismatched login");
    b.saved->setCurrentIndex(0);b.app->setText("11111111-2222-3333-4444-555555555555");
    b.signIn();reply("business");wait();
    require(b.current.drive=="business" && b.entries[0].name==report.name,"same name");
    b.download(b.entries[0],root+"/corp");wait();
    QFile corp(root+"/corp");require(corp.open(QFile::ReadOnly) && corp.readAll()=="business","drive bound");
    b.modify({},"forbidden");wait();require(b.status->text().contains("403"),"rights");
    b.modify({},"expired");wait();require(b.status->text().contains("expired"),"expiry");
    b.leave();require(!b.current.valid() && b.entries.isEmpty(),"disconnect");
    qInfo()<<"PASS state, cancel, profile binding, pagination, navigation, mutations, downloads, multipart, collision, denial and expiry";
  };
  uiCmd["deploy-multi-test"]=[&](const QStringList &) {
    using syncTest::require;
    namespace m=deployment::multi;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    portable::root=root+"/private";
    QList<m::Connection> connections;
    QList<m::Destination> all;
    transfer::Limits limits;
    limits.global=2;
    for (int i=0;i<3;++i) {
      engine::ConnectOptions o;
      o.host="127.0.0.1";o.user="test";o.port=qgetenv("TEST_PORTS").split(',')[i].toInt();
      auto name=QString("Web%1").arg(i);
      require(saveSite(name,o) && siteMetadata(name,o),"site");
      o.password=qgetenv("TEST_PASS").split(',')[i].toStdString();
      require(connectWith(o),"session");
      auto site=u8(o.siteId);
      deployment::Profile p{{},"Website",root+"/project",site,deployment::fingerprint(o),"/target",{},"",i,1};
      if (qEnvironmentVariableIsSet("CHECK_HTTP")) {
        p.checks.files=QString::fromLatin1(editguard::digest("new"))+"  index\nkeep";
        p.checks.url=qEnvironmentVariable("CHECK_HTTP")+"/ok";
        p.checks.seconds=1;
      }
      require(deployment::store(p),"profile");
      connections.append({site,p.endpoint,transfer::serverKey(Endpoint{o.host,o.user,o.port}),visibleSession()});
      all<<m::Destination{p,connections.last()};
    }
    require(!m::prepare(all),"production denied");
    production::grant(all.last().profile.site,all.last().connection.session,10);
    auto copy=all;
    copy[1]=copy[0];
    require(!m::prepare(copy),"duplicate");
    limits.servers.insert(transfer::Limits::key(copy.first().connection.server),1);
    require(m::wave(copy,0,limits,true)==1 && m::wave(all,0,limits,true)==2 &&
            m::wave(all,0,limits,false)==1,"limits");
    require(m::prepare(all),"prepare");
    {
      m::Dialog view(&window,connections,limits);
      view.show();
      for (int i=0;i<3;++i) view.tree->topLevelItem(i)->setCheckState(0,Qt::Checked);
      for (auto *button:view.findChildren<QPushButton*>()) if (button->text()==FscText::tr("Preview")) button->click();
      require(view.tree->topLevelItem(0)->childCount()>0,"target overview");
      auto dir=qEnvironmentVariable("DASH_SHOT");
      if (!dir.isEmpty()) for (int width:{960,580}) {
        view.resize(width,540);
        view.grab().save(dir+"/multi"+QString::number(width)+".png");
      }
      view.close();
    }
    if (qEnvironmentVariableIsSet("CHECK_HTTP")) {
      auto base=qEnvironmentVariable("CHECK_HTTP");
      require(!deployment::Checks{"../escape"}.valid() &&
        !deployment::Checks{{},"https://name@example.invalid/path"}.valid() &&
        !deployment::Checks{{},base+"?key=bad"}.valid(),"invalid check");
      auto &p=all.first().profile;
      p.checks.url=base+"/fail";
      require(deployment::store(p) && m::prepare(all),"change approved URL");
      require(!m::run(all,limits,false) && all[1].status==FscText::tr("Skipped") &&
        all[0].status.contains("503"),"failed health gate");
      auto file=root+"/0/right/target/index";
      auto time=QFileInfo(file).metadataChangeTime();
      m::Session firstSession(connections.first().session);
      auto check=[&](QString path,QString url) {
        p.checks.url=base+url;
        p.checks.files=path;
        require(deployment::store(p),"save checks");
        auto plan=deployment::scan(p,connections.first().session);
        deployment::history::Record log(p,{});
        return deployment::verify(plan,log);
      };
      require(check("missing","/ok").contains(FscText::tr("Missing file")),"missing");
      require(check(QString(64,'0')+"  index","/ok").contains(FscText::tr("Checksum mismatch")),"hash");
      require(check("index","/slow").contains(FscText::tr("Timeout")),"timeout");
      require(check("index","/redirect").contains("302"),"no redirect");
      require(check(QString::fromLatin1(editguard::digest("new"))+"  index","/ok").isEmpty(),"recheck");
      deployment::Preview review(&window,p,connections.first().session);
      review.show();
      auto dir=qEnvironmentVariable("DASH_SHOT");
      if (!dir.isEmpty()) for (int width:{850,540}) {
        review.resize(width,630);
        review.grab().save(dir+"/health"+QString::number(width)+".png");
      }
      for (auto *b:review.findChildren<QPushButton*>()) if (b->text()==FscText::tr("Recheck only")) b->click();
      require(review.findChild<QLabel*>("deployResult")->text()==FscText::tr("OK") &&
          QFileInfo(file).metadataChangeTime()==time,"recheck only");
      review.close();
      require(QFile::remove(root+"/1/.write-fail"),"allow");
      require(m::prepare(all) && m::run(all,limits,false),"all healthy");
      int logged=0;
      for (auto id:deployment::history::ids()) {
        auto results=QSettings().value(deployment::history::key(id)+"checks").toStringList();
        for (auto &line:results) if (QDateTime::fromString(line.section(' ',0,0),Qt::ISODateWithMs).isValid()) ++logged;
      }
      require(logged>=18 && QFileInfo(file).metadataChangeTime()==time,"timestamped checks");
      qInfo()<<"PASS missing, checksum, timeout, status, no redirect, stop, recheck and three targets";
      return;
    }
    auto first=root+"/0/right/target/index";
    require(!m::run(all,limits,false) && all[0].success && !all[1].success &&
      all[2].status==FscText::tr("Skipped"),"stop after failure");
    auto modified=QFileInfo(first).metadataChangeTime();
    require(QFile::remove(root+"/1/.write-fail"),"retry");
    QList<m::Destination> retry{all[1],all[2]};
    require(m::prepare(retry),"fresh retry");
    bool ok=m::run(retry,limits,true);
    for (auto &d:retry) qInfo()<<d.status;
    require(ok && modified==QFileInfo(first).metadataChangeTime(),"parallel retry");
    require(m::prepare(all) && all[0].changes.empty() && all[1].changes.empty() && all[2].changes.empty(),"inventory");
    require(engine::activeSessionId()==visibleSession(),"session restored");
    qInfo()<<"PASS multi deployment, limits, duplicate, production, stop, retry and inventory";
  };
  uiCmd["deploy-history-test"]=[&](const QStringList &args) {
    using syncTest::require;
    namespace h=deployment::history;
    auto root=qEnvironmentVariable("SYNC_ROOT");
    QSettings db;
    if (args.first()=="seed") {
      deployment::Profile p{"one","Website",root+"/repo","site","digest","/var/www",{},"",1};
      {
        h::Record good(p,{"a","b"});
        good.update("backup","fixture");
        good.verified();good.verified();good.outcome=h::Complete;
      }
      QFile f(root+"/repo/a");
      require(f.open(QIODevice::Append) && f.write("SECRET-CONTENT")==14,"fixture");
      f.close();
      {
        h::Record cancelled(p,{"b"});
        cancelled.outcome=h::Cancelled;
      }
      {
        h::Record partial(p,{"a","b"},h::original("fixture"));
        partial.verified();
      }
      p.environment=0;
      p.name="Store";
      QString lost;
      {
        h::Record dropped(p,{"a"});
        lost=dropped.prefix;
      }
      db.remove(lost+"end");
      db.remove(lost+"outcome");
      db.setValue("deploymentRuns/fixture/verified",2);
      db.sync();
    } else {
      h::Dialog dialog(&window);
      dialog.show();
      auto count=[&]{return dialog.tree->topLevelItemCount();};
      const bool actual=args.first()=="actual";
      if (actual) {
        bool partial=false,complete=false,linked=false,cancel=false;
        for (const auto &id:h::ids()) {
          auto k=h::key(id);
          int state=db.value(k+"outcome").toInt();
          partial|=state==h::Partial;
          complete|=state==h::Complete;
          cancel|=state==h::Cancelled;
          auto parent=db.value(k+"original").toString();
          if (!parent.isEmpty() && db.contains(h::key(parent)+"backup")) linked=true;
        }
        require(partial && complete && cancel && linked,"actual outcomes");
      } else {
        require(count()==4,"restart");
        dialog.project->setText("web");
        require(count()==3,"project");
        dialog.environment->setCurrentIndex(1);
        require(!count(),"environment");
        dialog.environment->setCurrentIndex(2);
        dialog.outcome->setCurrentIndex(1+h::Complete);
        require(count()==1,"result");
        auto id=dialog.tree->topLevelItem(0)->data(0,Qt::UserRole).toString();
        auto clean=db.value(h::key(id)+"source").toString();
        require(clean.contains(FscText::tr("Unchanged")) && clean.size()>40,"commit");
        dialog.outcome->setCurrentIndex(1+h::Cancelled);
        require(count()==1 && dialog.findChild<QPlainTextEdit*>()->toPlainText().contains(FscText::tr("Local changes")),"dirty");
        dialog.to->setDate(QDate::currentDate().addDays(-1));
        require(!count(),"date");
        dialog.to->setDate(QDate::currentDate());
        dialog.environment->setCurrentIndex(0);
        dialog.project->clear();
        dialog.outcome->setCurrentIndex(1+h::Unknown);
        require(count()==1,"interruption");
        dialog.outcome->setCurrentIndex(0);
        const auto shots=qEnvironmentVariable("DASH_SHOT");
        if (!shots.isEmpty()) for (int width:{900,560}) {
          dialog.resize(width,620);
          dialog.grab().save(shots+"/history"+QString::number(width)+".png");
        }
        for (const auto &k:db.allKeys()) require(!db.value(k).toString().contains("SECRET-CONTENT"),"no content");
        h::trim(2);
        require(h::ids().size()==2,"retention");
        h::trim(0);
        require(h::ids().empty() && db.value("deploymentRuns/fixture/verified").toInt()==2,"independent clear");
      }
      dialog.close();
    }
    qInfo()<<"PASS deployment history"<<args.first();
  };
  uiCmd["deploy-commands-test"]=[&](const QStringList &args) {
    using syncTest::require;
    using namespace deployment;
    const bool shell=args.first()=="ssh";
    auto root=qEnvironmentVariable("SYNC_ROOT");
    portable::root=root+"/private";
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.user="test";o.port=qgetenv("TEST_PORT").toInt();
    require(saveSite("Example",o) && siteMetadata("Example",o),"site");
    o.password=qgetenv("TEST_PASS").toStdString();
    require(connectWith(o),"connect");
    const auto site=deployment::sites().first();
    Profile p{{},"Example",root+"/project",site.id,site.endpoint,shell?"/home/test/target":"/target",{},"",0,1};
    require(deployment::store(p),"profile");
    const QString special="a '$; &.txt";
    commands::Command before{{},"Verify","/bin/test",false,{"-f","{path}"}};
    commands::Command after{{},"After","/usr/bin/test",true,{"-f","{selection}"}};
    require(commands::store(before) && commands::store(after),"commands");
    deployment::Preview view(&window,p,visibleSession());
    view.show();
    auto picker=view.findChild<QComboBox*>();
    require(picker && picker->currentIndex()==0,"no defaults");
    const auto shots=qEnvironmentVariable("DASH_SHOT");
    if (!shots.isEmpty()) for (int width:{840,550}) {
      view.resize(width,530);
      view.grab().save(shots+"/hooks"+QString::number(width)+".png");
    }
    view.close();
    auto plan=deployment::scan(p,visibleSession());
    require(plan.files.size()==1 && plan.files.first().path==special,"special path");
    QStringList done;
    auto run=[&](hooks::Steps steps) {
      done.clear();
      QString text;
      require(hooks::prepare(steps,plan,plan.files,text) && text.contains(p.path),"preview");
      return deployment::execute(plan,plan.files,done,steps,&window);
    };
    auto fail=before;
    fail.program="/bin/false";
    fail.args.clear();
    require(!run({{fail}}).isEmpty() && done.empty(),"precondition failure");
    auto mutate=before;
    mutate.program="/bin/chmod";
    mutate.args=QStringList{"700","{path}"};
    require(run({{mutate}})==deployment::stale() && done.empty(),"command changed input");
    plan=deployment::scan(p,visibleSession());
    if (!shell) {
      auto remote=before;
      remote.remote=true;
      remote.program="/bin/true";
      remote.args.clear();
      require(!run({{remote}}).isEmpty() && done.empty(),"shell denied");
      require(!run({{before},{fail,true}}).isEmpty() && done.size()==1,"post failure separate");
    } else {
      auto secret=before;
      secret.remote=true;secret.program="/bin/echo";secret.args=QStringList{"FSC_PRIVATE_FIXTURE"};
      auto remoteFail=fail;
      remoteFail.remote=true;
      require(!run({{remoteFail}}).isEmpty() && done.empty(),"remote failure");
      auto error=run({{before},{secret},{after,true}});
      qInfo()<<error;
      require(error.isEmpty() && done.size()==1,"pinned shell and literal paths");
    }
    qInfo()<<"PASS deployment commands"<<args.first();
  };
  uiCmd["deploy-preview-test"]=[&](const QStringList &args) {
    const bool rollbackTest=args.first()=="rollback";
    const bool withBackup=args.first()=="backup" || rollbackTest;
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.user="test";o.port=qgetenv("TEST_PORT").toInt();
    require(saveSite("Example",o) && siteMetadata("Example",o),"site");
    o.password=qgetenv("TEST_PASS").toStdString();
    require(connectWith(o),"connect");
    auto site=deployment::sites().first();
    deployment::Profile p{{},"Example",root+"/project",site.id,site.endpoint,"/target",{},"*.skip",0};
    if (withBackup) {
      portable::root=root+"/private";
      auto prod=p;
      prod.environment=2;
      require(prod.backupEnabled() && !p.backupEnabled(),"production default");
      p.backup=1;
    }
    require(deployment::store(p),"profile");
    if (withBackup) {
      using namespace deployment::backup;
      auto plan=deployment::scan(p,visibleSession());
      QList<deployment::File> files;
      for (const auto &item:plan.files) if (item.selectable()) files<<item;
      require(files.size()==4,"backup scope");
      Run full,interrupted,denied,damaged,active,expired;
      require(!full.save(plan,files,[]{return false;},0),"space");
      int n=0;
      require(!interrupted.save(plan,files,[&]{return ++n==files.size()+2;}) &&
              !QFileInfo::exists(deployment::backup::path(interrupted.id)),"abort before commit");
      QFile deny(root+"/.read-fail");
      require(deny.open(QIODevice::WriteOnly),"fixture");
      deny.close();
      require(!denied.save(plan,files),"read denial");
      require(deny.remove(),"restore reads");
      require(damaged.save(plan,files) && active.save(plan,files) && expired.save(plan,files),"save");
      QFile corrupt(deployment::backup::path(damaged.id));
      require(corrupt.open(QIODevice::Append) && corrupt.write("x")==1,"damage");
      corrupt.close();
      QSettings settings;
      for (auto id:{expired.id,damaged.id}) settings.setValue(deployment::backup::key(id)+"completed",1);
      expire(p);
      require(!QFileInfo::exists(deployment::backup::path(expired.id)) && QFileInfo::exists(deployment::backup::path(active.id)) &&
        QFileInfo::exists(deployment::backup::path(damaged.id)) && load(p,damaged.id).isEmpty(),"safe expiry");
      require(!QFileInfo::exists(root+"/right/target/nested") && QFileInfo::exists(root+"/right/target/obsolete"),"safe failure");
      qInfo()<<"PASS space, read refusal, interruption, registry and retention";
    }
    deployment::Preview view(&window,p,visibleSession());
    view.show();
    auto row=[&](QString path) {
      auto found=view.tree->findItems(path,Qt::MatchExactly,1);
      require(found.size()==1,"preview row");
      return found.first();
    };
    auto button=[&](const char *name){return view.findChild<QPushButton*>(name);};
    auto result=view.findChild<QLabel*>("deployResult");
    qInfo()<<result->text();
    for (auto path:{"link","Case","case"}) require(row(path)->text(0)==deployment::kindName(deployment::Kind::Conflict),"conflict");
    require(row("same")->text(0)==deployment::kindName(deployment::Kind::Same) &&
            row("excluded.skip")->text(0)==deployment::kindName(deployment::Kind::Excluded),"classification");
    require(row("obsolete")->checkState(0)==Qt::Unchecked,"deletion default");
    view.tree->setCurrentItem(row("changed"));
    auto shots=qEnvironmentVariable("DASH_SHOT");
    if (!shots.isEmpty()) for (int width:{850,540}) {
      view.resize(width,500);
      view.grab().save(shots+(withBackup?"/backup":"/preview")+QString::number(width)+".png");
    }
    bool compared=false;
    QTimer::singleShot(0,&view,[&]{
      auto dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      require(dialog && dialog->findChildren<QPlainTextEdit*>().size()==2,"text comparison");
      compared=true;
      dialog->accept();
    });
    button("compareFiles")->click();
    require(compared,"compare");
    auto select=[&] {
      auto total=view.findChild<QLabel*>("deployTotals");
      auto before=total->text();
      row("new")->setCheckState(0,Qt::Unchecked);
      require(total->text()!=before,"totals");
    };
    auto answer=[&](bool accept) {
      auto box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      require(box!=nullptr,"confirmation");
      box->button(accept?QMessageBox::Ok:QMessageBox::Cancel)->click();
    };
    auto run=[&](bool remove,bool accept) {
      select();
      if (remove) row("obsolete")->setCheckState(0,Qt::Checked);
      QTimer::singleShot(0,&view,[&] {
        answer(true);
        if (remove) QTimer::singleShot(0,&view,[&]{answer(accept);});
      });
      button("deploy")->click();
      qInfo()<<result->text();
    };
    auto change=[&](QString name,QByteArray bytes) {
      QFile f(root+name);
      require(f.open(QIODevice::WriteOnly) && f.write(bytes)==bytes.size(),"fixture");
    };
    auto untouched=[&]{
      require(!QFileInfo::exists(root+"/right/target/nested") && QFileInfo::exists(root+"/right/target/obsolete"),"no writes");
    };
    run(true,false);
    untouched();
    view.reload();
    change("/project/changed","NEW");
    run(false,true);
    require(result->text().contains(deployment::stale()),"source drift");
    untouched();
    change("/right/target/changed","OLD");
    run(false,true);
    require(result->text().contains(deployment::stale()),"target drift");
    untouched();
    QSettings db;
    db.setValue(protectedPaths::key(true),QVariantMap{{"/target/changed",true}});
    run(false,true);
    require(!(row("changed")->flags()&Qt::ItemIsUserCheckable),"new lock");
    untouched();
    db.remove(protectedPaths::key(true));
    view.reload();
    run(true,true);
    require(row("changed")->text(0)==deployment::kindName(deployment::Kind::Same) &&
            !QFileInfo::exists(root+"/right/target/obsolete"),"apply");
    view.close();
    if (withBackup) {
      using namespace deployment::backup;
      db.beginGroup("deploymentRuns");
      auto runs=db.childGroups();
      db.endGroup();
      int complete=0;
      for (const auto &id:runs) {
        if (db.value(deployment::backup::key(id)+"verified").toInt()!=3) continue;
        auto files=load(p,id)["files"].toArray();
        require(files.size()==3 && db.value(deployment::backup::key(id)+"completed").toLongLong()>1,"journal");
        for (auto f:files) {
          auto item=f.toObject();
          auto name=item["path"].toString();
          if (name=="nested/binary") require(!item["exists"].toBool(),"absent");
          else require(QByteArray::fromBase64(item["data"].toString().toLatin1())==(name=="changed"?"OLD":"gone") &&
            !item["mode"].toString().isEmpty() && item["mtime"].toString().toLongLong()>0,"original");
        }
        if (rollbackTest) {
          auto plan=deployment::scan(p,visibleSession());
          auto wrong=p;
          wrong.path="/other";
          require(load(wrong,id).isEmpty(),"foreign backup");
          auto binary=root+"/right/target/nested/binary";
          const auto mode=QFile::permissions(binary);
          require(QFile::setPermissions(binary,mode|QFile::ExeOwner),"change metadata");
          {
            deployment::Restore check(&window,plan);
            auto rows=check.tree->findItems("nested/binary",Qt::MatchExactly,1);
            require(rows.size()==1 && !(rows.first()->flags()&Qt::ItemIsUserCheckable),"later edit");
          }
          require(QFile::setPermissions(binary,mode),"fixture mode");
          auto prefix=deployment::backup::key(id);
          db.setValue(prefix+"verified",1);
          {
            deployment::Restore partial(&window,plan);
            require(!(partial.tree->topLevelItem(1)->flags()&Qt::ItemIsUserCheckable),"partial deployment");
          }
          db.setValue(prefix+"verified",3);
          deployment::Restore restore(&window,plan);
          restore.show();
          auto removeRow=[&] {return restore.tree->findItems("nested/binary",Qt::MatchExactly,1).first();};
          auto restoreNow=[&] {
            auto button=restore.findChild<QPushButton*>("restoreSelected");
            require(button && button->isEnabled(),"can retry");
            require(removeRow()->checkState(0)==Qt::Unchecked,"delete opt in");
            removeRow()->setCheckState(0,Qt::Checked);
            QTimer::singleShot(0,&restore,[&]{
              answer(true);
              QTimer::singleShot(0,&restore,[&]{answer(true);});
            });
            button->click();
          };
          if (!shots.isEmpty()) for (auto width:{780,540}) {
            restore.resize(width,480);
            restore.grab().save(shots+"/rollback"+QString::number(width)+".png");
          }
          require(QFile::setPermissions(binary,mode|QFile::ExeOwner),"change after preview");
          restoreNow();
          require(db.value(prefix+"done/0").toBool() && !db.value(prefix+"done/1").toBool() &&
                  db.value(prefix+"restoring").toBool(),"restore interrupted");
          auto original=root+"/right/target/changed";
          auto modified=QFileInfo(original).metadataChangeTime();
          require(QFile::setPermissions(binary,mode),"reset mode");
          restore.close();
          deployment::Restore retry(&window,plan);
          retry.show();
          require(!(retry.tree->topLevelItem(0)->flags()&Qt::ItemIsUserCheckable),"no replay");
          retry.tree->topLevelItem(1)->setCheckState(0,Qt::Checked);
          QTimer::singleShot(0,&retry,[&]{
            answer(true);
            QTimer::singleShot(0,&retry,[&]{answer(true);});
          });
          retry.findChild<QPushButton*>("restoreSelected")->click();
          require(!db.value(prefix+"restoring").toBool() && !QFileInfo::exists(binary) &&
                  modified==QFileInfo(original).metadataChangeTime(),"resumed rollback");
          retry.close();
          qInfo()<<"PASS protected edits, partial run, retry, exact metadata, foreign target and removal";
        }
        ++complete;
      }
      require(complete==1,"one completed run");
      qInfo()<<"PASS backup inventory, mode, timestamps, digests and completion";
    }
    qInfo()<<"PASS preview";
  };
  uiCmd["deployment-test"]=[&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    QStringList sites;
    QSettings settings;
    if (args.first()=="seed") {
      for (int i=0;i<3;++i) {
        engine::ConnectOptions o;
        o.host="127.0.0.1";
        o.port=qgetenv("TEST_PORTS").split(',')[i].toInt();
        o.user="test";
        require(saveSite(QString("Saved%1").arg(i),o),"saved");
      }
      const auto presetId=QUuid::createUuid().toString(QUuid::WithoutBraces);
      require(saveTransferPresets({{presetId,TransferPreset{"Example",{}}}}),"template");
      for (int i=0;i<3;++i) {
        const auto s=deployment::sites().at(i);
        deployment::Profile p{{},"Same",root+(i==0?"/repo":"/plain"),s.id,s.endpoint,
              "/target"+QString::number(i),presetId,"*.secret",i};
        require(deployment::store(p),"save");
        require(production::marked(p.site)==(i==2),"production applied");
        if (i==2) {
          p.id.clear();
          p.environment=0;
          p.name="Another";
          require(deployment::store(p) && p.protectedTarget(),"copy cannot bypass");
        }
      }
    } else {
      auto list=deployment::read();
      const bool final=args.first()=="final";
      require(list.size()==(final?3:4),"saved after restart");
      for (const auto &saved:list) {
        auto p=saved;
        if (p.name=="Another") {
          require(p.protectedTarget() && !p.matches(p.site,p.endpoint,123),"duplicate protected");
          require(deployment::store(p,true),"remove only duplicate");
          continue;
        }
        const int i=p.environment;
        if (final) {
          require(p.name==(i==1?"Edited":"Same"),"separate edits");
          if (i==1) {
            auto key="sites/"+p.resolve().name;
            settings.setValue(key+"/port",1);
            require(!p.valid(),"changed endpoint");
            settings.setValue(key+"/port",qgetenv("TEST_PORTS").split(',')[i].toInt());
            settings.setValue(key+"/siteId",QUuid::createUuid().toString(QUuid::WithoutBraces));
            require(!p.valid(),"same name replacement");
          }
          continue;
        }
        require(p.name=="Same" && p.valid() && p.exclude=="*.secret" && !p.preset.isEmpty(),"profile identity");
        require(p.summary().contains("test@127.0.0.1:") && p.summary().contains(p.path),"visible target");
        const auto ref=p.resolve();
        engine::ConnectOptions o;
        require(siteMetadata(ref.name,o) && o.password.empty(),"metadata only");
        o.password=qgetenv("TEST_PASS").split(',')[i].toStdString();
        require(connectWith(o) && right->navigate(p.path),"separate roots");
        require(!p.matches(p.site,"wrong",visibleSession()),"endpoint mismatch");
        if (i==2) {
          require(!engine::sessionWriteAllowed() && !p.matches(p.site,p.endpoint,visibleSession()),"locked");
          production::grant(p.site,visibleSession(),10);
        }
        require(p.matches(p.site,p.endpoint,visibleSession()),"correct target");
        if (i==1) {
          p.name="Edited";
          require(deployment::store(p),"edit");
        }
      }
      if (!final) {
        deployment::Editor editor(&window,root+"/plain",transferSite(),right->path());
        editor.show();
        auto *saved=editor.findChildren<QComboBox*>().first();
        saved->setCurrentIndex(1);
        const auto shots=qEnvironmentVariable("DASH_SHOT");
        if (!shots.isEmpty()) {
          editor.grab().save(shots+"/deployment.png");
          editor.resize(480,410);
          editor.grab().save(shots+"/deployment-small.png");
        }
        editor.close();
      }
    }
    qInfo()<<"PASS deployment profiles"<<args.first();
  };
  uiCmd["git-upload-test"]=[&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.user="test";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    require(connectWith(o) && left->navigate(root+"/repo"),"Git SFTP");
    auto before=nextJob;
    auto exercise=[&](QString mode) {
      QTimer::singleShot(0,&window,[&] {
        auto *view=dynamic_cast<localGit::Transfer*>(QApplication::activeModalWidget());
        require(view,"Git dialog");
        view->exclude->setText("*.secret");
        view->preview->click();
        qInfo()<<"preview"<<view->info->text();
        require(view->send->isEnabled() && view->plan.target.size()==40 && view->plan.base!=view->plan.target,"commits");
        QSet<QString> kinds;
        int edited=0;
        for (int i=0;i<view->tree->topLevelItemCount();++i) {
          auto *item=view->tree->topLevelItem(i);
          const auto file=item->text(1);
          kinds.insert(item->text(0));
          require(!file.endsWith(".secret") && !file.startsWith(".git/"),"exclusions");
          if (item->text(0)=="Working copy") {
            require(item->checkState(0)==Qt::Unchecked,"opt-in");
            if (file=="explicit") item->setCheckState(0,Qt::Checked);
          }
          if (file=="edited") ++edited;
          if (file=="escape" || file=="gone") require(item->isDisabled(),"skipped");
        }
        require(edited==2 && kinds.contains("New") && kinds.contains("Modified") && kinds.contains("Renamed") &&
                kinds.contains("Deleted") && kinds.contains("Link or submodule skipped"),"changes");
        if (mode=="cancel") {view->reject();return;}
        if (mode=="stale") {
          QFile f(root+"/repo/explicit");
          require(f.open(QIODevice::Append) && f.write("!")>0,"working copy edit");
          f.close();
          view->send->click();
          require(!view->send->isEnabled() && view->info->text().contains("changed"),"stale selection");
          view->reject();
          return;
        }
        auto shots=qEnvironmentVariable("DASH_SHOT");
        if (!shots.isEmpty()) {
          QApplication::processEvents();
          view->grab().save(shots+"/git-transfer.png");
          view->resize(580,490);
          view->grab().save(shots+"/git-small.png");
        }
        view->send->click();
        require(!view->isVisible(),"accepted");
      });
      uploadGit();
    };
    exercise("cancel");
    exercise("stale");
    require(nextJob==before,"no dispatch");
    exercise("send");
    require(nextJob>before,"submitted");
    QElapsedTimer timer;
    timer.start();
    while ((!pendingTransfers.empty() || !running.empty() || gTransferRunning.load()) && timer.elapsed()<35000) {
      QApplication::processEvents();
      QThread::msleep(10);
    }
    require(pendingTransfers.empty() && running.empty(),"Git completion");
    qInfo()<<"PASS selected Git changes, no stale or cancelled jobs";
  };
  uiCmd["git-test"]=[&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    auto *grid=left->view();
    auto *model=grid->model();
    auto *header=grid->horizontalHeader();
    require(left->navigate(root+"/first"),"open local");
    header->customContextMenuRequested(QPoint(10,10));
    auto *popup=qobject_cast<QMenu*>(QApplication::activePopupWidget());
    require(popup && popup->actions()[4]->text()=="Git" && !popup->actions()[4]->isChecked(),"optional Git");
    popup->actions()[4]->trigger();
    popup->close();
    auto state=[&](QString file) {
      for (int i=0;i<model->rowCount();++i)
        if (model->index(i,0).data().toString()==file) return model->index(i,4).data().toString();
      return QString();
    };
    auto wait=[&](QString file) {
      QElapsedTimer t;
      t.start();
      while (state(file)=="…" && t.elapsed()<20000) {QApplication::processEvents();QThread::msleep(10);}
      require(state(file)!="…","responsive");
    };
    wait("both");
    for (auto file:{"both","added","untracked","clean","conflict","changed","new ü name","ignored"})
      qInfo()<<file<<state(QString::fromUtf8(file));
    require(state("both")=="Staged: Modified · Local: Modified" && state("clean")=="Unchanged" &&
       state("untracked")=="Untracked" && state("conflict")=="Conflict" && state("added")=="Staged: New" &&
       state("changed")=="Local: Modified" && state(QString::fromUtf8("new ü name"))=="Staged: Renamed" &&
       state("ignored")=="—","Git states");
    auto shots=qEnvironmentVariable("DASH_SHOT");
    if (!shots.isEmpty()) {
      for (int width:{1280,940}) {
        window.resize(width,640);
        grid->scrollTo(model->index(1,4));
        QApplication::processEvents();
        grid->grab().save(shots+"/git"+QString::number(width)+".png");
      }
    }
    require(left->navigate(root+"/large"),"large");
    require(state("first")=="…","asynchronous");
    require(left->navigate(root+"/second"),"switch");
    wait("both");
    require(state("both")=="Unchanged","second repo");
    QFile f(root+"/change");
    require(f.open(QIODevice::WriteOnly),"external signal");
    QElapsedTimer delay;delay.start();
    while (!QFileInfo::exists(root+"/done") && delay.elapsed()<5000) {QApplication::processEvents();QThread::msleep(10);}
    left->refresh();
    wait("both");
    require(state("both")=="Local: Modified","refresh");
    require(left->navigate(root+"/second/inner"),"subdir");
    wait("tracked");
    require(state("tracked")=="Local: Modified","relative");
    require(left->navigate(root),"outside");
    wait("change");
    require(state("change")=="—","no false clean");
    qInfo()<<"PASS Git status, staged and working, conflicts, rename, switch, refresh, large, outside";
  };
  uiCmd["panel-test"] = [&](const QStringList & args) {
    using syncTest::require;
    QList<int> tabs;
    for (int i : {0,1}) {
      engine::ConnectOptions options;
      options.host = "127.0.0.1";
      options.port = qgetenv("TEST_PORTS").split(',').at(i).toInt();
      options.user = "test";
      options.password = qgetenv("TEST_PASS").split(',').at(i).toStdString();
      options.protocol = engine::Protocol::Sftp;
      options.serverCrLf=args.first()=="verify";
      if (args.first().startsWith("production")) {
        const auto name=QString("Profile%1").arg(i);
        const auto password=options.password;
        options.password.clear();
        if (args.first()=="production") require(saveSite(name,options),"save profile");
        require(loadSite(name,options),"load profile");
        options.password=password;
        if (!i && args.first()=="production") require(production::set(u8(options.siteId),true),"persist marker");
      }
      require(connectWith(options), "connect test endpoint");
      tabs << tabBar->currentIndex();
      tabBar->setTabText(tabs.last(), "Same");
    }
    tabBar->setCurrentIndex(tabs[0]);
    left->navigate(qEnvironmentVariable("SYNC_ROOT")+"/a/right");
    if (args.first().startsWith("production")) {
      updateProduction();
      const auto site=productionSite();
      const int id=visibleSession();
      std::string error;
      require(!site.isEmpty() && !right->productionButton->isHidden() &&
              tabBar->findChild<QLabel*>("productionLabel") && !engine::sessionWriteAllowed() &&
              !engine::remoteMakeDir("blocked",&error),"production starts locked");
      const auto previous=connOpts;
      connOpts.proxyMethod=3;
      connOpts.proxyHost="127.0.0.1";
      connOpts.proxyPort=1;
      connOpts.proxyLocalhost=true;
      integratedTerminal();
      require(!embedded,"production gate before terminal proxy");
      connOpts=previous;
      if (args.first()=="productionRestart") {
        QTimer::singleShot(0,&window,[&] {
          auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *tree=dialog?dialog->findChild<QTreeWidget*>():nullptr;
          require(tree && tree->findItems("Profile0",Qt::MatchExactly|Qt::MatchRecursive).value(0) &&
                  tree->findItems("Profile0",Qt::MatchExactly|Qt::MatchRecursive).first()->text(1).contains("Production"),
                  "login tree after restart");
          dialog->reject();
        });
        doConnect();
        return;
      }
      auto confirm=[&](QMessageBox::StandardButton answer) {
        QTimer::singleShot(0,&window,[&,answer]{
          auto *ask=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(ask && ask->text().contains("Production") && ask->text().contains("127.0.0.1") &&
                  ask->text().contains("test") && ask->text().contains("10 minutes") &&
                  ask->text().contains("Session: "+QString::number(id)),"grant details");
          ask->button(answer)->click();
        });
        right->productionButton->click();
      };
      confirm(QMessageBox::Cancel);
      require(!engine::sessionWriteAllowed(),"cancel");
      confirm(QMessageBox::Yes);
      require(engine::sessionWriteAllowed() && !engine::canDetachTransfer() &&
              !engine::parallelSupported() && engine::remoteMakeDir("allowed",&error),"grant");
      require(protectedPaths::save(true,"/allowed",true,false) &&
              !writeGuard::allow(true,"/allowed/file") && protectedPaths::save(true,"/allowed",true,true),"directory lock");
      engine::setScheduledSync(true);
      require(!engine::sessionWriteAllowed(),"scheduled sync");
      engine::setScheduledSync(false);
      tabBar->setCurrentIndex(tabs[1]);
      require(productionSite().isEmpty() && engine::sessionWriteAllowed(),"same title other profile");
      tabBar->setCurrentIndex(tabs[0]);
      engine::ConnectOptions copy;
      require(engine::connectedSession(engine::activeSession(),&copy) && connectWith(copy) &&
              productionSite()==site && visibleSession()!=id && !engine::sessionWriteAllowed(),"duplicate");
      tabBar->setCurrentIndex(tabs[0]);
      require(engine::sessionWriteAllowed(),"original only");
      right->productionButton->click();
      require(!engine::sessionWriteAllowed(),"manual lock");
      production::grant(site,id,1,production::now()-61000);
      require(!engine::sessionWriteAllowed(),"expiration");
      production::grant(site,id,1);
      credentialLock.screenLocked();
      require(!engine::sessionWriteAllowed(),"system lock");
      production::grant(site,id,1);
      require(engine::sessionWriteAllowed(),"before reconnect");
      engine::debugDropConnection();
      require(engine::sessionLost() && !production::permitted(site,id),"loss revokes grant");
      require(engine::reconnect().ok && !engine::sessionWriteAllowed() &&
              !production::permitted(site,id),"reconnect");
      return;
    }
    if (args.first()=="verify") {
      const auto root=qEnvironmentVariable("SYNC_ROOT");
      const auto source=root+"/input",out=root+"/output";
      auto write=[&](const QString &path,const QByteArray &data) {
        QFile f(path);
        const auto time=QFileInfo(path).lastModified();
        require(f.open(QIODevice::WriteOnly) && f.write(data)==data.size() && f.flush(),"write fixture");
        if (time.isValid()) require(f.setFileTime(time,QFileDevice::FileModificationTime),"preserve timestamp");
      };
      int prompts=0;
      bool accept=true;
      QString tamper;
      QTimer timer;
      QObject::connect(&timer,&QTimer::timeout,&window,[&] {
        auto *ask=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!ask) return;
        require(ask->text().contains("completely"),"consent only");
        if (!tamper.isEmpty()) {write(tamper,"abx"); tamper.clear();}
        ++prompts;
        ask->button(accept?QMessageBox::Yes:QMessageBox::Cancel)->click();
      });
      timer.start(10);
      engine::TransferSettings settings;
      settings.verifyContent=true;
      settings.resume=2;
      auto waitProof=[&](bool pass) {
        QElapsedTimer time;
        time.start();
        while (gTransferRunning.load() && time.elapsed()<20000) {
          QEventLoop loop;
          QTimer::singleShot(20,&loop,&QEventLoop::quit);
          loop.exec();
        }
        const auto job=records.value(nextJob);
        qInfo()<<job.verification<<statusOf(nextJob);
        require(!job.verification.isEmpty() && (statusOf(nextJob)=="done")==pass,"queue verification");
      };
      submit({source+"/local"},out,false,false,false,false,0,&settings);
      waitProof(true);
      require(prompts==0,"no remote read");
      transfer::Job restored;
      require(transfer::decode(transfer::encode(records.value(nextJob)),restored) &&
              restored.settings.verifyContent,"queue restore retains verification");
      write(out+"/local","abx");
      queueView->selectRow(rowOf(nextJob));
      refreshActions();
      require(verifySelected->isEnabled(),"verify action");
      verifySelected->trigger();
      require(records.value(nextJob).verification.contains("incomplete") &&
              !transfer::verifyCopy(&window,records.value(nextJob)),"same-size tamper retained");
      write(out+"/local","abc");
      verifySelected->trigger();
      require(records.value(nextJob).verification.contains("verified"),"verification only retry");
      submit({source+"/upload"},"/",false,true,false,false,0,&settings);
      waitProof(true);
      submit({"/download"},out,true,false,false,false,0,&settings);
      waitProof(true);
      accept=false;
      submit({source+"/decline"},"/",false,true,true,false,0,&settings);
      waitProof(false);
      require(QFile::exists(source+"/decline"),"consent denied retains source");
      accept=true;
      tamper=root+"/a/right/altered";
      submit({source+"/altered"},"/",false,true,true,false,0,&settings);
      waitProof(false);
      require(QFile::exists(source+"/altered"),"mismatch retains source");
      settings.mode=1;
      submit({source+"/text"},"/",false,true,false,false,0,&settings);
      waitProof(true);
      submit({"/converted"},out,true,false,false,false,0,&settings);
      waitProof(true);
      settings.mode=0;
      transfer::ServerCopy relay;
      relay.from=visibleSession();
      relay.to=tabSessions[tabs[1]].sessionId;
      relay.settings=settings;
      relay.sftp=true;
      submit({"/relay"},"/",true,false,false,false,0,&settings,{},nullptr,{},&relay);
      waitProof(true);
      write(root+"/b/right/relay","abx");
      require(!transfer::verifyCopy(&window,records.value(nextJob)),"two server mismatch");
      require(prompts>=9 && visibleSession()==engine::activeSessionId(),"consent and session restored");
      qInfo()<<"PASS integrity, text conversion, tamper, cancelled move, verification only and relay";
      return;
    }
    if (args.first()=="bulk") {
      using namespace deletionReview;
      auto root=left->path();
      QSettings db;
      db.setValue("prefs/deleteCount",4);
      db.setValue("prefs/deleteMiB",1);
      const Targets tree{{root+"/tree",0}};
      auto local=scan(tree);
      require(!local.incomplete && local.entries.size()==4 && local.bytes==4 && local.needsReview(),"nested, link");
      const Targets server{{"/tree",visibleSession()}};
      const auto remote=scan(server);
      require(!remote.incomplete && remote.entries.size()==4 && remote.bytes==4,"remote tree");
      for (int delta:{-1,0,1}) {
        db.setValue("prefs/deleteCount",4-delta);
        require(local.needsReview()==(delta>=0),"count boundary");
        db.setValue("prefs/deleteCount",5);
        local.bytes=1048576+delta;
        require(local.needsReview()==(delta>=0),"size boundary");
      }
      require(scan(tree,[]{return true;}).cancelled,"scan cancellation");
      const auto sub=root+"/tree/sub";
      const auto mode=QFile::permissions(sub);
      require(QFile::setPermissions(sub,{}) && !unattended(tree),"unreadable subtree");
      require(QFile::setPermissions(sub,mode),"restore permissions");
      db.setValue("prefs/deleteCount",4);
      require(right->navigate("/"),"root");
      right->onActivated();
      right->selectNames({"tree"});
      gConfirmDelete=false;
      int prompts=0;
      QTimer answers;
      QObject::connect(&answers,&QTimer::timeout,&window,[&] {
        auto *ask=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        if (!ask) return;
        ++prompts;
        require(ask->text().contains("Permanent deletion") && ask->text().contains("/tree") &&
                ask->defaultButton()==ask->button(QMessageBox::Cancel),"operation, path, default");
        if (prompts==1) {
          QFile extra(root+"/tree/new");
          require(extra.open(QIODevice::WriteOnly) && extra.write("x")==1,"extend selection");
          ask->button(QMessageBox::Yes)->click();
        } else if (prompts==2) {
          require(ask->text().contains("descendants: 5"),"recount");
          ask->close();
        } else if (prompts==3) {
          right->selectNames({"alpha"});
          ask->button(QMessageBox::Yes)->click();
        } else ask->button(QMessageBox::Cancel)->click();
      });
      answers.start(10);
      doDelete();
      require(prompts==2 && QFile::exists(root+"/tree/new"),"expanded scope, close cancels");
      doDelete();
      require(prompts==3 && QFile::exists(root+"/tree/new") && QFile::exists(root+"/alpha"),"changed selection");
      answers.stop();
      qInfo()<<"PASS recursive deletion thresholds, links, cancellation, incomplete data and changed selection";
      return;
    }
    if (args.first()=="guard") {
      const QString root=qEnvironmentVariable("SYNC_ROOT");
      transfer::Job queued;
      queued.source=root+"/protected/sub/file";
      queued.destination=root+"/protected/sub/copy";
      for (auto *pane:{left,right}) {
        const bool remote=pane==right;
        const auto dir=remote?QString():root;
        const auto base=dir+"/protected", sub=base+"/sub", other=dir+"/protected2";
        require(pane->navigate(sub),"read protected path");
        pane->onActivated();
        require(protectedPaths::save(remote,sub,true,false),"install rule");
        pane->refresh();
        require(pane->entryNamed("file") && !pane->findChild<QLabel*>("directoryProtection")->isHidden(),"read and indicator");
        auto allow=[&](QString target){return writeGuard::allow(remote,target.toStdString());};
        require(!allow(base) && !allow(sub+"/file") && !allow(other+"/../protected/sub/file") &&
                !allow("relative") && !allow(dir+"/alias/sub/file") && allow(other+"/new"),"path boundaries");
        std::string error;
        if (!remote) {
          require(queued.execute(0,[]{return false;}).startsWith("failed"),"existing queue protected");
          queued.destination=other+"/moved";
          queued.move=true;
          require(queued.execute(0,[]{return false;}).startsWith("failed") &&
                  !QFile::exists(queued.destination),"move source protection");
          require(!engine::localDelete(root.toStdString(),"protected",&error) &&
                  !engine::localMakeDir(sub.toStdString(),"new",&error) &&
                  !engine::localRename(sub.toStdString(),"file","new",&error) &&
                  engine::localMakeDir(other.toStdString(),"new",&error),"local operations");
        } else {
          require(!engine::remoteMakeDir("blocked",&error) && !engine::remoteDelete("file",&error) &&
                  !engine::moveWithoutReplacement((sub+"/file").toStdString(),(other+"/file").toStdString(),error) &&
                  !engine::uploadToRemote((root+"/protected/sub/file").toStdString(),sub.toStdString(),&error),
                  "server writes blocked");
          require(!editguard::upload(root+"/protected/sub/file",sub+"/file",{},error) &&
                  error==writeGuard::denied && !engine::remoteChmod("file","600",false,&error),
                  "editor and properties protected");
          error.clear();
          const auto preview=engine::synchronizeCollect((root+"/sync-source").toStdString(),sub.toStdString(),0,false,&error,true);
          require(error.empty() && !preview.empty() && !engine::synchronizeApply(&error) &&
                  error==writeGuard::denied,"SFTP synchronization denied");
          engine::synchronizeRelease();
          error.clear();
          require(pane->navigate(other) && engine::remoteMakeDir("new",&error),"server neighbor");
          error.clear();
          const auto neighbor=engine::synchronizeCollect((root+"/sync-source").toStdString(),other.toStdString(),0,false,&error,true);
          require(error.empty() && !neighbor.empty() && engine::synchronizeApply(&error),"unprotected sibling sync");
          engine::synchronizeRelease();
        }
        require(protectedPaths::save(remote,sub,true,true) && allow(sub+"/file"),"explicit removal");
        require(protectedPaths::save(remote,base,false,false) && !allow(base+"/file") &&
                allow(sub+"/file") && protectedPaths::save(remote,base,false,true),"direct children only");
      }
      qInfo()<<"PASS protected paths, ancestor, sibling, link, relative, server, queue and source";
      return;
    }
    if (args.first().startsWith("marks")) {
      const auto root=qEnvironmentVariable("SYNC_ROOT");
      const bool first=args.first()=="marks";
      const auto endpoint=tabSessions[tabs.first()].endpoint;
      const auto profile=endpointKey(endpoint,"note-test-1");
      require(fileMarks::saveNote(profile,"/same","private") &&
              fileMarks::notes(endpointKey(endpoint,"note-test-2")).isEmpty(),"same endpoint different profile");
      fileMarks::relocate(profile,"/same");
      for (auto *pane:{left,right}) {
        const auto base=pane==left?root+"/marks":QString("/marks");
        require(pane->navigate(base),"mark directory");
        pane->onActivated();
        auto index=[&](QString name){
          auto *model=pane->view()->model();
          for (int i=0;i<model->rowCount();i++) if (model->index(i,0).data()==name) return model->index(i,0);
          return QModelIndex();
        };
        int id=pane==left?1:4;
        if (first) {
          pane->selectNames({"sub","item"});
          QMenu menu;
          pane->markMenu(&menu);
          auto actions=menu.actions().first()->menu()->actions();
          actions[1]->trigger();
          require(index("item").data(FileNameDelegate::Mark)==2,"multi mark");
          actions.last()->trigger();
          require(!index("sub").data(FileNameDelegate::Mark).isValid(),"unmark");
          actions[id-1]->trigger();
        }
        const auto text=QStringLiteral("Ä & <b>中文</b>\n📂 %1 #?  ");
        auto editNote=[&](QString name,QString previous,QString draft,bool accept){
          pane->selectNames({name});
          QTimer::singleShot(0,&window,[&]{
            auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            auto *field=d?d->findChild<QPlainTextEdit*>("fileNote"):nullptr;
            require(field && field->toPlainText()==previous,"plain note initial value");
            field->setPlainText(draft);
            if (accept) d->findChild<QPushButton*>("dialogOk")->click();
            else d->reject();
          });
          doProps();
          require(fileMarks::notes(pane->markScope()).value(base+"/"+name).toString()==
                  (accept?draft:previous),"note saved or discarded");
        };
        const auto disk=pane==left?base:root+"/a/right/marks";
        const auto time=QFileInfo(disk+"/item").lastModified();
        if (first) {
          editNote("item",{},"first",true);
          editNote("item","first",text,true);
          editNote("sub",{},text,true);
        } else {
          editNote("sub",text,{},true);
          require(!index("sub").data(FileNameDelegate::Note).isValid(),"clear note");
        }
        editNote("item",text,"discard",false);
        require(index("item").data(FileNameDelegate::Note).toBool() &&
                !index("item").data(Qt::ToolTipRole).toString().contains("中文") &&
                QFileInfo(disk+"/item").lastModified()==time,"private marker and unchanged timestamp");
        pane->sortByColumn(1);
        pane->setPartialName("item");
        pane->refresh();
        pane->setPartialName({});
        require(index("item").data(FileNameDelegate::Mark)==id && index("sub").data(FileNameDelegate::Mark)==id &&
                index("item").data(Qt::AccessibleTextRole).toString().contains(fileMarks::label(id)),"mark identity");
        for (bool dark:{false,true}) for (bool selected:{false,true}) {
          QImage image(230,28,QImage::Format_ARGB32_Premultiplied);
          image.fill(dark?Qt::black:Qt::white);
          QStyleOptionViewItem opt;
          opt.initFrom(pane->view());
          opt.rect=image.rect();
          opt.palette.setColor(QPalette::Base,dark?Qt::black:Qt::white);
          opt.state.setFlag(QStyle::State_Selected,selected);
          QPainter painter(&image);
          pane->view()->itemDelegateForColumn(0)->paint(&painter,opt,index("item"));
          painter.end();
          require(image.pixelColor(4,3)==QColor("#ffdf73"),"note visible");
          require(image.pixelColor(6,21)==fileMarks::color(id),"color visible");
        }
        if (pane==right) {
          tabBar->setCurrentIndex(tabs[1]);
          require(right->navigate(base) && !index("item").data(FileNameDelegate::Mark).isValid() &&
                  !index("item").data(FileNameDelegate::Note).isValid(),"other server");
          tabBar->setCurrentIndex(tabs[0]);
          right->onActivated();
        }
        if (first) continue;
        pane->selectNames({"item"});
        scriptedRename="renamed";
        doRename();
        require(index("renamed").data(FileNameDelegate::Mark)==id,"rename mark");
        require(copyOrMoveWithin(pane,true,{"renamed"},base+"/sub",{}),"move marked");
        require(pane->navigate(base+"/sub") && index("renamed").data(FileNameDelegate::Mark)==id && index("renamed").data(FileNameDelegate::Note).toBool(),"moved mark and note");
        if (pane==left) {
          require(copyOrMoveWithin(pane,false,{"renamed"},base+"/sub","copy") &&
                  !index("copy").data(FileNameDelegate::Mark).isValid() && !index("copy").data(FileNameDelegate::Note).isValid(),"unmarked duplicate");
        }
        pane->selectNames({"renamed"});
        gConfirmDelete=false;
        doDelete();
        gConfirmDelete=true;
        QFile replacement((pane==left?base:root+"/a/right/marks")+"/sub/renamed");
        require(replacement.open(QIODevice::WriteOnly|QIODevice::NewOnly),"recreate");
        replacement.close();
        pane->refresh();
        require(index("renamed").isValid() && !index("renamed").data(FileNameDelegate::Mark).isValid() && !index("renamed").data(FileNameDelegate::Note).isValid(),"deleted mark and note");
      }
      qInfo()<<"PASS local notes and color labels"<<first;
      return;
    }
    if (args.first()=="scroll") {
      const auto local=qEnvironmentVariable("SYNC_ROOT")+"/a/right/long";
      for (auto *pane:{left,right}) {
        auto base=pane==left?local:QString("/long");
        auto *view=pane->view();
        auto scroll=[&](int row){
          view->scrollTo(view->model()->index(row,0),QAbstractItemView::PositionAtTop);
          QApplication::processEvents();
        };
        auto anchor=[&]{return u8(pane->entries().at(view->rowAt(0)).name);};
        require(pane->navigate(base),"long list");
        pane->changeSort(0,true);
        pane->selectNames({"file001.txt","file233.txt"});
        scroll(80);
        const auto saved=anchor();
        require(pane->navigate(base+"/sub"),"long child");
        scroll(136);
        pane->goBack();
        require(anchor()==saved && qAbs(view->rowAt(0)-80)<=1 && pane->selectedItems().size()==2,"anchor back");
        pane->goForward();
        require(qAbs(view->rowAt(0)-136)<=1,"anchor forward");
        QFile before(local+(pane==left?"/aaa1":"/aaa2"));
        require(before.open(QIODevice::WriteOnly),"insert");
        before.close();
        pane->upOne();
        require(anchor()==saved,"insert before");
        if (pane==right) {
          tabBar->setCurrentIndex(tabs[1]);
          require(right->navigate("/long"),"other endpoint");
          scroll(42);
          tabBar->setCurrentIndex(tabs[0]);
          require(anchor()==saved,"tab anchor");
        }
        pane->navigate(base+"/sub");
        require(QFile::remove(local+"/"+saved),"remove anchor");
        pane->upOne();
        require(view->rowAt(0)>=79 && view->rowAt(0)<=83,"missing anchor");
        pane->navigate(base+"/sub");
        pane->setFilter("file1*.txt");
        pane->upOne();
        require(view->rowAt(0)>0 && view->rowAt(0)<int(pane->entries().size()),"filtered anchor");
        pane->setFilter({});
        pane->selectNames({"file001.txt"});
        require(view->rowAt(0)<10,"explicit target");
        scroll(61);
        QApplication::processEvents();
        require(view->rowAt(0)==61,"manual scroll");
      }
      qInfo("PASS scroll anchors");
      return;
    }
    if (args.first()=="views" || args.first()=="restoreViews") {
      const bool save=args.first()=="views";
      for (auto *pane:{left,right}) {
        const auto base=pane==left?qEnvironmentVariable("SYNC_ROOT")+"/a/right":QString("/");
        const auto child=QDir(base).filePath("quick");
        auto *h=pane->view()->horizontalHeader();
        auto action=[&](int offset) {
          h->customContextMenuRequested(QPoint(10,10));
          auto *popup=qobject_cast<QMenu*>(QApplication::activePopupWidget());
          auto *item=popup->actions()[h->count()+offset];
          require(item->isEnabled(),"view command");
          item->trigger();
          popup->close();
        };
        const auto width=pane==left?365:422;
        const auto general=h->sectionSize(0);
        require(pane->navigate(child),"view child");
        if (save) {
          action(2);
          h->resizeSection(0,width);
          h->moveSection(h->visualIndex(0),1);
          action(-1);
          pane->changeSort(0,false);
          pane->setPartialName("Alpha");
          action(2);
        }
        require(pane->navigate(base) && h->sectionSize(0)==general,"general");
        if (pane==right) {
          tabBar->setCurrentIndex(tabs[1]);
          require(right->navigate("/quick") && h->sectionSize(0)==general,"second server");
          tabBar->setCurrentIndex(tabs[0]);
        }
        require(pane->navigate(child) && h->sectionSize(0)==width && h->visualIndex(0)==1 &&
                !h->isSectionHidden(h->count()-1) && pane->history->analysis.root.isEmpty() &&
                pane->partialName().isEmpty() && h->model()->headerData(0,Qt::Horizontal).toString().contains("▾"),
                "specific view");
        if (!save) {
          action(3);
          require(h->sectionSize(0)==general && h->isSectionHidden(h->count()-1),"restore general");
        }
      }
      qInfo()<<"PASS folder views"<<save;
      return;
    }
    if (args.first()=="selection") {
      for (auto *pane:{left,right}) {
        auto root=qEnvironmentVariable("SYNC_ROOT")+"/a/right";
        const auto base=pane==left?root:QString("/");
        const auto child=QDir(base).filePath("quick");
        require(pane->navigate(base),"selection root");
        pane->selectNames({"alpha","beta"});
        auto *view=pane->view();
        auto focus=[&]{return u8(pane->entries().at(view->currentIndex().row()).name);};
        auto before=focus();
        require(pane->navigate(child),"selection child");
        view->clearSelection();
        pane->sortByColumn(1);
        QFile added(root+(pane==left?"/added1":"/added2"));
        require(added.open(QIODevice::WriteOnly),"added");
        added.close();
        pane->goBack();
        require(pane->selectedItems().size()==2 && pane->selectedItems().contains("alpha") &&
                pane->selectedItems().contains("beta") && focus()==before,"restored names and focus");
        pane->goForward();
        require(pane->selectedItems().isEmpty(),"empty forward");
        pane->upOne();
        require(pane->selectedItems().size()==2,"return up");
        if (pane==right) {
          tabBar->setCurrentIndex(tabs[1]);
          require(right->navigate("/") && right->selectedItems().isEmpty(),"independent tab");
          tabBar->setCurrentIndex(tabs[0]);
          require(right->selectedItems().size()==2,"tab restore");
        }
        pane->navigate(child);
        pane->setFilter("alpha");
        pane->upOne();
        require(pane->selectedItems()==QStringList{"alpha"},"mask");
        pane->setFilter({});
        pane->selectNames({"alpha",pane==left?"added1":"added2"});
        pane->navigate(child);
        require(added.remove(),"delete fixture");
        pane->goBack();
        require(pane->selectedItems()==QStringList{"alpha"},"deleted");
        pane->selectNames({"plain"});
        require(pane->selectedItems()==QStringList{"plain"},"explicit override");
      }
      qInfo("PASS selection history");
      return;
    }
    if (args.first()=="paired") {
      const auto base=qEnvironmentVariable("SYNC_ROOT")+"/b/right/pair";
      require(left->navigate(base) && right->navigate("/pair"),"pair");
      actSync->setChecked(true);
      auto enter=[&](FilePanel *a,QString name){
        require(a->navigate(a->path()+"/"+name),"enter paired");
        a->onEnterDir(name);
      };
      auto up=[](FilePanel *a){a->upOne(); a->onLeaveDir();};
      auto confirm=[&](bool yes) {
        QTimer::singleShot(0,&window,[yes]{
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          syncTest::require(box,"confirmation");
          box->button(yes?QMessageBox::Yes:QMessageBox::No)->click();
        });
        syncBanner->create->click();
      };
      enter(left,"new");
      require(syncBanner->isVisible() && syncBanner->status->text().contains("/pair/new") &&
              right->path()=="/pair" && syncBanner->create->isEnabled(),"expected path");
      confirm(false);
      syncBanner->retry->click();
      require(right->path()=="/pair" && syncBanner->create->isEnabled(),"cancelled");
      enter(left,"deeper");
      up(left);
      require(right->path()=="/pair" && syncBanner->isVisible(),"no skip");
      up(left);
      require(right->path()=="/pair" && syncBanner->isHidden(),"restored");
      enter(left,"new");
      confirm(true);
      require(right->path()=="/pair/new" && syncBanner->isHidden(),"remote create");
      up(left);
      enter(right,"local");
      confirm(true);
      require(left->path()==base+"/local" && syncBanner->isHidden(),"local create");
      up(right);
      for (auto name:{"block","denied"}) {
        enter(left,name);
        require(syncBanner->isVisible() && !syncBanner->create->isEnabled() &&
                right->path()=="/pair","conflict or denied");
        up(left);
      }
      enter(left,"denied");
      syncBanner->stop->click();
      require(!actSync->isChecked() && syncBanner->isHidden(),"unlink");
      qInfo("PASS synchronized navigation recovery");
      return;
    }
    if (args.first()=="quick") {
      actHidden->setChecked(false);
      const auto root=qEnvironmentVariable("SYNC_ROOT");
      for (auto *panel:{left,right}) {
        const auto base=panel->isRemote()?QString("/quick"):root+"/a/right/quick";
        require(panel->navigate(base),"enter");
        auto *field=panel->findChild<QLineEdit*>("quickFilter");
        auto *count=panel->findChild<QLabel*>("quickHits");
        require(field && field->isVisible() && count,"filter row");
        const auto other=panel==left?right:left;
        const auto before=other->entries().size();
        const auto requests=root+"/.filter";
        QFile marker(requests);
        require(marker.open(QIODevice::WriteOnly),"audit");
        marker.close();
        panel->selectNames({"Alpha.txt","beta.txt"});
        field->setFocus();
        field->setText("lPH");
        require(panel->selectedItems()==QStringList{"Alpha.txt"} && count->text().endsWith("3") &&
                panel->entries().size()==4 && panel->entries()[0].isParent,"partial name and folder");
        require(panel->setFilter("*.txt") && count->text().endsWith("2"),"combined mask");
        field->setText("missing");
        require(panel->entries().size()==1 && panel->selectedItems().isEmpty(),"no invisible targets");
        QKeyEvent escape(QEvent::KeyPress,Qt::Key_Escape,Qt::NoModifier);
        QApplication::sendEvent(field,&escape);
        require(field->text().isEmpty() && panel->filter()=="*.txt" &&
                other->entries().size()==before,"escape and isolation");
        panel->setFilter({});
        field->setText("lph");
        QApplication::processEvents();
        marker.remove();
        if (panel==right) {
          tabBar->setCurrentIndex(tabs[1]);
          require(field->text().isEmpty(),"other tab");
          tabBar->setCurrentIndex(tabs[0]);
          require(field->text()=="lph","restored tab");
        }
        panel->setFilter("*.txt");
        require(panel->navigate(base+"/Alpha dir") && field->text().isEmpty() &&
                panel->filter()=="*.txt","directory reset");
      }
      qInfo("PASS quick filters");
      return;
    }
    auto menu = [&](FilePanel * pane, int index, bool hidden, bool trigger) {
      auto * header = pane->view()->horizontalHeader();
      const int n = pane->isRemote() ? 7 : 6;
      header->customContextMenuRequested(QPoint(10,10));
      auto * popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      require(popup && popup->actions().size()==n+6,"columns");
      auto actions = popup->actions();
      require(!actions[0]->isEnabled() && actions[0]->isChecked(),"name fixed");
      require(actions[index]->isChecked()!=hidden && header->isSectionHidden(index)==hidden,"column state");
      if (trigger) actions[index]->trigger();
      popup->close();
    };
    for (auto * pane : {left,right}) {
      const int index = pane==left ? 1 : 4;
      const bool initial = args.first()=="initial";
      pane->selectNames({"plain"});
      const auto path = pane->path();
      const auto title = pane->view()->model()->headerData(index,Qt::Horizontal);
      menu(pane,index,!initial && (args.first()=="restart" || pane==right),initial);
      require(pane->selectedItems().contains("plain") && path==pane->path() &&
              title==pane->view()->model()->headerData(index,Qt::Horizontal),"stable selection");
      if (initial) {
        menu(pane,index,true,true);
        menu(pane,index,false,true);
      }
    }
    for (auto * pane : {left,right}) {
      auto * h = pane->view()->horizontalHeader();
      auto * port = h->viewport();
      auto mouse = [&](QEvent::Type event,int x) {
        const QPoint p(x,h->height()/2);
        QMouseEvent e(event,QPointF(p),QPointF(port->mapToGlobal(p)),
            event==QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
            event==QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,Qt::NoModifier);
        QApplication::sendEvent(port,&e);
      };
      auto drag = [&](int x,int to) {
        mouse(QEvent::MouseButtonPress,x);
        mouse(QEvent::MouseMove,(x+to)/2);
        mouse(QEvent::MouseMove,to);
        mouse(QEvent::MouseButtonRelease,to);
      };
      auto title = [&](int col) { return pane->view()->model()->headerData(col,Qt::Horizontal).toString(); };
      const int col = pane==left ? 2 : 1;
      const int width = pane==left ? 143 : 110;
      if (args.first()=="initial") {
        const auto before = title(0);
        drag(h->sectionViewportPosition(col)+h->sectionSize(col)-1,h->sectionViewportPosition(col)+width-1);
        require(h->sectionSize(col)==width,"mouse resize");
        drag(h->sectionViewportPosition(col)+20,8);
        require(title(0)==before,"no accidental sorting");
        menu(pane,col,false,true);
        menu(pane,col,true,true);
        const auto prior = title(col);
        mouse(QEvent::MouseButtonPress,15);
        mouse(QEvent::MouseButtonRelease,15);
        require(title(col)!=prior && title(0)!=before,"logical click after move");
        pane->selectNames({"plain"});
        require(pane->selectedItems().contains("plain") &&
                !pane->view()->currentIndex().siblingAtColumn(0).data(Qt::DecorationRole).isNull(),"name and icon");
      }
      if (args.first()=="reset" && pane==left) {
        require(h->logicalIndex(0)==0 && h->sectionSize(col)==118,"layout reset");
      } else {
        require(h->visualIndex(col)==0 && h->sectionSize(col)==width,"layout retained");
      }
      if (args.first()=="restart" && pane==left) {
        h->customContextMenuRequested(QPoint(10,10));
        auto * popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        popup->actions().at(h->count()+1)->trigger();
        popup->close();
        menu(pane,1,true,false);
      }
    }
    tabBar->setCurrentIndex(tabs[1]);
    menu(right,4,true,false);
    tabBar->setCurrentIndex(tabs[0]);
    if (args.first()=="restart") {
      left->view()->horizontalHeader()->customContextMenuRequested(QPoint(10,10));
      auto * popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      auto *restore=popup->findChild<QAction*>("restoreColumns");
      require(restore,"restore columns");
      restore->trigger();
      popup->close();
      menu(left,1,false,false);
      menu(right,4,true,false);
    }
    if (args.first()=="initial") for (auto * pane : {left,right}) {
      const auto prior = gShowHidden;
      auto * model = pane->view()->model();
      auto find = [&](QString name) {
        for (int r=0; r<model->rowCount(); ++r)
          if (model->index(r,0).data()==name) return model->index(r,0);
        return QModelIndex();
      };
      gShowHidden = false;
      pane->setFilter({});
      require(!find(".hidden").isValid() && find("plain").isValid(),"hidden off");
      gShowHidden = true;
      pane->setFilter(".h*");
      require(find(".hidden").isValid() && !find("plain").isValid(),"filtered");
      pane->setFilter({});
      pane->sortByColumn(1);
      for (QString name : {"plain",".hidden",".folder",".link"}) {
        auto index = find(name);
        require(index.isValid() && index.data(FileNameDelegate::Hidden).toBool()==name.startsWith('.'),"marker");
        pane->selectNames({name});
        require(pane->selectedItems().contains(name),"hidden selectable");
        for (bool dark : {false,true}) {
          auto render = [&](QAbstractItemDelegate * delegate,QStyle::State flags) {
            QImage image(250,30,QImage::Format_ARGB32_Premultiplied);
            image.fill(dark ? Qt::black : Qt::white);
            QPainter painter(&image);
            QStyleOptionViewItem opt;
            opt.initFrom(pane->view());
            opt.rect=image.rect();
            opt.decorationSize=QSize(16,16);
            opt.state=QStyle::State_Active | QStyle::State_Enabled | flags;
            opt.palette.setColor(QPalette::Text,dark ? Qt::white : Qt::black);
            opt.palette.setColor(QPalette::Base,dark ? Qt::black : Qt::white);
            delegate->paint(&painter,opt,index);
            painter.end();
            return image;
          };
          auto * actual = pane->view()->itemDelegateForColumn(0);
          QStyledItemDelegate reference;
          for (QStyle::State state : {QStyle::State_None,QStyle::State_Selected,QStyle::State_HasFocus}) {
            const auto normal = render(&reference,state), styled = render(actual,state);
            if (state==QStyle::State_None && name.startsWith('.')) {
              require(normal.copy(0,0,18,30)!=styled.copy(0,0,18,30),"dim icon");
              require(normal.copy(25,0,220,30)!=styled.copy(25,0,220,30),"dim name");
            } else require(normal==styled,"unchanged selection, focus or regular");
          }
        }
      }
      require(!find("..").data(FileNameDelegate::Hidden).toBool(),"parent");
      gShowHidden=prior;
      pane->setFilter({});
    }
    for (auto * pane : {left,right}) {
      auto * model = pane->view()->model();
      auto * header = pane->view()->horizontalHeader();
      auto row = [&](QString name) {
        for (int i=0; i<model->rowCount(); ++i) if (model->index(i,0).data()==name) return i;
        return -1;
      };
      auto arrow = [&](int i,QString mark) { return model->headerData(i,Qt::Horizontal).toString().endsWith(mark); };
      const bool local = pane==left;
      if (args.first()=="initial") {
        pane->selectNames({"alpha"});
        header->sectionClicked(local ? 3 : 2);
        require(row("beta")>=0 && row("beta")<row("alpha"),"timestamps");
        auto * sort = window.findChild<QMenu *>(local ? "sortLeft" : "sortRight");
        require(sort,"sort menu");
        auto choose = [&](int col) {
          sort->aboutToShow();
          for (auto * action : sort->actions()) if (action->data().toInt()==col) { action->trigger(); return; }
          require(false,"sort option");
        };
        choose(local ? 0 : 1);
        if (!local) choose(1);
        require(pane->selectedItems()==QStringList{"alpha"},"retain selected name");
        const auto prior = pane->path();
        pane->navigate(QDir(prior).filePath(".folder"));
        pane->navigate(prior);
      }
      require(local ? arrow(0,"▴") : arrow(1,"▾"),"persistent arrow");
      require(row("alpha")>=0 && row("beta")>=0 && (row("alpha")<row("beta"))==local,"sort order");
      require(row("..")<=0,"parent first");
      if (!local && args.first()=="reset") {
        header->moveSection(header->visualIndex(1),2);
        require(arrow(1,"▾"),"stable after move");
        menu(pane,1,false,true);
        require(arrow(0,"▴") && row("alpha")<row("beta"),"fallback");
      }
    }
  };
