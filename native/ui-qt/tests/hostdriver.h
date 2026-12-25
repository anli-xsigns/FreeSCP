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
