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
      require(connectWith(options), "connect test endpoint");
      tabs << tabBar->currentIndex();
      tabBar->setTabText(tabs.last(), "Same");
    }
    tabBar->setCurrentIndex(tabs[0]);
    left->navigate(qEnvironmentVariable("SYNC_ROOT")+"/a/right");
    auto menu = [&](FilePanel * pane, int index, bool hidden, bool trigger) {
      auto * header = pane->view()->horizontalHeader();
      const int n = pane->isRemote() ? 6 : 4;
      header->customContextMenuRequested(QPoint(10,10));
      auto * popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      require(popup && popup->actions().size()==n+2,"columns");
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
    tabBar->setCurrentIndex(tabs[1]);
    menu(right,4,true,false);
    tabBar->setCurrentIndex(tabs[0]);
    if (args.first()=="restart") {
      left->view()->horizontalHeader()->customContextMenuRequested(QPoint(10,10));
      auto * popup = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      popup->actions().last()->trigger();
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
  };
