  uiCmd["load-test"] = [&](const QStringList &args) {
    using syncTest::require;
    const int cycles=args.first().toInt();
    require(cycles==1 || cycles==13,"cycle count");
    constexpr int files=100000, jobs=10000;
    // Prepare a reproducible engine result before timing, with no network I/O.
    std::vector<engine::DirEntry> source(files);
    for (int i=0;i<files;++i) {
      const auto n=(i*7919)%files;
      auto &e=source[i];
      e.name="item-"+std::to_string(100000+n)+(n%2?".bin":".txt");
      e.size=n+1;
      e.modified="2026-01-02 03:04";
      e.rights="rw-r--r--";
    }
    right->sessionList=[&](const QString &path,std::string*) {
      if (path=="/late") {
        right->navigate("/empty");
        return source;
      }
      return path=="/bulk"?source:std::vector<engine::DirEntry>{};
    };
    right->setRemote("Synthetic");
    right->navigate("/empty");
    queueDock->show();
    window.activateWindow();
    QApplication::processEvents();
    auto benchmark=[&](const char *phase,QTableView *view,auto load) {
      struct Paint final : QObject {
        QElapsedTimer clock;
        qint64 first=-1;
        QTableView *view=nullptr;
        bool eventFilter(QObject*,QEvent *e) override {
          if (first<0 && e->type()==QEvent::Paint && view->model()->rowCount()>0) first=clock.elapsed();
          return false;
        }
      } probe;
      view->setFocus();
      QApplication::processEvents();
      probe.view=view;
      view->viewport()->installEventFilter(&probe);
      QList<qint64> samples;
      std::atomic<bool> done{false};
      probe.clock.start();
      std::thread input([&]{
        do {
          const auto sent=probe.clock.elapsed();
          QMetaObject::invokeMethod(&probe,[&,sent]{
            QKeyEvent down(QEvent::KeyPress,Qt::Key_Down,Qt::NoModifier);
            QApplication::sendEvent(view,&down);
            samples.append(probe.clock.elapsed()-sent);
          },Qt::QueuedConnection);
          std::this_thread::sleep_for(std::chrono::milliseconds(15));
        } while (!done.load());
      });
      load();
      view->viewport()->repaint();
      auto complete=probe.clock.elapsed();
      done=true;
      input.join();
      QCoreApplication::sendPostedEvents(&probe,QEvent::MetaCall);
      require(probe.first>=0 && !samples.isEmpty(),"visible load");
      std::sort(samples.begin(),samples.end());
      const auto p95=samples[(samples.size()*95-1)/100];
      struct rusage usage{};
      getrusage(RUSAGE_SELF,&usage);
      auto peak=usage.ru_maxrss;
#ifdef Q_OS_MACOS
      peak/=1024;
#endif
      qInfo("LOAD %s first_ms=%lld complete_ms=%lld events=%d p95_ms=%lld peak_KiB=%ld",
          phase,(long long)probe.first,(long long)complete,int(samples.size()),(long long)p95,long(peak));
      if (cycles>1) require(p95<=200,"navigation latency");
    };
    auto *const original=right->view()->model();
    const auto modelCount=right->findChildren<QAbstractItemModel*>().size();
    for (int cycle=0;cycle<cycles;++cycle) {
      benchmark("directory",right->view(),[&]{require(right->navigate("/bulk"),"load");});
      require(right->entries().size()==files && right->entries().front().name=="item-100000.txt","listing");
      if (cycles>1) {
        const QStringList name{"item-100008.txt"};
        right->selectNames(name);
        right->changeSort(1,false);
        require(right->selectedItems()==name && right->entries().front().size==files,"sorted");
        require(right->setFilter("*.txt") && right->entries().size()==files/2 &&
                right->selectedItems()==name,"filtered");
        right->refresh();
        require(right->selectedItems()==name,"refresh");
        right->setFilter({});
        right->changeSort(0,true);
      }
      if (cycles>1) require(!right->navigate("/late") && right->path()=="/empty","late result rejected");
      else right->navigate("/empty");
      require(right->entries().empty() && !right->view()->model()->rowCount(),"empty");
      benchmark("queue",queueView,[&]{
        for (int n=1;n<=jobs;++n) {
          transfer::Job job;
          job.id=n;
          job.source="/bulk/file-"+QString::number(n);
          job.destination="/out/file-"+QString::number(n);
          job.operation="Copy";
          const auto r=queueAdd(job,100,false);
          queueModel->item(r,0)->setData(job.id);
          jobRows.insert(job.id,queueModel->index(r,0));
        }
        for (int n=1;n<=jobs;++n) {
          queueCell(rowOf(n),3,"50%");
          totals.update(n,50,1);
        }
      });
      require(totals.remaining==jobs*50 && totals.rate==jobs && totals.percent()==50,"totals");
      for (int n=1;n<=jobs;++n) {
        require(rowOf(n)==n-1 && queueModel->item(n-1,0)->data().toULongLong()==quint64(n),"identity");
        totals.remove(n);
      }
      if (cycles==1) {
        jobRows.clear();
        queueModel->removeRows(0,jobs);
      } else {
        // Populate terminal statuses without 10,000 unrelated toolbar refreshes.
        {
          QSignalBlocker signalsBlocked(queueModel);
          for (int n=1;n<=jobs;++n) queueStatus(rowOf(n),"cancelled");
        }
        refreshActions();
        btnClear->click();
        require(jobRows.empty() && records.empty() && pendingTransfers.empty(),"cancel cleanup");
      }
      require(totals.empty() && !queueModel->rowCount(),"retired jobs");
      QEventLoop rest;
      QTimer::singleShot(2000,&rest,&QEventLoop::quit);
      rest.exec();
      require(right->view()->model()==original && !original->rowCount() &&
              right->findChildren<QAbstractItemModel*>().size()==modelCount &&
              queueView->model()==queueModel && running.empty(),"model lifetime");
      qInfo("IDLE %d",cycle);
      QThread::msleep(100);
    }
    right->sessionList={};
    right->setLocal();
    qInfo("PASS load");
  };
