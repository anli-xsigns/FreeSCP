    extern bool installFixtureIcon(const QString &);
    const auto dir=left->path();
    auto touch=[&](QString name) {
      QFile f(dir+"/"+name);
      require(f.open(QIODevice::WriteOnly),"fixture document");
    };
    touch("a.txt");
    touch("b.txt");
    touch("bad.png");
    require(installFixtureIcon(dir+"/a.txt"),"Finder custom icon");
    auto paint=[&](QString name,QColor color) {
      QImage fixture(128,128,QImage::Format_RGB32);
      fixture.fill(color);
      require(fixture.save(dir+"/"+name),"image fixture");
    };
    paint("c.png",Qt::blue);
    for (int i=0;i<100;++i) touch("scroll"+QString::number(i)+".txt");
    paint("z.jpg",Qt::yellow);
    auto enable=[&](bool on) {
      QSettings s;
      s.setValue("panel/finderIcons",on);
      s.setValue("panel/thumbnails",on);
      left->artwork.configure();
      right->artwork.configure();
    };
    enable(true);
    require(left->navigate(dir),"reload");
    auto *view=left->view();
    auto find=[&](const QString &name){
      auto *model=view->model();
      for (int row=0;row<model->rowCount();++row)
        if (model->index(row,0).data().toString()==name) return model->index(row,0);
      return QModelIndex();
    };
    auto color=[&](QString name) {
      const auto index=find(name);
      if (!index.isValid()) return QColor();
      const auto icon=left->artwork.icon(index);
      if (icon.isNull()) return QColor();
      const auto image=icon.pixmap(24,24).toImage();
      return image.pixelColor(image.width()/2,image.height()/2);
    };
    wait([&]{return color("a.txt").isValid() && color("b.txt").isValid() &&
      color("bad.png").isValid() && color("c.png").blue()>220;});
    const auto red=color("a.txt");
    require(red.red()>210 && red.green()<80 && color("b.txt")!=red,"individual Finder icon");
    paint("c.png",Qt::green);
    wait([&]{return color("c.png").green()>220 && color("c.png").blue()<40;});
    require(QFile::rename(dir+"/c.png",dir+"/d.png"),"rename");
    paint("c.png",Qt::blue);
    require(left->navigate(dir),"refresh rename");
    for (int i=0;i<18;++i) view->scrollTo(find(i%2?"z.jpg":"a.txt"));
    wait([&]{return color("z.jpg").green()>210 && color("z.jpg").red()>210;});
    view->scrollToTop();
    wait([&]{return color("d.png").green()>210 && color("c.png").blue()>210;});
    auto *remoteModel=right->view()->model();
    for (int i=0;i<remoteModel->rowCount();++i)
      require(!remoteModel->index(i,0).data(localArtwork::Loader::PathRole).isValid(),"no remote requests");
    enable(false);
    require(!color("c.png").isValid(),"disabled");
    signal("artwork");
