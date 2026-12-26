  uiCmd["storage-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const bool shell=args.first()=="scp";
    engine::ConnectOptions o;
    o.host="127.0.0.1";
    o.port=qEnvironmentVariableIntValue("SYNC_PORT");
    o.user="test";
    o.password=qgetenv("SYNC_PASSWORD").toStdString();
    o.protocol=shell ? engine::Protocol::Scp : engine::Protocol::Sftp;
    require(connectWith(o),"test connection");
    if (shell) {
      storage::Progress state;
      auto test=storage::measure("/home/test",true,true,state);
      qInfo() << "block records" << state.count.load() << test.entries.keys() << test.entries.value(test.root).complete;
      require(test.entries.value(test.root).complete && test.entries.value(test.root).total>0,"shell blocks");
      require(!test.entries.value("/home/test/data/middle").inode.isEmpty(),"hardlink detected");
      auto ranked=storage::rank(test);
      require(!ranked.rows.isEmpty() && ranked.missing.isEmpty(),"SSH ranking");
      for (const auto &entry:ranked.rows)
        require(entry.value==test.entries.value(entry.path).own && !entry.path.endsWith("/link"),"SSH disk units and link");
      auto prior=test.entries.value(test.root).total;
      test.erase("/home/test/data/middle");
      test.aggregate();
      require(test.entries.value(test.root).total==prior,"hardlink remains");
      auto special=storage::measure("/home/test/- test ' $() &",true,true,state);
      require(special.entries.size()==3 && special.entries.value(special.root).complete,"literal shell path");
      qInfo() << "PASS SSH block tree, hardlink deduplication, quoted root and symlink";
      return;
    }
    gShowHidden=true;
    for (auto * pane : {left,right}) {
      const auto base=pane==left ? qEnvironmentVariable("SYNC_ROOT")+"/local" : QString();
      const auto root=base+"/data";
      pane->navigate(root);
      pane->onActivated();
      auto & scan=pane->history->analysis;
      require(scan.entries.isEmpty(),"no implicit scan");
      auto start = [&](QString path,bool yes=true) {
        QTimer::singleShot(0,&window,[yes] {
          auto * box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          require(box && box->text().contains("recursively"),"confirm scope");
          box->button(yes?QMessageBox::Yes:QMessageBox::Cancel)->click();
        });
        analyzeStorage(pane,path);
      };
      start(root,false);
      require(scan.entries.isEmpty(),"cancel before scan");
      start(root);
      auto * view=pane->view();
      auto * model=view->model();
      const int col=model->columnCount()-1;
      auto usage = [&](QString name) {
        for (int row=0;row<model->rowCount();++row)
          if (model->index(row,0).data()==name) return model->index(row,col);
        return QModelIndex();
      };
      auto ratio = [&](QString name,int percent) {
        auto idx=usage(name);
        require(idx.isValid() && idx.data(storage::Bar::Ratio).isValid() &&
                qRound(idx.data(storage::Bar::Ratio).toDouble()*100)==percent,"ratio");
        QImage image(206,24,QImage::Format_ARGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        QStyleOptionViewItem opt;
        opt.rect=image.rect();
        view->itemDelegateForColumn(col)->paint(&painter,opt,idx);
        painter.end();
        int green=0;
        for (int x=0; x<206; ++x) if (image.pixelColor(x,21)==QColor("#32ad65")) ++green;
        require(green==2*percent,"green width");
      };
      qInfo() << "measured" << root << scan.entries.value(root).total << scan.listings;
      ratio("nested",60); ratio("middle",30); ratio(".small",10); ratio("empty",0);
      require(usage("middle").row()<usage("empty").row() && pane->sizeOf("nested")==0,"mixed order and transfer size");
      const int visits=scan.listings;
      QTimer::singleShot(0,&window,[] {
        auto *dialog=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *table=dialog->findChild<QTableWidget*>();
        dialog->findChild<QSpinBox*>()->setValue(2);
        require(table->rowCount()==2 && table->item(0,0)->text()=="nested/large" &&
          table->item(0,1)->text()=="60" && table->item(1,1)->text()=="30","top two");
        dialog->accept();
      });
      largestFiles(pane);
      require(pane->path()==root+"/nested" && pane->selectedItems()==QStringList{"large"},"reveal ranked file");
      pane->goBack();
      auto copy=scan;
      copy.entries[root+"/large"]=copy.entries.value(root+"/nested/large");
      copy.entries[root+"-outside/file"]=copy.entries.value(root+"/large");
      copy.entries[root+"/middle"].complete=false;
      auto ranked=storage::rank(copy);
      require(ranked.rows.size()==3 && ranked.rows.first().path==root+"/large" &&
              ranked.missing.contains(root+"/middle") && scan.listings==visits,"ties, names, scope and missing");
      qInfo()<<"PASS ranked files, missing values, cached navigation"<<root;
      pane->setFilter("middle");
      ratio("middle",30);
      pane->setFilter({});
      pane->navigate(root+"/nested");
      ratio("large",100);
      pane->goBack();
      require(scan.listings==visits,"cached child");
      if (pane==left) {
        QFile file(root+"/nested/large");
        require(file.open(QIODevice::Append) && file.write("12345")==5,"external change");
        file.close();
        pane->navigate(root+"/nested");
        require(scan.entries.value(root).stale && !usage("large").data(storage::Bar::Ratio).isValid(),"mark stale");
        pane->goBack();
      }
      start(root+"/nested");
      require(scan.listings==visits+1 && scan.entries.value(root).total==(pane==left ? 105 : 100),"subtree only");
      pane->goBack();
      pane->selectNames({"middle",".small"});
      auto confirm=gConfirmDelete;
      gConfirmDelete=true;
      const auto before=scan.entries.value(root).total;
      doDelete();
      require(scan.entries.value(root).total==before && pane->entryNamed("middle"),"cancel delete");
      gConfirmDelete=false;
      doDelete();
      gConfirmDelete=confirm;
      require(scan.entries.value(root).total==(pane==left ? 65 : 60) && scan.listings==visits+1,"multi delete without scan");
      ratio("nested",100);
      pane->selectNames({"nested"});
      gConfirmDelete=false;
      doDelete();
      gConfirmDelete=confirm;
      require(scan.entries.value(root).total==0 && !scan.entries.contains(root+"/nested/large"),"delete subtree");
      ratio("empty",0);
      if (pane==right) {
        start("/deletion");
        pane->selectNames({"mixed"});
        gConfirmDelete=false;
        doDelete();
        gConfirmDelete=confirm;
        require(scan.entries.value("/deletion").total==0 && scan.entries.contains("/deletion/mixed") &&
                scan.listings==4,"automatic partial deletion recheck");
        qInfo() << "PASS partial removal rechecks only affected branch";
        start("/partial");
        require(scan.entries.value("/partial").stale && !usage("denied").data(storage::Bar::Ratio).isValid(),"partial permission");
        QTimer::singleShot(80,&window,[] {
          auto * d=qobject_cast<QProgressDialog *>(QApplication::activeModalWidget());
          if (d) d->cancel();
        });
        start("/slow");
        require(scan.cancelled,"in-flight cancel");
        qInfo() << "PASS denied branch and cancellation in flight";
      }
      pane->displayUsage(false);
      require(view->isColumnHidden(col),"hide analysis");
      storage::Progress stop;
      stop.stop=true;
      require(!storage::measure(root,pane->isRemote(),false,stop).entries.value(root).complete,"cancelled tree");
      storage::Progress denied;
      require(!storage::measure(root+"/missing",pane->isRemote(),false,denied).entries.value(root+"/missing").complete,"unavailable");
      qInfo() << "PASS ratios, green pixels, filtering, cached navigation, subtree, multi delete, cancellation" << root;
    }
  };
