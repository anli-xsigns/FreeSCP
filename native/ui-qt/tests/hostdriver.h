  uiCmd["recipient-test"] = [&](const QStringList &) {
    using syncTest::require;
    engine::ConnectOptions fixture;
    fixture.host="first.invalid";
    fixture.user="user";
    fixture.port=22;
    fixture.password="sample";
    require(saveSite("Fixture",fixture),"site fixture");
    qputenv("WINSCP_LOGIN_SELECT_SITE","Fixture");
    for (int change:{0,1,2,0}) {
      QTimer::singleShot(0,&window,[&] {
        auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        require(dialog && dialog->findChild<QLineEdit*>("loginHost")->text()=="first.invalid","selected site");
        if (change==1) dialog->findChild<QLineEdit*>("loginHost")->setText("second.invalid");
        if (change==2) dialog->findChild<QLineEdit*>("loginKey")->setText("/fixture/key");
        dialog->accept();
      });
      const auto login=showLoginDialog(&window);
      require(login.ok && login.o.password==(change?"":"sample"),"saved credential scope");
    }
    qunsetenv("WINSCP_LOGIN_SELECT_SITE");
    const QString literal="<b>literal</b>";
    QTimer::singleShot(0,&window,[&] {
      auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      bool found=false;
      for (auto *label:dialog->findChildren<QLabel*>())
        if (label->text().contains(literal)) found=label->textFormat()==Qt::PlainText && !label->openExternalLinks();
      require(found,"literal server label");
      dialog->reject();
    });
    QString dest="/",name;
    showRemoteCopyDialog(&window,false,{literal},dest,name);
    qInfo()<<"PASS original recipient, host and key changes, literal labels";
  };
  uiCmd["host-test"] = [&](const QStringList &args) {
    using syncTest::require;
    require(QGuiApplication::platformName()=="offscreen","isolated clipboard");
    const auto phase=args.first(),port=qEnvironmentVariable("TEST_PORT");
    const auto old=qEnvironmentVariable("TEST_FP"), next=qEnvironmentVariable("NEW_FP");
    QTimer::singleShot(0,&window,[&] {
      auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *table=d->findChild<QTreeWidget*>();
      auto *search=d->findChild<QLineEdit*>("keySearch");
      auto *input=d->findChild<QLineEdit*>("compareKey");
      auto *status=d->findChild<QLabel*>("comparison");
      auto *replace=d->findChild<QPushButton*>("replaceKey");
      auto *remove=d->findChild<QPushButton*>("removeKey");
      require(table->topLevelItemCount()>=2,"port isolation");
      search->setText("127.0.0.1:"+port);
      require(table->currentItem() && table->currentItem()->text(1)==port,"search");
      require(table->currentItem()->text(3)==old,"stored fingerprint");
      d->findChild<QPushButton*>("copyPublic")->click();
      require(QApplication::clipboard()->text()==qEnvironmentVariable("TEST_KEY"),"OpenSSH key");
      d->findChild<QPushButton*>("copyHash")->click();
      input->setText(QApplication::clipboard()->text());
      require(input->text()==old && status->text()=="Match","fingerprint");
      input->setText("SHA256:bad");
      require(status->text()=="Invalid comparison value" && !replace->isEnabled(),"invalid");
      input->setText(next);
      require(status->text()=="Mismatch" && !replace->isEnabled(),"fingerprint cannot authorize");
      input->setText(qEnvironmentVariable("NEW_KEY"));
      require(status->text()=="Mismatch" && replace->isEnabled(),"public comparison");
      if (phase!="inspect") {
        QTimer::singleShot(0,d,[&] {
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          require(box && box->text().contains(old) && box->text().contains(port) &&
                  (phase=="remove" || box->text().contains(next)) &&
                  box->defaultButton()==box->button(QMessageBox::Cancel),"confirmation");
          box->button(phase=="cancel" ? QMessageBox::Cancel : QMessageBox::Yes)->click();
        });
        (phase=="remove" ? remove : replace)->click();
      }
      d->accept();
    });
    hostkeys::show(&window);
    qInfo()<<"PASS host key"<<phase;
  };
