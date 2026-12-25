  uiCmd["openrules-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    const auto program=root+"/Open App";
    const auto alternative=root+"/Alternative App";
    auto prefs=[&](bool add,bool cancel) {
      QTimer::singleShot(0,&window,[&] {
        auto * d=qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto * table=d->findChild<QTableWidget *>("openRulesTable");
        auto * addRule=d->findChild<QPushButton *>("addRule");
        auto * remove=d->findChild<QPushButton *>("removeRule");
        auto * ok=d->findChild<QDialogButtonBox *>(QString(),Qt::FindDirectChildrenOnly)->button(QDialogButtonBox::Ok);
        auto * tabs=d->findChild<QTabWidget *>();
        tabs->setCurrentWidget(table->parentWidget());
        if (add) {
          for (auto suffix : {".TXT","txt"}) {
            addRule->click();
            table->setFocus();
            const auto row=table->rowCount()-1;
            table->item(row,0)->setText(suffix);
            table->item(row,1)->setText(program);
          }
          ok->click();
          require(d->isVisible(),"reject duplicate");
          table->setCurrentCell(1,0);
          remove->click();
        } else {
          require(table->rowCount()==1,"saved");
          table->setCurrentCell(0,0);
          remove->click();
        }
        if (cancel) d->reject();
        else ok->click();
      });
      showPreferences();
    };
    if (args.first()=="save") {
      prefs(true,false);
      require(openRules::program("x.Txt")==program,"saved rule");
      prefs(false,true);
      require(openRules::program("x.Txt")==program,"cancelled removal");
      return;
    }
    require(openRules::program("x.txt")==program,"restart");
    auto wait=[&](int ms) { uiCmd.at("wait")({QString::number(ms)}); };
    auto line=[&](QString app,int n) {
      for (int step=0;step<50;++step) {
        QFile file(app+".log");
        if (file.open(QIODevice::ReadOnly)) {
          auto paths=QString::fromUtf8(file.readAll()).split("\n",Qt::SkipEmptyParts);
          if (paths.size()>n) return paths[n];
        }
        wait(40);
      }
      return QString();
    };
    QString fallback;
    systemOpen=[&](QString file){fallback=file; return true;};
    alternativeApp=[&](QString missing){require(missing==program,"missing app"); return alternative;};
    engine::ConnectOptions o;
    o.host="127.0.0.1"; o.port=qEnvironmentVariableIntValue("SYNC_PORT"); o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString(); o.protocol=engine::Protocol::Sftp;
    require(connectWith(o),"connect");
    left->navigate(root+"/left");
    left->onActivated();
    left->selectNames({"default.file"});
    doOpen();
    require(fallback==root+"/left/default.file","system selection");
    left->selectNames({"local space.TXT"});
    doOpen();
    require(line(program,0)==root+"/left/local space.TXT","literal local argument");
    right->onActivated();
    right->selectNames({"server space.txT"});
    right->view()->doubleClicked(right->view()->currentIndex());
    auto temp=line(program,1);
    require(temp.endsWith("/server space.txT") && watchSession->value(temp)==visibleSession(),"watched remote path");
    QFile file(temp);
    require(file.open(QIODevice::WriteOnly) && file.write("edited")==6,"save temporary copy");
    file.close();
    wait(900);
    uiCmd.at("waitidle")({});
    require(QFile::rename(program,program+".moved"),"missing fixture");
    left->onActivated();
    left->selectNames({"local space.TXT"});
    doOpen();
    require(line(alternative,0)==root+"/left/local space.TXT","alternative");
    prefs(false,false);
    require(openRules::read().isEmpty(),"removed");
    systemOpen=[](QString){return false;};
    alternativeApp=[](QString){return QString();};
  };
