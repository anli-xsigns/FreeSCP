  uiCmd["profiles-test"] = [&](const QStringList &args) {
    using syncTest::require;
    using namespace directorySync;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto first=root+"/local",second=root+"/second";
    const bool fresh=args.first()=="create";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qgetenv("TEST_PORTS").split(',').first().toInt();
    o.user="test";
    if (fresh) require(saveSite("Original",o),"site");
    require(loadSite("Original",o),"retained site");
    o.password=qgetenv("TEST_PASS").split(',').first().toStdString();
    require(connectWith(o),"server");
    const auto scope=bookmarkScope(right);
    if (fresh) require(directoryPairs::store(scope,{},{"Docs",first,"/kept"}),"pair");
    require(directoryPairs::read(scope).size()==1,"navigation retained");
    auto test=[&](bool local) {
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *list=d->findChild<QComboBox*>("syncProfiles");
        auto *direction=d->findChild<QComboBox*>("syncDirection");
        auto *exclude=d->findChild<QLineEdit*>("syncExclude");
        auto *apply=d->findChild<QPushButton*>("syncApply");
        auto click=[&](QString id) { d->findChild<QPushButton*>(id)->click(); };
        auto name=[&](QString action,QString text) {
          QTimer::singleShot(0,d,[text] {
            auto *input=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            require(input,"name prompt");
            input->setTextValue(text);
            input->accept();
          });
          click("profile-"+action);
        };
        const auto target=local ? "Local" : "Mixed";
        if (fresh) {
          if (!local) {
            auto *pairs=d->findChild<QComboBox*>("syncDirectoryPairs");
            require(pairs && pairs->count()==2,"original pair");
            emit pairs->activated(1);
          }
          direction->setCurrentIndex(1);
          exclude->setText("*.ignore; skip/");
          name("new",target);
          name("copy","Spare");
          name("rename","Renamed");
          NamedPair other=namedPairs().first();
          other.id.clear();
          require(!savePair(other,"renamed"),"duplicate rejected");
          QTimer::singleShot(0,d,[] {
            auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            box->button(QMessageBox::Yes)->click();
          });
          click("profile-delete");
        }
        if (!fresh && local) {
          list->setCurrentIndex(list->findText("Mixed",Qt::MatchStartsWith));
          QTimer::singleShot(0,d,[] {
            auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            require(box && box->text().contains("original connections"),"refuse another endpoint");
            box->accept();
          });
          click("profile-load");
          require(static_cast<ProfileBar*>(list->parentWidget())->current().left==root+"/other","keep paths");
        }
        const int index=list->findText(target,Qt::MatchStartsWith);
        require(index>0,"retained profile");
        list->setCurrentIndex(index);
        direction->setCurrentIndex(0);
        exclude->clear();
        click("profile-load");
        require(direction->currentIndex()==1 && exclude->text()=="*.ignore; skip/" && !apply->isEnabled(),"restore");
        auto *bar=static_cast<ProfileBar*>(list->parentWidget());
        auto pair=bar->current();
        require(pair.left==first && pair.right==(local?second:"/kept"),"restored paths");
        const auto key=pair.scope();
        pair.options.trackDeletes=true;
        require(key!=pair.scope(),"different rule scope");
        click("syncCompare");
        require(apply->isEnabled() && !QFile::exists(first+"/sample"),"preview only");
        exclude->setText("*.tmp");
        require(!apply->isEnabled(),"stale preview");
        d->reject();
      });
      if (local) {
        const auto path=fresh ? first : root+"/other";
        showDialog(&window,path,second,true,Profile::local(path,second),"Local");
      } else doSync();
    };
    test(true);
    test(false);
    require(namedPairs().size()==2,"only two profiles");
    for (const auto &entry : namedPairs()) {
      require(!entry.refs.join("").contains(u8(o.password)),"no credentials");
      if (!fresh && entry.name=="Mixed") {
        auto impostor=o;
        impostor.siteId="replacement";
        auto ref=Profile::remote(impostor,"SFTP");
        require(entry.refs.last()!=ref.key+"@"+ref.endpoint,"stable reference");
      }
    }
    qInfo()<<"PASS named profiles"<<args.first();
  };
