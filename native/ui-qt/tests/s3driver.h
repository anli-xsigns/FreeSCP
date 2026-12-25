  uiCmd["s3-test"] = [&](const QStringList &args) {
    using syncTest::require;
    engine::ConnectOptions profile;
    profile.protocol=engine::Protocol::S3;
    profile.host="store.invalid";
    profile.port=9000;
    profile.user="fixture";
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
