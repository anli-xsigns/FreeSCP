  uiCmd["finder-test"] = [&](const QStringList &) {
    using syncTest::require;
    const auto root = qEnvironmentVariable("SYNC_ROOT");
    require(QFile::exists(root + "/.sync-test"), "private fixture");
    engine::ConnectOptions o;
    o.host = "127.0.0.1";
    o.user = "test";
    o.password = qgetenv("SYNC_PASSWORD").toStdString();
    o.port = qEnvironmentVariableIntValue("SYNC_PORT");
    require(connectWith(o), "Finder SFTP");
    window.showNormal();
    window.raise();
    window.activateWindow();
    window.setGeometry(10, 65, 970, 660);
    left->navigate(root + "/internal");
    auto wait = [&](auto ready) {
      QElapsedTimer timer;
      timer.start();
      while (!ready()) {
        require(timer.elapsed() < 45000, "Finder timeout");
        QCoreApplication::processEvents(QEventLoop::AllEvents, 40);
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
      }
    };
    auto signal = [&](QString name, QPoint point) {
      QFile file(root + "/" + name);
      require(file.open(QIODevice::WriteOnly), "coordinates");
      file.write(QByteArray::number(point.x()) + " " + QByteArray::number(point.y()));
      file.close();
    };
    auto internal = left->onDropFiles;
    left->onDropFiles = [internal](FilePanel * src, const QStringList & names) {
      qInfo() << "internal" << names;
      internal(src, names);
    };
    auto promise = right->onPromiseDrag;
    right->onPromiseDrag = [promise](const QStringList & names, auto ended) {
      qInfo() << "promises" << names;
      return promise(names, ended);
    };
    auto drop = right->onDropExternal;
    right->onDropExternal = [drop](FilePanel * dest, const QStringList & paths) {
      for (const auto & path : paths) qInfo() << "dropped" << QFileInfo(path).fileName();
      drop(dest, paths);
    };
    QObject observer;
    QObject::connect(queueModel, &QStandardItemModel::itemChanged, &observer, [&](QStandardItem * item) {
      if (item->column() == 6) qInfo() << "queue" << item->row() << item->text() << queueDock->isVisible();
    });
    wait([&] { return window.isVisible() && right->view()->viewport()->width() > 100; });
    auto * view = right->view();
    auto centre = [](QTableView * table) { return table->viewport()->mapToGlobal(table->viewport()->rect().center()); };
    const bool offscreen = QApplication::platformName() == "offscreen";
    if (offscreen) {
      right->onDropExternal(right, {root + "/source/Grüner Ordner", root + "/source/Probe Datei.bin"});
      wait([&] { return nextJob == 2 && pendingTransfers.empty() && running.empty(); });
      right->refresh();
    } else {
    signal("in", centre(view));
    for (int count : {2, 4, 6}) {
      wait([&] { return nextJob >= quint64(count) && pendingTransfers.empty() && running.empty(); });
      require(nextJob == quint64(count) && queueDock->isVisible(), "one job per item");
      for (int i = count - 2; i < count; ++i) require(queueModel->item(i, 6)->text() == "done", "complete");
      if (count == 6) break;
      if (count == 4) wait([&] { return QFile::exists(root + "/closed"); });
      right->refresh();
      QStringList names;
      for (const auto & e : right->entries()) if (!e.isParent && !u8(e.name).startsWith('.')) names << u8(e.name);
      require(names.size() == 2, "mixed selection");
      right->selectNames(names);
      view->setFocus();
      require(right->selectedItems().size() == 2, "selected both");
      const auto point = view->viewport()->mapToGlobal(QPoint(view->viewport()->width() * 2 / 3,
          view->visualRect(view->currentIndex()).center().y()));
      if (count == 4) signal("left", centre(left->view()));
      signal(count == 2 ? "out" : "again", point);
    }
    qInfo() << "PASS Finder import, export and internal drag";
    }
    auto deliver = finderDelivery();
    const auto dest = root + "/collision";
    const QString file = "Probe Datei.bin";
    int rejected = 0;
    auto done = [&](bool ok) { require(!ok, "rejected delivery"); ++rejected; };
    pauseAll->trigger();
    deliver(file, root + "/aborted", done);
    cancelJobs({nextJob});
    require(rejected == 1 && !QFile::exists(root + "/aborted"), "cancel cleanup");
    deliver(file, dest, done);
    QFile collision(dest);
    require(collision.open(QIODevice::WriteOnly) && collision.write("keep") == 4, "raced target");
    collision.close();
    resumeAll->trigger();
    wait([&] { return rejected == 2; });
    require(collision.open(QIODevice::ReadOnly) && collision.readAll() == "keep", "never replace");
    QFile deny(root + "/.deny");
    require(deny.open(QIODevice::WriteOnly), "deny nested read");
    deny.close();
    for (const auto & e : right->entries()) if (!e.isParent && e.isDir) {
      deliver(u8(e.name), root + "/denied", done);
      break;
    }
    wait([&] { return rejected == 3; });
    require(statusOf(nextJob).startsWith("failed") && !QFile::exists(root + "/denied") &&
            QDir(root).entryList({".freescp-*"}, QDir::Hidden | QDir::Dirs).isEmpty(), "failed tree cleanup");
    qInfo() << "PASS cancelled, raced target, denied nested file and cleanup";
  };
