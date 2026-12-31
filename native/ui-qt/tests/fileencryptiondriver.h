  uiCmd["file-key"] = [&](const QStringList &args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto phase=args.first();
    engine::ConnectOptions o;
    o.host="127.0.0.1";o.port=qEnvironmentVariableIntValue("SYNC_PORT");o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.encryptFiles=true;
    require(engine::validFileKey(engine::generateFileKey()) && !engine::validFileKey("") &&
      !engine::validFileKey(std::string(64,'g')),"key validation");
    QFile f(root+"/fixture");
    require(f.open(QIODevice::ReadOnly),"fixture");
    o.fileKey=f.readAll().toStdString();
    if (phase=="save") {
      auto saved=o;saved.password.clear();
      require(saveSite("Test",saved),"save metadata");
      engine::ConnectOptions meta;
      require(siteMetadata("Test",meta) && meta.encryptFiles && meta.fileKey.empty(),"no clear key");
      require(!loadSite("Test",meta),"no silent fallback");
      QTimer::singleShot(0,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *button=d->findChild<QPushButton*>("fileEncryption");
        require(button && button->isVisible(),"SFTP option");
        QTimer::singleShot(0,d,[&]{
          auto *keyDialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *edit=keyDialog->findChild<QLineEdit*>("fileKey");
          require(edit && edit->echoMode()==QLineEdit::Password && s8(edit->text())==o.fileKey,"masked key");
          keyDialog->reject();
        });
        button->click();
        auto *proto=d->findChild<QComboBox*>("loginProtocol");
        for (int i=1;i<=4;++i) { proto->setCurrentIndex(i);require(!button->isVisible(),"other protocol"); }
        d->reject();
      });
      showLoginDialog(&window,&saved);
      return;
    }
    require(connectWith(o),"encrypted SFTP");
    std::string error;
    auto local=[&](QString name){return s8(root+"/left/"+name);};
    engine::listRemoteDir("/",&error,true);
    if (phase=="write") {
      require(engine::uploadToRemote(local("Grün.txt"),"/",&error),"upload");
      require(engine::uploadToRemote(local("zero"),"/",&error),"empty");
      int handle=engine::openParallelConnection(&error);
      require(handle>0 && engine::uploadVia(handle,local("queued"),"/",&error),"queue upload");
      engine::closeParallelConnection(handle);
    } else if (phase=="read") {
      for (const auto &name:QStringList{"Grün.txt","zero","Vorlage.txt","leer","plain"})
        require(engine::downloadFromRemote(s8("/"+name),s8(root+"/out"),&error),"download");
      int handle=engine::openParallelConnection(&error);
      require(handle>0 && engine::downloadVia(handle,"/queued",s8(root+"/out"),&error),"queue download");
      engine::closeParallelConnection(handle);
    } else if (phase=="confirm") {
      engine::TransferSettings settings;
      settings.confirmedPlainPath="/plain";
      require(engine::uploadToRemote(local("plain"),"/",&error,false,&settings),"approved plain overwrite");
    } else if (phase=="corrupt") {
      require(!engine::downloadFromRemote("/broken",s8(root+"/out"),&error),"broken header");
    } else {
      require(!engine::uploadToRemote(local("plain"),"/",&error),"cancel plain overwrite");
    }
    require(!logView->toPlainText().contains(u8(o.fileKey)),"no key in session log");
  };
