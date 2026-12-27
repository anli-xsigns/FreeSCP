  uiCmd["s3-test"] = [&](const QStringList &args) {
    using syncTest::require;
    engine::ConnectOptions profile;
    profile.protocol=engine::Protocol::S3;
    profile.host="store.invalid";
    profile.port=9000;
    profile.user="fixture";
    if (args.first()=="prefix") {
      profile.proxyMethod=3;
      profile.proxyHost="127.0.0.1";
      profile.proxyPort=qEnvironmentVariableIntValue("TEST_PORT");
      profile.password="fixture";
      profile.remoteDir="/sample";
      profile.s3Region="eu-central-1";
      require(connectWith(profile),"S3 connect");
      if (args.at(1)=="preview") {
        QTimer dialog;
        bool seen=false;
        QObject::connect(&dialog,&QTimer::timeout,&window,[&] {
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          if (!box) return;
          require(box->text().contains("/sample/img/") && box->text().contains("/sample/new/") &&
                  box->text().contains("Objects: 4") && box->text().contains("Deletions: 4") &&
                  box->detailedText().contains("img/sub/x y") && box->defaultButton()==box->button(QMessageBox::Cancel),
                  "safe preview");
          seen=true;
          box->reject();
        });
        dialog.start(25);
        require(right->path().startsWith("/sample"),"bucket pane");
        runPrefix(right,"img","/sample/new",true);
        require(seen,"preview displayed");
        qInfo()<<"PASS S3 prefix preview";
        return;
      }
      s3Prefix::Plan invalid;
      require(!invalid.prepare("/sample/img","/sample/img",true) &&
              !invalid.prepare("/sample/img","/sample/img/sub",true) &&
              !invalid.prepare("/sample/img","/other/img2",true),"invalid targets");
      auto preview=[](s3Prefix::Plan &plan,bool move) {
        if (!plan.prepare("/sample/img","/sample/new",move)) {
          qWarning()<<"preview"<<plan.error<<plan.rows.size();
          syncTest::require(false,"prepare prefix");
        }
        syncTest::require(plan.rows.size()==4 && plan.bytes==6,"nested and markers");
      };
      s3Prefix::Plan plan;
      int copies=0;
      plan.record=[&](QString action,QString,QString,bool ok) {if (ok && action==FscText::tr("Copy")) ++copies;};
      const auto phase=args.at(1);
      preview(plan,phase!="duplicate");
      if (phase=="cancel") plan.cancelled=[&]{return copies==2;};
      const bool ok=plan.execute();
      qInfo()<<phase<<plan.error<<copies;
      if (phase=="delete" || phase=="copy") {
        require(!ok && plan.execute() && copies==4,"retry only pending steps");
      } else if (phase=="changed-target") {
        require(!ok && !plan.execute(),"changed destination");
      } else require(ok==(phase=="duplicate" || phase=="move"),"result");
      qInfo()<<"PASS S3 prefix"<<phase;
      return;
    }
    const bool first=args.first()=="save";
    if (first) require(saveSite("legacy",profile),"S3 defaults");
    else {
      require(loadSite("legacy",profile) && profile.s3Region=="us-east-1" &&
              !profile.s3Virtual && profile.s3Token.empty(),"legacy defaults");
      require(loadSite("new",profile) && profile.host=="store.invalid" && profile.port==9000 &&
              profile.s3Virtual && profile.s3Region=="eu-central-1" && profile.s3Token.empty(),"restart");
    }
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *token=d->findChild<QLineEdit*>("s3Token");
      auto *region=d->findChild<QLineEdit*>("s3Region");
      auto *style=d->findChild<QComboBox*>("s3Style");
      auto *protocol=d->findChild<QComboBox*>("loginProtocol");
      require(region && region->isVisible() && token && token->isVisible() &&
              token->echoMode()==QLineEdit::Password && token->text().isEmpty(),"S3 controls");
      auto *port=d->findChild<QSpinBox*>("loginPort");
      require(port->value()==9000,"profile port");
      int s3=protocol->currentIndex();
      token->setText("temporary");
      protocol->setCurrentIndex(0);
      require(token->text().isEmpty() && !token->isVisible() && !region->isVisible() && !style->isVisible(),"non-S3");
      protocol->setCurrentIndex(s3);
      if (first) {
        require(port->value()==443,"new HTTPS default");
        port->setValue(9000);
        region->setText("eu-central-1");
        style->setCurrentIndex(1);
        token->setText(qEnvironmentVariable("TEST_S3_TOKEN"));
        d->accept();
      } else d->reject();
    });
    const auto result=showLoginDialog(&window,&profile);
    if (first) {
      auto saved=result.o;
      require(saved.port==9000,"custom endpoint port");
      require(result.ok && !saved.s3Token.empty() && saveSite("new",saved),"S3 save");
    }
    qInfo()<<"PASS S3 profile"<<args;
  };
