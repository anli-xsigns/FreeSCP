  uiCmd["system-type-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root=qEnvironmentVariable("SYNC_ROOT");
    gShowHidden=true;
    require(left->navigate(root+"/a"),"folder");
    const auto type=systemType::lookup("doc.pdf",false);
    qInfo()<<type.label;
    require(!type.label.isEmpty() && type.label!="PDF file","system PDF type");
#ifdef Q_OS_MACOS
    const auto apple=systemType::apple("pdf");
    if (!apple.label.isEmpty() && !apple.icon.isNull()) {
      require(type.label==apple.label && !type.icon.isNull(),"system PDF icon");
      qInfo()<<"PASS native PDF icon";
    } else qInfo()<<"PASS MIME fallback without system services";
#else
    require(QMimeDatabase().mimeTypeForFile("doc.pdf",QMimeDatabase::MatchExtension).name()=="application/pdf","system MIME");
#endif
    require(systemType::lookup("x.UNKNOWNEXT9876",false).label.contains("UNKNOWNEXT9876"),"fallback");
    require(systemType::lookup("plain",false).label=="File","extensionless");
    auto *model=left->view()->model();
    int column=-1;
    for (int i=0;i<model->columnCount();++i)
      if (model->headerData(i,Qt::Horizontal).toString()=="Type") column=i;
    require(column>=0,"type column");
    left->sortByColumn(column);
    for (int n=0;n<24;++n) {
      require(left->navigate(root+(n%2?"/a":"/b")),"navigate");
      QString prev;
      bool seen=false;
      for (int i=0;i<model->rowCount();++i) {
        const auto name=model->index(i,0).data().toString();
        const auto *entry=left->entryNamed(name);
        if (!entry || entry->isParent) continue;
        const auto label=model->index(i,column).data().toString();
        require(!label.isEmpty() && label==left->typeOf(*entry),"displayed type");
        const auto icon=model->index(i,0).data(Qt::DecorationRole).value<QIcon>();
        require(!icon.pixmap(16,16).isNull() && icon.cacheKey()==left->iconFor(*entry).cacheKey(),"correct icon");
        if (!entry->isDir) {
          require(QString::compare(prev,label,Qt::CaseInsensitive)<=0,"type order");
          prev=label;
        }
        if (name==(n%2?"doc.pdf":"sample.png")) seen=true;
      }
      require(seen,"current folder");
    }
    qInfo()<<"PASS system file types, fallback, sort, icons and navigation";
  };
