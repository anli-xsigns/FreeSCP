#pragma once

#ifdef Q_OS_MACOS
QString nativeWindowTitle(quintptr view);
#endif
namespace tabTest {
template<class Submit>
void jobs(bool ssh, QTabBar * tabs, FilePanel * left, FilePanel * right, QStandardItemModel * model, QPushButton * clear, Submit submit, const std::function<void()> & removeFiles,const std::function<void(bool)> &network)
{
  using syncTest::require;
  const auto root = qEnvironmentVariable("SYNC_ROOT");
  const auto base = root + "/jobs";
  transfer::Job copy, second;
  copy.source = "/local/file";
  copy.destination = "/remote/file";
  copy.upload = true;
  second.source = "/remote";
  second.destination = "/out";
  second.download = true;
  require(copy.conflicts(second), "directory overlaps a write");
  second.source = "/remote/file.filepart";
  require(copy.conflicts(second), "partial path protected");
  second.source = "/remote/other";
  require(!copy.conflicts(second), "independent files");
  transfer::Totals totals;
  totals.add(1, 100);
  totals.add(2, 200);
  totals.update(1, 40, 10);
  totals.update(1, 40, 10);
  totals.update(2, 60, 20);
  require(totals.remaining == 200 && totals.rate == 30 && totals.secondsLeft() == 7, "absolute parallel totals");
  totals.add(3, -1);
  require(totals.secondsLeft() < 0 && totals.unknown == 1, "unknown folder size");
  totals.remove(3);
  totals.remove(2);
  totals.update(2, 90, 40);
  require(totals.remaining == 60 && totals.rate == 10 && totals.secondsLeft() == 6, "ignore late updates");
  auto * view = left->window()->findChild<QTableView *>("transferQueue");
  require(view && view->model() == model && model->columnCount() == 11, "queue columns");
  auto write = [](QString path, QByteArray value) {
    QFile f(path);
    require(f.open(QIODevice::WriteOnly) && f.write(value) == value.size(), "write fixture");
  };
  auto read = [](QString path) {
    QFile f(path);
    require(f.open(QIODevice::ReadOnly), "read result");
    return f.readAll();
  };
  auto wait = [] {
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] { if (!gTransferRunning.load()) loop.quit(); });
    poll.start(20);
    QTimer::singleShot(18000, &loop, &QEventLoop::quit);
    if (gTransferRunning.load()) loop.exec();
    require(!gTransferRunning.load(), "queue drained");
  };
  auto selectRows = [&](QList<int> rows) {
    view->clearSelection();
    for (int row : rows)
      view->selectionModel()->select(model->index(row, 0), QItemSelectionModel::Rows | QItemSelectionModel::Select);
  };
  auto action = [&](QString title, bool enabled = true) {
    for (auto * a : view->findChildren<QAction *>()) if (a->objectName() == "queue." + title) {
      require(a->isEnabled() == enabled, "queue action enabled");
      if (enabled) a->trigger();
      return;
    }
    qFatal("missing queue action");
  };
  auto status = [&](int i) { return model->item(i, 6)->text(); };
  for (auto dir : {"/one", "/two", "/out", "/other", "/one/sub"}) require(QDir().mkpath(base + dir), "job dirs");
  left->navigate(base + "/out");
  const auto original = engine::transferSettings();
  auto pauseTransfers = [&] {
    clear->click();
    auto delay = [](int ms) {
      QEventLoop loop;
      QTimer::singleShot(ms, &loop, &QEventLoop::quit);
      loop.exec();
    };
    auto until = [&](auto predicate) {
      QElapsedTimer elapsed;
      elapsed.start();
      while (!predicate() && elapsed.elapsed() < 22000) delay(20);
      require(predicate(), "waiting for pause checkpoint");
    };
    const auto remote = root + (ssh ? "/Slow/" : "/Slow/Slow/");
    const QByteArray payload = QByteArray("01234567").repeated(128 * 1024);
    write(base + "/one/pause.bin", payload);
    auto limited = original;
    limited.speedLimitKB = 256;
    limited.resume = 2;
    engine::setTransferSettings(limited);
    for (bool upload : {true, false}) {
      const auto target = upload ? remote + "pause.bin" : base + "/out/pause.bin";
      if (upload) right->onDropExternal(right, {base + "/one/pause.bin"});
      else left->onDropFiles(right, {"pause.bin"});
      selectRows({0});
      until([&] { return QFileInfo(target).size() > 0; });
      action("pauseSelected");
      require(status(0) == "pause requested", "request before acknowledgement");
      until([&] { return status(0) == "paused"; });
      delay(250);
      const auto before = QFileInfo(target).size();
      delay(1200);
      qInfo("Paused %s %s bytes %lld -> %lld", ssh ? "SFTP" : "FTP", upload ? "upload" : "download",
            static_cast<long long>(before), static_cast<long long>(QFileInfo(target).size()));
      require(before > 0 && before < payload.size() && QFileInfo(target).size() == before, "no writes while paused");
      action("resumeSelected");
      wait();
      require(status(0) == "done" && read(target) == payload && model->rowCount() == 1, "resume without duplication");
      clear->click();
    }
    if (ssh) {
      write(base + "/one/pair.bin", payload);
      write(base + "/one/neighbor.bin", payload.left(128 * 1024));
      right->onDropExternal(right, {base + "/one/pair.bin", base + "/one/neighbor.bin"});
      selectRows({0});
      action("pauseSelected");
      until([&] { return status(0) == "paused" && status(1) == "done"; });
      require(read(remote + "neighbor.bin") == payload.left(128 * 1024), "parallel neighbor completed");
      action("cancelSelected");
      wait();
      require(status(0) == "cancelled", "cancel parked worker");
      clear->click();
      write(base + "/one/move-pause.bin", payload);
      submit({base + "/one/move-pause.bin"}, right->path(), false, true, true);
      until([&] { return QFileInfo(remote + "move-pause.bin").size() > 0; });
      action("pauseAll");
      until([&] { return status(0) == "paused"; });
      selectRows({0});
      action("cancelSelected");
      wait();
      require(read(base + "/one/move-pause.bin") == payload && status(0) == "cancelled", "paused move preserved");
      action("resumeAll");
      clear->click();
    }
    engine::setTransferSettings(original);
    action("pauseAll");
    left->onDropExternal(left, {base + "/one/pause.bin"});
    selectRows({0});
    action("pauseSelected");
    write(base + "/one/next", "next");
    left->onDropExternal(left, {base + "/one/next"});
    require(status(0) == "paused" && status(1) == "paused", "new work held globally");
    action("resumeAll");
    wait();
    require(status(0) == "paused" && status(1) == "done", "individual pause preserved");
    action("cancelSelected");
    require(status(0) == "cancelled", "cancel paused");
    clear->click();
    qInfo("PASS pause and resume with measured bytes");
    action("pauseAll");
    const QStringList files{"one.bin", "two.bin", "three.bin", "four.bin", "five.bin"};
    QStringList sources;
    for (const auto & f : files) {
      sources << base + "/one/" + f;
      write(sources.last(), f.toUtf8());
    }
    auto * queue = static_cast<transfer::QueueView *>(view);
    auto names = [&] {
      QStringList list;
      for (int row = 0; row < model->rowCount(); ++row) list << model->item(row, 1)->text();
      return list;
    };
    auto id = [&](int row) { return model->item(row, 0)->data().toULongLong(); };
    if (ssh) right->onDropExternal(right, sources);
    else left->onDropExternal(left, sources);
    require(names() == files && queue->priority(id(1)) == FscText::tr("Normal"), "initial FIFO");
    selectRows({1, 3});
    action("high");
    require(names().mid(0, 2) == QStringList({"two.bin", "four.bin"}) &&
            queue->selectedWaiting().size() == 2, "stable multi boost");
    selectRows({2});
    action("low");
    require(names().last() == "one.bin", "low priority last");
    selectRows({1});
    action("higher");
    require(names().first() == "four.bin", "within group");
    action("lower");
    require(names().first() == "two.bin", "move back");
    const auto beforeDrag = names();
    selectRows({3});
    const auto selected = queue->selectedWaiting();
    require(queue->priority(id(0)) == FscText::tr("High") && names() == beforeDrag, "preview does not mutate");
    queue->reorder(selected, id(0), true);
    require(names() == QStringList({"two.bin", "five.bin", "four.bin", "three.bin", "one.bin"}) &&
            queue->priority(id(1)) == FscText::tr("High") && status(1) == "paused", "drop adopts target priority");
    const auto expected = names();
    QStringList starts;
    QElapsedTimer clock;
    clock.start();
    const auto changed = QObject::connect(model, &QStandardItemModel::dataChanged, [&](const QModelIndex & index) {
      if (index.column() == 6 && status(index.row()) == "active") {
        starts << model->item(index.row(), 1)->text();
        qInfo() << "Queue start" << clock.elapsed() << starts.last();
      }
    });
    action("resumeAll");
    require(status(0) == "active" && status(1) == (ssh ? "active" : "waiting"), "correct available slots");
    wait();
    QObject::disconnect(changed);
    require(starts == expected, "visible order equals start log");
    for (const auto & f : files)
      require(read((ssh ? remote : base + "/out/") + f) == f.toUtf8(), "priority transfer bytes");
    clear->click();
    qInfo("PASS priority and order");
    if (!ssh) return;
    limited.speedLimitKB = 512;
    limited.resume = 0;
    engine::setTransferSettings(limited);
    for (const auto * error : {"Permission denied", "Authentication failed", "Host key changed", "No space", "No such file"})
      require(!transfer::transient(QString("Connection lost: ") + error), "permanent error wins");
    QList<qint64> waits;
    qint64 scheduled = -1;
    const auto trace = QObject::connect(model, &QStandardItemModel::dataChanged, [&](const QModelIndex & index) {
      if (index.column() != 6) return;
      const auto state = status(index.row());
      if (state.startsWith("Retry ") && scheduled < 0) {
        scheduled = clock.elapsed();
        require(state.contains("/3 at ") && state.contains(" · "), "retry details");
      } else if (state == "active" && scheduled >= 0) {
        waits << clock.elapsed() - scheduled;
        scheduled = -1;
      }
      qInfo() << "retry" << clock.elapsed() << state;
    });
    for (const QString name : {"retry-up.bin", "retry-down.bin", "denied.bin", "retry-move.bin", "retry-changed.bin",
                               "retry-cancel.bin", "retry-remove.bin", "retry-forever.bin"}) {
      if (engine::sessionLost()) require(engine::reconnect().ok, "reset fixture connection");
      scheduled = -1;
      waits.clear();
      const bool down = name == "retry-down.bin";
      const QString source = (down ? remote : base + "/one/") + name;
      write(source, payload);
      if (down) {
        right->refresh();
        left->onDropFiles(right, {name});
      } else if (name == "retry-move.bin") submit({source}, right->path(), false, true, true);
      else right->onDropExternal(right, {source});
      if (qEnvironmentVariableIsSet("TEST_NETWORK") && (name=="retry-up.bin" || down)) {
        until([&]{return status(0).startsWith("Retry ");});
        auto before=tabs->currentIndex();
        auto directory=right->path();
        network(true);
        delay(600);
        require(status(0)==FscText::tr("Waiting for network") && waits.empty(),"outage holds retry");
        network(false);
        delay(350);
        require(waits.empty() && before==tabs->currentIndex() && directory==right->path(),"debounce and selection");
        qInfo()<<"PASS network hold and three wake events"<<name;
      }
      if (name == "retry-changed.bin" || name == "retry-cancel.bin" || name == "retry-remove.bin") {
        until([&] { return status(0).startsWith("Retry "); });
        selectRows({0});
        if (name == "retry-changed.bin") {
          action("pauseSelected");
          delay(500);
          require(status(0) == "paused" && waits.empty(), "no retry while paused");
          write(source, "changed");
          action("resumeSelected");
          wait();
          require(status(0).contains("source missing or changed"), "reject changed source");
        } else {
          const bool remove = name == "retry-remove.bin";
          action(remove ? "removeSelected" : "cancelSelected");
          delay(450);
          require(waits.empty() && (remove ? !model->rowCount() : status(0) == "cancelled"), "stop pending retry");
        }
        clear->click();
        continue;
      }
      until([&] { return model->rowCount() && (status(0) == "done" || status(0).startsWith("failed")); });
      wait();
      if (name == "retry-forever.bin") {
        qInfo() << "retry waits" << waits;
        require(waits.size() == 3 && waits[0] >= 285 && waits[1] >= 570 && waits[2] >= 1140 &&
                waits[0] < waits[1] && waits[1] < waits[2], "limited increasing retries");
      } else require(waits.size() == int(down || name == "retry-up.bin"), "retry count");
      if (down || name == "retry-up.bin")
        require(status(0) == "done" && read((down ? base + "/out/" : remote) + name) == payload, "retry bytes");
      else {
        const QString expectedFailure = name == "denied.bin" ? "Permission denied" :
            name == "retry-move.bin" ? "move outcome uncertain" : "retries: 3/3";
        require(status(0).contains(expectedFailure) && read(source) == payload, "terminal failure");
      }
      clear->click();
    }
    QObject::disconnect(trace);
    engine::setTransferSettings(original);
    QSettings saved(root + "/state/transfer-history.ini", QSettings::IniFormat);
    saved.beginGroup("completed");
    for (const QString file : {"retry-up.bin", "retry-down.bin", "retry-forever.bin"}) {
      int found = 0;
      for (const auto & key : saved.childKeys()) {
        const auto row = QJsonDocument::fromJson(saved.value(key).toByteArray()).array();
        if (QFileInfo(row[4].toString()).fileName() != file) continue;
        ++found;
        const bool failed = file == "retry-forever.bin";
        qInfo() << "history" << file << row[6].toInteger() << row[7].toString() << row[8].toInt();
        require(row[8].toInt() == (failed ? 4 : 2) && row[7].toString() == (failed ? "Failed" : "Success") &&
                row[6].toInteger() > 0, "one history record with total attempts and bytes");
      }
      require(found == 1, "no duplicate retry history");
    }
    qInfo("PASS outage recovery");
  };
  auto settings = original;
  settings.fileNameCase = 1;
  engine::setTransferSettings(settings);
  if (ssh) {
    require(right->path() == "/Slow", "ssh session");
    auto limited = original;
    limited.speedLimitKB = 384;
    limited.resume = 2;
    engine::setTransferSettings(limited);
    const auto payload = QByteArray("slow-data").repeated(128 * 1024);
    write(base + "/one/nav.bin", payload);
    write(root + "/Fast/mark", "selected");
    const auto otherPayload = QByteArray("otherdata").repeated(192 * 1024);
    write(root + "/Fast/nav.bin", otherPayload);
    const auto fastLabel = tabs->tabText(1), slowLabel = tabs->tabText(2);
    tabs->setTabText(1, "Shared");
    tabs->setTabText(2, "Shared");
    require(QDir().mkpath(root + "/Slow/sub"), "remote subdirectory");
    for (bool upload : {true, false}) {
      if (upload) right->onDropExternal(right, {base + "/one/nav.bin"});
      else left->onDropFiles(right, {"nav.bin"});
      require(status(0) == "active" && queueNavigation, "detached worker");
      if (upload) {
        left->navigate(base + "/one");
        left->onActivated();
        left->selectNames({"nav.bin"});
        removeFiles();
        require(read(base + "/one/nav.bin") == payload &&
                static_cast<QMainWindow *>(left->window())->statusBar()->currentMessage().contains("Transfer in progress"),
                "source deletion guarded");
      }
      left->navigate(base + "/other");
      right->navigate("/Slow/sub");
      require(left->path() == base + "/other" && right->path() == "/Slow/sub", "both panels navigate");
      tabs->setCurrentIndex(0);
      require(!right->isRemote(), "switch local");
      tabs->setCurrentIndex(1);
      require(right->path() == "/Fast" && status(0) == "active", "switch remote");
      right->selectNames({"mark"});
      if (upload) {
        left->navigate(base + "/other");
        left->onDropFiles(right, {"nav.bin"});
        qInfo() << "cross-session" << status(0) << status(1) << model->item(0, 9)->text()
                << model->item(1, 9)->text() << model->item(1, 7)->text() << engine::canDetachTransfer();
        require(model->rowCount() == 2 && status(0) == "active" && status(1) == "active" && model->item(1, 7)->text().endsWith("/Fast/nav.bin") &&
                model->item(0, 9)->text() != model->item(1, 9)->text(), "other session queued");
      }
      wait();
      require(status(0) == "done" && tabs->currentIndex() == 1 && right->path() == "/Fast" &&
              right->selectedItems().contains("mark"), "no jump or selection loss");
      require(read(upload ? root + "/Slow/nav.bin" : base + "/out/nav.bin") == payload, "original target bytes");
      if (upload) require(status(1) == "done" && read(base + "/other/nav.bin") == otherPayload, "other session bytes");
      clear->click();
      tabs->setCurrentIndex(2);
      right->navigate("/Slow");
      left->navigate(base + "/out");
    }
    for (bool disconnect : {false, true}) {
      const QString file = disconnect ? "retry-peer.bin" : "stop-peer.bin";
      write(base + "/one/" + file, payload);
      write(root + "/Fast/" + file, otherPayload);
      right->onDropExternal(right, {base + "/one/" + file});
      tabs->setCurrentIndex(1);
      right->refresh();
      left->navigate(base + "/other");
      left->onDropFiles(right, {file});
      require(status(0) == "active" && status(1) == "active", "both servers occupied");
      int questions = 0;
      QTimer answer;
      QObject::connect(&answer, &QTimer::timeout, [&] {
        auto * box = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        if (!box || box->objectName() != "overwrite") return;
        bool path = false, session = false;
        for (auto * label : box->findChildren<QLabel *>()) {
          path |= label->text().endsWith("/Slow/retry-peer.bin");
          session |= label->text().startsWith(model->item(0, 9)->text() + " · Slow@");
        }
        require(disconnect && path && session, "original session overwrite");
        ++questions;
        box->findChild<QPushButton *>("overwriteButton")->click();
      });
      answer.start(25);
      if (!disconnect) {
        selectRows({0});
        action("pauseSelected");
        QElapsedTimer timer;
        timer.start();
        while ((status(0) != "paused" || QFileInfo(base + "/other/" + file).size() < 65536) &&
               timer.elapsed() < 5000) {
          QEventLoop loop;
          QTimer::singleShot(25, &loop, &QEventLoop::quit);
          loop.exec();
        }
        require(status(0) == "paused" && status(1) == "active" &&
                QFileInfo(base + "/other/" + file).size() >= 65536, "other server continues");
        action("cancelSelected");
      }
      wait();
      require(status(0) == (disconnect ? "done" : "cancelled") && status(1) == "done" &&
              read(base + "/other/" + file) == otherPayload, "isolated completion");
      require(questions == int(disconnect), "conflict attributed once");
      if (disconnect) require(read(root + "/Slow/" + file) == payload, "background retry bytes");
      clear->click();
      tabs->setCurrentIndex(2);
    }
    qInfo("PASS peer isolation during pause, cancel, disconnect and retry");
    tabs->setTabText(1, fastLabel);
    tabs->setTabText(2, slowLabel);
    qInfo("PASS navigation during slow upload and download");
    engine::setTransferSettings(settings);
    right->onDropExternal(right, {base + "/one/a.dat", base + "/two/b.dat"});
    require(model->rowCount() == 2 && status(0) == "active" && status(1) == "active", "parallel uploads");
    engine::setTransferSettings(original);
    wait();
    require(read(root + "/Slow/A.DAT") == "first" && read(root + "/Slow/B.DAT") == "second", "parallel bytes");
    right->refresh();
    left->onDropFiles(right, {"A.DAT", "B.DAT"});
    wait();
    require(read(base + "/out/A.DAT") == "first" && read(base + "/out/B.DAT") == "second", "parallel download");
    clear->click();
    write(base + "/one/stop.bin", QByteArray(4 * 1024 * 1024, 'x'));
    write(base + "/two/finish.bin", QByteArray(512 * 1024, 'y'));
    right->onDropExternal(right, {base + "/one/stop.bin", base + "/two/finish.bin"});
    require(status(0) == "active" && status(1) == "active", "two active uploads");
    selectRows({0});
    action("removeSelected", false);
    action("cancelSelected");
    wait();
    require(status(0) == "cancelled" && status(1) == "done" &&
            read(root + "/Slow/finish.bin") == QByteArray(512 * 1024, 'y'), "independent parallel cancellation");
    pauseTransfers();
    qInfo("PASS independent SFTP cancellation");
    qInfo("PASS parallel SFTP jobs, paths and settings");
    return;
  }
  write(base + "/one/same", "one");
  write(base + "/two/same", "two");
  write(base + "/one/sub/inside", "folder");
  write(base + "/one/conflict", "new");
  write(base + "/one/moving", "move");
  write(base + "/one/keep", "retain");
  submit({base + "/one/sub"}, left->path(), false, false, false);
  wait();
  require(read(base + "/out/sub/inside") == "folder", "folder copy");
  left->onDropFiles(right, {"defer.bin"});
  left->onDropExternal(left, {base + "/one/same"});
  left->onDropExternal(left, {base + "/one/conflict"});
  left->onDropExternal(left, {base + "/two/same"});
  require(model->rowCount() == 5 && status(4) == "waiting", "visible deferred drops");
  const auto id = model->item(4, 0)->data();
  clear->click();
  require(model->rowCount() == 4 && model->item(3, 0)->data() == id, "stable identity");
  write(base + "/out/conflict", "old");
  left->navigate(base + "/other");
  left->onDropExternal(left, {base + "/two/same"});
  submit({base + "/one/moving"}, left->path(), false, false, true);
  submit({base + "/one/keep"}, base + "/absent", false, false, true);
  submit({"/Slow/removal.bin"}, left->path(), true, false, true);
  submit({base + "/one/keep"}, "/Slow", false, true, false, true, -1);
  engine::setTransferSettings(original);
  require(model->item(0, 7)->text() == "Remote: /Slow/defer.bin" &&
          model->item(0, 8)->toolTip().contains("DEFER.BIN") &&
          model->item(0, 9)->text().startsWith("Slow") && !model->item(0, 9)->icon().isNull(),
          "remote job display");
  require(model->item(1, 7)->text() != model->item(3, 7)->text() &&
          model->item(1, 9)->text() == "Local", "different local sources");
  view->selectRow(0);
  view->selectionModel()->select(model->index(1, 0), QItemSelectionModel::Rows | QItemSelectionModel::Select);
  require(view->selectionModel()->selectedRows().size() == 2, "two selected");
  view->customContextMenuRequested(view->visualRect(model->index(0, 0)).center());
  auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
  require(menu && menu->actions().first()->text() == FscText::tr("Copy paths"), "selection menu");
  menu->close();
  auto * dock = view->parentWidget()->parentWidget();
  dock->hide();
  int prompts = 0;
  QTimer conflict;
  QObject::connect(&conflict, &QTimer::timeout, [&] {
    auto * box = qobject_cast<QDialog *>(QApplication::activeModalWidget());
    if (!box || box->objectName() != "overwrite") return;
    if (++prompts == 1) box->findChild<QPushButton *>("skipButton")->click();
    else box->reject();
  });
  conflict.start(10);
  wait();
  conflict.stop();
  require(view->selectionModel()->selectedRows().size() == 2 && !dock->isVisible(), "selection retained when hidden");
  require(model->item(2, 3)->text() != "100%" && model->item(6, 3)->text() != "100%", "no false success");
  qInfo("PASS queue columns, aggregate speed and ETA, selection, hidden updates and failure display");
  require(prompts == 2 && status(2) == "skipped" && status(3) == "cancelled", "late conflicts");
  require(status(0) == "done" && read(base + "/out/DEFER.BIN") == "delayed", "captured transfer settings");
  require(read(base + "/out/same") == "one" && read(base + "/other/same") == "two" &&
          read(base + "/out/conflict") == "old", "frozen targets");
  require(read(base + "/other/moving") == "move" && !QFileInfo::exists(base + "/one/moving") &&
          read(base + "/one/keep") == "retain" && status(6).startsWith("failed"), "move safety");
  require(status(7).startsWith("partial") && read(base + "/other/REMOVAL.BIN") == "copy only", "partial move");
  require(status(8).startsWith("failed: original session"), "no session substitution");
  selectRows({7});
  action("retrySelected", false);
  require(QDir().mkpath(base + "/absent"), "repair destination");
  const auto failedId = model->item(6, 0)->data();
  const auto cancelledId = model->item(3, 0)->data();
  action("retryFailed");
  wait();
  require(status(6) == "done" && model->item(6, 0)->data() != failedId &&
          status(3) == "cancelled" && model->item(3, 0)->data() == cancelledId &&
          read(base + "/absent/keep") == "retain" && status(7).startsWith("partial"), "retry failed only");
  clear->click();
  left->onDropFiles(right, {"defer.bin"});
  left->onDropExternal(left, {base + "/one/same", base + "/one/conflict", base + "/one/sub"});
  selectRows({1, 2});
  action("cancelSelected");
  selectRows({3});
  action("removeSelected");
  wait();
  require(model->rowCount() == 3 && status(1) == "cancelled" && status(2) == "cancelled" &&
          !QFileInfo::exists(base + "/other/sub") && read(base + "/one/sub/inside") == "folder",
          "cancel waiting and remove without touching files");
  selectRows({2});
  action("retrySelected");
  action("retrySelected", false);
  wait();
  require(model->rowCount() == 3 && status(2) == "done" && read(base + "/other/conflict") == "new",
          "retry once");
  selectRows({0, 1, 2});
  action("removeSelected");
  require(!model->rowCount() && read(base + "/other/conflict") == "new", "remove only records");
  left->navigate(base + "/out");
  pauseTransfers();
  qInfo("PASS queue cancel, remove and retry");
  qInfo("PASS delayed FTP, external drops, row removal, settings, folders, moves and conflicts");
}

inline void startup(QWidget * window, QTabBar * tabs, FilePanel * left, FilePanel * right,
                    const std::function<void()> & start, const std::function<void()> & local,
                    const std::function<bool(const engine::ConnectOptions &)> & direct,
                    const std::function<void(int)> & close)
{
  using syncTest::require;
  const auto phase = qEnvironmentVariable("TEST_STARTUP");
  QSettings s;
  const auto key = "lastSession/layout";
  const auto before = s.value(key).toByteArray();
  const auto root = qEnvironmentVariable("SYNC_ROOT");
  const auto fixture = workspace::decode(s.value("workspaces/Control").toByteArray());
  if (phase == "seed") {
    require(!workspace::restoreEnabled(), "default off");
    workspace::setRestoreEnabled(true);
    local();
    engine::ConnectOptions o;
    require(loadSite("Fast", o) && direct(o), "profile");
    tabs->customContextMenuRequested(tabs->tabRect(1).center());
    auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    require(menu, "pin menu");
    menu->close();
    for (auto * a : menu->actions()) if (a->text() == FscText::tr("Pin Tab")) a->trigger();
    tabs->setTabText(0, "Startup");
    o.siteId.clear();
    require(direct(o), "unsaved");
    tabs->setCurrentIndex(0);
    return;
  }
  if (phase == "protected" || phase == "restore") {
    require(workspace::decode(before).size() == 2 && s.value("lastSession/skipped").toInt() == 1,
            "saved layout excludes unsaved tab");
  }
  if (phase == "broken") s.setValue(key, QByteArray("broken"));
  if (phase == "partial" || phase == "cancel") {
    auto layout = fixture;
    auto missing = fixture.front();
    missing.profile = "missing";
    layout.prepend(missing);
    layout.append(fixture.front());
    s.setValue(key, workspace::encode(layout));
  }
  bool fallback = false, stopped = false;
  QTimer check;
  QObject::connect(&check, &QTimer::timeout, [&] {
    if (phase == "cancel" && tabs->count() == 1 && !stopped) {
      if (auto * progress = window->findChild<QProgressDialog *>()) {
        progress->cancel();
        stopped = true;
      }
    }
    if (phase == "empty" || phase == "broken" || phase == "disabled") {
      if (auto * dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
        fallback = dlg->findChild<QLineEdit *>("siteSearch") != nullptr;
        dlg->reject();
      }
    }
  });
  check.start(0);
  start();
  check.stop();
  if (phase == "protected") require(!tabs->count() && before == s.value(key).toByteArray(), "automation isolation");
  if (phase == "restore") {
    require(tabs->count() == 2 && tabs->currentIndex() == 0 && tabs->tabText(0) == "Startup" &&
            tabs->tabButton(0, QTabBar::LeftSide) && tabs->tabButton(0, QTabBar::RightSide) &&
            left->path() == root + "/Fast" && right->path() == "/Fast", "restore once with focus, pin, paths");
    s.setValue("workspaces/Control", before);
    close(1);
    QTimer::singleShot(0, [] {
      auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      require(box, "restored pin confirmation");
      box->button(QMessageBox::Yes)->click();
    });
    close(0);
  }
  if (phase == "empty") require(before.isEmpty(), "quit after closing all tabs");
  if (phase == "partial") require(tabs->count() == 3, "missing profile tolerated");
  if (phase == "cancel") {
    require(stopped && tabs->count() == 1 && right->path() == "/Fast", "stop keeps established connection");
    workspace::setRestoreEnabled(false);
    require(!s.contains(key) && s.contains("workspaces/Control"), "disable clears only automatic layout");
  }
  if (phase == "empty" || phase == "broken" || phase == "disabled") require(fallback, "login fallback");
  qInfo("PASS startup %s", qPrintable(phase));
}

inline void run(const QString & mode, QTabBar * tabs, FilePanel * left, FilePanel * right,
                QPlainTextEdit * log, const std::function<void()> & local,
                const std::function<void()> & login, const std::function<void(int)> & close,
                const std::function<bool(const engine::ConnectOptions &)> & direct, QTimer * idleTimer,
                const std::function<void()> & transfer)
{
  using syncTest::require;
  const bool folder = mode == "folder" || mode == "ssh";
  const QString root = qEnvironmentVariable("SYNC_ROOT");
  const auto ports = qEnvironmentVariable("TEST_PORTS").split(',');
  auto workspaceAction = [&](QString action, QString answer = {}) {
    auto * a = tabs->window()->findChild<QAction *>(action);
    require(a, "workspace action");
    QTimer::singleShot(0, [answer] {
      auto * input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
      require(input, "workspace name");
      input->setTextValue("Lab");
      if (!answer.isEmpty()) QTimer::singleShot(0, [answer] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        require(box && box->defaultButton() == box->button(QMessageBox::Cancel), "confirm workspace change");
        box->button(answer == "yes" ? QMessageBox::Yes : QMessageBox::Cancel)->click();
      });
      input->accept();
    });
    a->trigger();
  };
  if (mode == "workspace-restart") {
    local();
    workspaceAction("loadWorkspace");
    require(tabs->count() == 6 && tabs->currentIndex() == 0 && tabs->tabText(0) == "Pinned" &&
            left->path() == root + "/Fast" && right->path() == "/Fast", "restore layout and focus");
    require(tabs->tabText(1) == "Local" && tabs->tabText(2) == "Local" && tabs->tabText(3).startsWith("Slow@") &&
            tabs->tabText(4) == "Copy" && tabs->tabText(5) == "Extra", "append in order");
    require(tabs->tabIcon(0).pixmap(32).toImage() == tabColor::icon("server", "#3588ee").pixmap(32).toImage(),
            "new profile symbol and saved color");
    tabs->setCurrentIndex(4);
    require(right->path() == "/Fast", "second session same profile");
    engine::ConnectOptions old;
    require(loadSite("Changed", old), "old profile");
    deleteSite("Changed");
    require(saveSite("Changed", old), "replacement");
    auto saved = workspace::decode(QSettings().value("workspaces/Lab").toByteArray());
    saved[1].left = root + "/missing";
    QSettings().setValue("workspaces/Lab", workspace::encode(saved));
    workspaceAction("loadWorkspace");
    require(tabs->count() == 9 && tabs->tabText(7).startsWith("Slow@") && tabs->tabText(8) == "Extra",
            "skip replaced profile, keep valid tabs");
    workspaceAction("deleteWorkspace", "cancel");
    require(workspace::names().contains("Lab"), "cancel deletion");
    workspaceAction("deleteWorkspace", "yes");
    require(workspace::names().isEmpty() && tabs->count() == 9, "delete only workspace");
    qInfo("PASS workspace process restart, append, focus, profile identity, duplicate, delete");
    return;
  }
  const QStringList names{"Slow", "Fast", "Cancel", "Failed"};
  for (int i = 0; i < names.size(); ++i) {
    const auto name = names.at(i);
    engine::ConnectOptions o;
    o.host = "127.0.0.1";
    o.user = name.toStdString();
    o.password = "test-" + o.user;
    if ((mode == "color" || mode == "workspace") && i == 1) o.tabColor = "#3588ee";
    o.protocol = mode == "ssh" ? engine::Protocol::Sftp : engine::Protocol::Ftp;
    if (mode == "ssh" && i == 1) o.password.clear();
    o.port = ports.value(i, "1").toInt();
    o.localDir = (root + "/" + name).toStdString();
    o.remoteDir = "/" + o.user;
    require(saveSite(name, o), "save fixture");
    if (mode == "favorites" && i == 1) QSettings().setValue("sites/Fast/favorite", true);
    if (i == 1) QSettings().setValue("sites/Fast/symbol", "cloud");
    const QString path = folder ? (i ? "A/Group/Sub" : "A/Group") : (i ? "B" : "A");
    QSettings().setValue("sites/" + name + "/folder", path);
  }
  if (folder) {
    QSettings s;
    s.setValue("siteFolders", QStringList{"Empty/Sub"});
    s.setValue("sites/Outside/folder", "B/Group");
    s.setValue("sites/Outside/host", "127.0.0.1");
    s.setValue("sites/Outside/port", 1);
  }
  local();
  int ticks = 0;
  bool stopped = false, fastVisible = false;
  QTimer beat;
  QObject::connect(&beat, &QTimer::timeout, [&] {
    ++ticks;
    if (tabs->count() == 2 && tabs->tabText(1).startsWith("Fast@")) fastVisible = true;
    auto * dialog = QApplication::activeModalWidget();
    if (!dialog || dialog->windowTitle() != "Connecting" || stopped) return;
    for (auto * label : dialog->findChildren<QLabel *>()) {
      if (label->text() != "Cancel") continue;
      auto * form = qobject_cast<QFormLayout *>(label->parentWidget()->layout());
      int row;
      QFormLayout::ItemRole role;
      form->getWidgetPosition(label, &row, &role);
      qobject_cast<QPushButton *>(form->itemAt(row, QFormLayout::FieldRole)->widget())->click();
      stopped = true;
    }
  });
  beat.start(50);
  QTimer::singleShot(0, [&] {
    auto * dialog = QApplication::activeModalWidget();
    require(dialog && dialog->windowTitle() == FscText::tr("Login"), "login dialog");
    auto * tree = dialog->findChild<QTreeWidget *>();
    tree->expandAll();
    if (folder) {
      auto command = [&](QTreeWidgetItem * item) -> QAction * {
        tree->scrollToItem(item);
        tree->customContextMenuRequested(tree->visualItemRect(item).center());
        auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
        require(menu, "context menu");
        menu->close();
        for (auto * action : menu->actions())
          if (action->isVisible() && action->text().startsWith("Open all sites")) return action;
        return nullptr;
      };
      auto * empty = command(tree->findItems("Empty", Qt::MatchExactly).first());
      require(!empty, "empty branch omits unavailable command");
      auto * group = tree->findItems("Slow", Qt::MatchRecursive | Qt::MatchExactly).first()->parent();
      auto * outside = tree->findItems("Outside", Qt::MatchRecursive | Qt::MatchExactly).first();
      tree->setCurrentItem(outside, 0, QItemSelectionModel::ClearAndSelect);
      group->setExpanded(false);
      auto *all=command(group);
      require(all && all->text().contains("(4)"), "only selected branch");
      dialog->findChild<QLineEdit *>("siteSearch")->setText("Slow");
      group->setExpanded(false);
      auto * action = command(group);
      require(action && action->isEnabled() && action->text().contains("(4)") && action->text().contains("hidden"), "filtered count");
      action->trigger();
      return;
    }
    tree->clearSelection();
    for (const auto & name : names) tree->findItems(name, Qt::MatchRecursive | Qt::MatchExactly).first()->setSelected(true);
    if (mode == "favorites") {
      const auto fast = tree->findItems("Fast", Qt::MatchRecursive | Qt::MatchExactly);
      require(fast.size() == 2 && fast.first()->parent()->text(0) == "Favorites", "favorite first");
      fast.last()->setSelected(true);
    }
    for (auto * button : dialog->findChildren<QPushButton *>()) {
      if (button->text() != "Login (4)") continue;
      if (mode == "enter") {
        QKeyEvent key(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(tree, &key);
      } else button->click();
      return;
    }
    qFatal("Missing login count");
  });
  login();
  beat.stop();
  qInfo() << tabs->count() << log->toPlainText();
  require(!log->toPlainText().contains("Outside"), "unrelated folder excluded");
  require(ticks > 5 && fastVisible && stopped && tabs->count() == 3, "parallel results and cancel");
  require(log->toPlainText().contains("Failed —") && log->toPlainText().contains("Cancel — Cancelled"), "failure attribution");
  require(tabs->tabText(1).startsWith("Fast@"), "fast tab first");
  tabs->setCurrentIndex(1);
  const int fast = engine::activeSessionId();
  require(left->path() == root + "/Fast" && right->path() == "/Fast", "fast directories");
  tabs->setCurrentIndex(2);
  require(engine::activeSessionId() != fast && left->path() == root + "/Slow" && right->path() == "/Slow", "slow directories");
  auto command = [&](int index, QString title, bool enabled = true, bool trigger = true) {
    tabs->customContextMenuRequested(tabs->tabRect(index).center());
    auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    require(menu, "tab context menu");
    for (auto * action : menu->actions()) {
      if (action->text().section('\t',0,0) != title) continue;
      require(action->isEnabled() == enabled, "command enabled state");
      menu->close();
      if (enabled && trigger) action->trigger();
      return;
    }
    qFatal("missing tab command");
  };
  auto drag = [&](int from, int to) {
    const auto start = tabs->tabRect(from).center();
    const auto end = tabs->tabRect(to).center();
    auto send = [&](QEvent::Type type, QPoint pos) {
      QMouseEvent event(type, pos, tabs->mapToGlobal(pos),
                        type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                        type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
      QApplication::sendEvent(tabs, &event);
    };
    send(QEvent::MouseButtonPress, start);
    for (int i = 1; i <= 20; ++i) send(QEvent::MouseMove, start + (end - start) * i / 20);
    send(QEvent::MouseButtonRelease, end);
    QEventLoop animation;
    QTimer::singleShot(300, &animation, &QEventLoop::quit);
    animation.exec();
  };
  auto checkTitle = [&] {
#ifdef Q_OS_MACOS
    const auto expected = tabs->currentIndex() < 0 ? QStringLiteral("FreeSCP")
        : tabs->tabText(tabs->currentIndex()) + QStringLiteral(" — FreeSCP");
    require(tabs->window()->windowTitle() == expected, "active tab window title");
    if (QGuiApplication::platformName() == "cocoa") {
      auto title = nativeWindowTitle(tabs->window()->winId());
      qInfo().noquote() << "NSWindow" << title;
      require(title == expected, "native tab window title");
    }
#endif
  };
  auto rename = [&](int index, QString title, int response = 0) {
    const auto previous = tabs->tabText(index);
    QTimer::singleShot(0, [=] {
      auto * prompt = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
      require(prompt && prompt->textValue() == previous && prompt->labelText().contains("empty"), "rename initial");
      prompt->setTextValue(title);
      if (response == 1) prompt->reject();
      else if (response == 2) prompt->close();
      else if (response == 3 || response == 4) {
        QKeyEvent event(QEvent::KeyPress, response == 3 ? Qt::Key_Escape : Qt::Key_Return, Qt::NoModifier);
        QApplication::sendEvent(prompt, &event);
      } else prompt->accept();
    });
    command(index, "Rename Tab…");
    checkTitle();
    require(tabs->tabText(index) == (response >= 1 && response <= 3 ? previous : title), "rename response");
  };
  if (mode == "status") {
    const auto recent=recentSites::ids();
    require(recent.size()==2 && workspace::profileName(recent.first())=="Slow" &&
            workspace::profileName(recent.last())=="Fast","recent excludes failed and cancelled");
    engine::ConnectOptions o;
    require(loadSite("Fast", o) && saveSite("Twin", o), "same endpoint");
    auto inspect = [&](QString expected) {
      QTimer::singleShot(0, [expected] {
        auto * dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        auto * tree = dlg->findChild<QTreeWidget *>();
        auto item = [&](QString name) { return tree->findItems(name, Qt::MatchExactly | Qt::MatchRecursive).first(); };
        require(item("Fast")->text(1) == expected && !item("Fast")->icon(0).isNull() &&
                item("Twin")->text(1).isEmpty() && item("Slow")->text(1) == "Connected", "status by profile");
        dlg->reject();
      });
      login();
    };
    inspect("Connected");
    command(1, "Duplicate Connection");
    rename(3, "Different");
    drag(3, 2);
    inspect("2 of 2 connected");
    const auto beforeReconnect=recentSites::ids();
    const auto beforeTime=QSettings().value("menu/recentTime/"+beforeReconnect.first());
    engine::debugDropConnection();
    tabs->setCurrentIndex(0);
    QMetaObject::invokeMethod(idleTimer, "timeout");
    inspect("1 of 2 connected");
    qputenv("WINSCP_QUERY_ANSWER", "Reconnect");
    tabs->setCurrentIndex(2);
    QApplication::processEvents();
    qunsetenv("WINSCP_QUERY_ANSWER");
    inspect("2 of 2 connected");
    require(recentSites::ids()==beforeReconnect && beforeTime==QSettings().value("menu/recentTime/"+beforeReconnect.first()),"reconnect preserves history");
    qInfo("PASS recent successful connections only and no automatic reorder");
    close(2);
    inspect("Connected");
    close(1);
    inspect({});
    qInfo("PASS profile status, counts, reconnect and last close");
    return;
  }
  if (mode == "workspace") {
    rename(1, "Pinned");
    command(1, "Pin Tab");
    command(0, "Duplicate Connection");
    rename(3, "Copy");
    local();
    rename(4, "Extra");
    tabs->setCurrentIndex(0);
    workspaceAction("saveWorkspace");
    const auto raw = QSettings().value("workspaces/Lab").toByteArray();
    require(workspace::decode(raw).size() == 5 && !raw.contains("test-Fast") &&
            !raw.contains("127.0.0.1") && !raw.contains("password"), "workspace contains no credentials");
    rename(0, "Unsaved");
    workspaceAction("saveWorkspace", "cancel");
    require(QSettings().value("workspaces/Lab").toByteArray() == raw, "cancel overwrite");
    engine::ConnectOptions directOptions;
    require(loadSite("Fast", directOptions), "direct source");
    directOptions.siteId.clear();
    require(direct(directOptions), "unsaved connection");
    const auto before = savedSiteNames();
    auto * save = tabs->window()->findChild<QAction *>("saveWorkspace");
    QTimer::singleShot(0, [] {
      auto * input = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
      require(input, "direct workspace");
      input->setTextValue("Cancel");
      QTimer::singleShot(0, [] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        require(box && box->text().contains("Create a profile"), "explicit direct choice");
        box->reject();
      });
      input->accept();
    });
    save->trigger();
    require(savedSiteNames() == before && !workspace::names().contains("Cancel") && tabs->count() == 6,
            "direct cancellation has no side effects");
    require(renameSite("Fast", "Changed"), "rename linked profile");
    QSettings().setValue("sites/Changed/symbol", "server");
    QSettings().setValue("sites/Changed/folder", "Moved");
    qInfo("PASS workspace data, duplicate, cancel replace and profile rename");
    return;
  }
  if (mode == "color") {
    auto color = [&](int index, QString current, QString choice) {
      tabs->customContextMenuRequested(tabs->tabRect(index).center());
      auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      require(menu, "tab menu");
      auto * sub = menu->actions().first()->menu();
      require(sub && sub->title() == "Tab Color", "color menu");
      QAction * pick = nullptr;
      for (auto * action : sub->actions()) {
        require(action->isChecked() == (action->text() == current), "current color");
        if (action->text() == choice) pick = action;
      }
      menu->close();
      if (!choice.isEmpty()) { require(pick, "named color"); pick->trigger(); }
    };
    auto stripe = [&](int i, QString value) {
      const QImage image = tabs->grab(tabs->tabRect(i)).toImage();
      return image.pixelColor(image.width()/2, int(2 * image.devicePixelRatio())).name() == value;
    };
    auto cloud = [&](int i, QString color, bool warning = false) {
      return tabs->tabIcon(i).pixmap(32).toImage() == tabColor::icon("cloud", color, warning).pixmap(32).toImage();
    };
    require(cloud(1, "#3588ee"), "saved symbol");
    color(0, "No color", "Green");
    color(1, "Blue", "");
    color(1, "Blue", "Red");
    require(tabs->currentIndex() == 2, "inactive color");
    for (bool dark : {false, true}) {
      auto palette = tabs->palette();
      for (auto role : {QPalette::Window, QPalette::Button, QPalette::Base})
        palette.setColor(role, dark ? Qt::black : Qt::white);
      tabs->setPalette(palette);
      for (int i : {0, 1}) {
        tabs->setCurrentIndex(i);
        require(stripe(0, "#27b06f") && stripe(1, "#e64852") && !stripe(2, "#e64852"), "light/dark stripes");
      }
    }
    command(1, "Duplicate Connection");
    color(3, "Blue", "Purple");
    color(1, "Red", "");
    require(QSettings().value("sites/Fast/tabColor") == "#3588ee", "profile unchanged");
    rename(1, "Colored");
    drag(1, 0);
    require(stripe(0, "#e64852"), "renamed and moved");
    engine::debugDropConnection();
    tabs->setCurrentIndex(1);
    QMetaObject::invokeMethod(idleTimer, "timeout");
    require(cloud(0, "#e64852", true) && stripe(0, "#e64852"), "warning and color");
    qputenv("WINSCP_QUERY_ANSWER", "Reconnect");
    tabs->setCurrentIndex(0);
    QApplication::processEvents();
    qunsetenv("WINSCP_QUERY_ANSWER");
    require(cloud(0, "#e64852") && stripe(0, "#e64852"), "color after reconnect");
    color(0, "Red", "No color");
    require(cloud(0, {}) && !stripe(0, "#e64852"), "stripe cleared");
    close(0);
    engine::ConnectOptions o;
    require(loadSite("Fast", o) && direct(o), "fresh profile login");
    color(3, "Blue", "");
    qInfo("PASS tab color defaults, independent changes, light/dark images, reconnect and reset");
    return;
  }
  if (mode == "pin") {
    const auto slow = engine::activeSessionId();
    command(1, "Pin Tab");
    command(2, "Pin Tab");
    require(tabs->currentIndex() == 1 && engine::activeSessionId() == slow && right->path() == "/Slow", "pin order");
    require(tabs->tabButton(1, QTabBar::LeftSide) && tabs->tabButton(1, QTabBar::RightSide) &&
            !tabs->tabIcon(1).isNull(), "visible pin and symbol");
    drag(1, 0);
    require(tabs->tabText(0).startsWith("Slow@"), "drag inside pinned group");
    drag(2, 1);
    require(tabs->tabText(2) == "Local", "group boundary");
    command(2, "Close Other Tabs", false);
    command(0, "Close All Tabs");
    require(tabs->count() == 2, "keep pinned");
    command(0, "Close All Tabs", false);
    command(1, "Close Other Tabs", false);
    QTimer::singleShot(0, [] {
      auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      require(box && box->defaultButton() == box->button(QMessageBox::Cancel), "cancel by default");
      box->reject();
    });
    tabs->tabCloseRequested(0);
    require(tabs->count() == 2, "cancel close");
    command(0, "Unpin Tab");
    require(tabs->tabText(1).startsWith("Slow@"), "unpin order");
    command(0, "Close Other Tabs");
    require(tabs->count() == 1 && right->path() == "/Fast", "keep pinned session");
    qInfo("PASS pin, drag boundaries, bulk protection, cancel and unpin");
    return;
  }
  if (mode == "reopen") {
    auto * action = tabs->window()->findChild<QAction *>("reopenTab");
    require(action && !action->isEnabled() && action->shortcut() == QKeySequence("Ctrl+Shift+T"), "empty history");
    rename(1, "Again");
    command(1, "Close Tab");
    command(0, "Reopen Closed Tab");
    checkTitle();
    require(tabs->count() == 3 && tabs->currentIndex() == 2 && tabs->tabText(2) == "Again" &&
            left->path() == root + "/Fast" && right->path() == "/Fast", "restore inactive connection");
    command(0, "Close All Tabs");
    require(!tabs->count() && action->isEnabled(), "last tab closed");
    checkTitle();
    action->trigger();
    require(tabs->count() == 1 && tabs->tabText(0) == "Again", "active closed last");
    action->trigger();
    require(tabs->count() == 2 && !right->isRemote(), "restore local");
    action->trigger();
    require(tabs->count() == 3 && right->path() == "/Slow" && !action->isEnabled(), "restore slow");
    engine::ConnectOptions o;
    require(loadSite("Fast", o), "fixture");
    o.siteId.clear();
    require(direct(o), "unsaved");
    close(3);
    QTimer::singleShot(0, [] {
      auto * dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
      require(dialog, "ask for missing credentials");
      dialog->reject();
    });
    action->trigger();
    require(action->isEnabled() && tabs->count() == 3, "cancel retains history");
    qInfo("PASS reopen stack, paths, title, local, cancellation and empty history");
    return;
  }
  if (mode == "rename") {
    const auto original = tabs->tabText(1);
    rename(0, "Workspace", 4);
    for (int i = 1; i <= 3; ++i) rename(1, "Ignored", i);
    rename(1, tabs->tabText(2));
    require(tabs->currentIndex() == 2 && tabs->tabText(1) == tabs->tabText(2), "inactive title");
    tabs->setCurrentIndex(1);
    left->navigate(root);
    tabs->setCurrentIndex(0);
    require(QSettings().value("sites/Fast/localDir") == root + "/Fast" &&
            QSettings().value("sites/Slow/localDir") == root + "/Slow", "profile identity");
    tabs->setCurrentIndex(1);
    QTimer::singleShot(0, [] {
      auto * prompt = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
      prompt->setTextValue("");
      prompt->accept();
    });
    command(1, "Rename Tab…");
    require(tabs->tabText(1) == original, "reset");
    checkTitle();
    tabs->setCurrentIndex(1);
    checkTitle();
    rename(1, "Forschung & Entwicklung – Zürich 012345678901234567890");
    tabs->setCurrentIndex(2);
    checkTitle();
    rename(2, "Archiv");
    tabs->setCurrentIndex(1);
    checkTitle();
    rename(1, "Custom");
    drag(1, 2);
    require(tabs->tabText(2) == "Custom" && engine::activeSessionId() == fast, "move name");
    engine::debugDropConnection();
    tabs->setCurrentIndex(0);
    QMetaObject::invokeMethod(idleTimer, "timeout");
    qputenv("WINSCP_QUERY_ANSWER", "Reconnect");
    tabs->setCurrentIndex(2);
    QApplication::processEvents();
    qunsetenv("WINSCP_QUERY_ANSWER");
    require(tabs->tabText(2) == "Custom" && engine::remoteConnected(), "reconnect name");
    close(2);
    engine::ConnectOptions o;
    require(loadSite("Fast", o) && direct(o) && tabs->tabText(2) == original, "fresh title");
    qInfo("PASS rename, cancellation, reset, move, reconnect and profile identity");
    return;
  }
  if (mode == "move") {
    const int slow = engine::activeSessionId();
    drag(1, 2);
    require(tabs->currentIndex() == 2 && engine::activeSessionId() == fast && right->path() == "/Fast", "move to end");
    drag(2, 0);
    require(tabs->currentIndex() == 0 && engine::activeSessionId() == fast, "move to start");
    drag(1, 2);
    require(!right->isRemote() && tabs->currentIndex() == 2, "local move");
    drag(0, 1);
    require(tabs->currentIndex() == 1 && engine::activeSessionId() == fast, "middle move");
    tabs->setCurrentIndex(0);
    require(engine::activeSessionId() == slow && right->path() == "/Slow", "other session");
    command(1, "Duplicate Connection");
    const int copy = engine::activeSessionId();
    require(copy != fast && right->path() == "/Fast", "duplicate moved tab");
    drag(3, 1);
    tabs->setCurrentIndex(2);
    require(engine::activeSessionId() == fast, "same title mapping");
    command(1, "Close Tab");
    require(tabs->count() == 3 && engine::activeSessionId() == fast, "close moved copy");
    engine::debugDropConnection();
    tabs->setCurrentIndex(0);
    QMetaObject::invokeMethod(idleTimer, "timeout");
    require(!tabs->tabToolTip(1).isEmpty() && tabs->tabToolTip(0).isEmpty(), "lost tab mapped");
    qputenv("WINSCP_QUERY_ANSWER", "Reconnect");
    tabs->setCurrentIndex(1);
    QApplication::processEvents();
    qunsetenv("WINSCP_QUERY_ANSWER");
    require(tabs->currentIndex() == 1 && tabs->tabToolTip(1).isEmpty() && right->path() == "/Fast" &&
            engine::remoteConnected(), "reconnect in place");
    qInfo("PASS mouse reorder, session mapping, duplicate, close, lost marker and reconnect");
    return;
  }
  if (mode == "duplicate") {
    const auto profiles = savedSiteNames();
    const int slow = engine::activeSessionId();
    command(0, "Duplicate Connection", false);
    command(1, "Duplicate Connection");
    require(tabs->count() == 4 && tabs->currentIndex() == 3 && engine::activeSessionId() != fast &&
            right->path() == "/Fast" && left->path() == root + "/Fast", "inactive duplicate");
    const int copy = engine::activeSessionId();
    right->navigate("/");
    left->navigate(root);
    command(3, "Duplicate Connection");
    require(tabs->count() == 5 && tabs->currentIndex() == 4 && engine::activeSessionId() != copy &&
            right->path() == "/" && left->path() == root, "active duplicate");
    command(3, "Close Tab");
    tabs->setCurrentIndex(1);
    require(engine::activeSessionId() == fast && right->path() == "/Fast", "independent source");
    engine::ConnectOptions options;
    require(engine::connectedSession(engine::activeSession(), &options), "direct options");
    options.siteId.clear();
    options.remoteDir = "/";
    options.localDir = root.toStdString();
    require(direct(options), "unsaved connection");
    command(4, "Duplicate Connection");
    require(tabs->count() == 6 && right->path() == "/" && left->path() == root, "direct duplicate");
    const int active = engine::activeSessionId();
    qputenv("WINSCP_CONNECT_CANCEL_MS", "150");
    command(2, "Duplicate Connection");
    qunsetenv("WINSCP_CONNECT_CANCEL_MS");
    require(tabs->count() == 6 && engine::activeSessionId() == active && log->toPlainText().contains("Connection cancelled"), "cancel duplicate");
    QFile reject(root + "/reject");
    require(reject.open(QIODevice::WriteOnly), "reject fixture");
    reject.close();
    command(1, "Duplicate Connection");
    require(tabs->count() == 6 && engine::activeSessionId() == active && log->toPlainText().contains("FAILED:"), "failed duplicate");
    require(reject.remove(), "remove fixture");
    tabs->setCurrentIndex(2);
    require(engine::activeSessionId() == slow && savedSiteNames() == profiles, "unchanged original profiles");
    qInfo("PASS direct, active, inactive duplicate, independent paths, failure and cancel");
    return;
  }
  if (mode == "close") {
    const int slow = engine::activeSessionId();
    command(0, "Close Tab", true, false);
    require(tabs->currentIndex() == 2 && engine::activeSessionId() == slow, "dismiss menu");
    transfer();
    require(gTransferRunning.load(), "transfer started");
    drag(1, 0);
    require(tabs->tabText(1).startsWith("Fast@"), "drag guarded");
    tabs->setCurrentIndex(2);
    command(1, "Duplicate Connection", false);
    command(1, "Pin Tab", false);
    for (auto title : {"Close Tab", "Close Other Tabs", "Close All Tabs"}) command(1, title, true, false);
    QTimer::singleShot(0, [] {
      auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      syncTest::require(box && box->defaultButton()->text() == "Keep tabs open" &&
                        box->escapeButton() == box->defaultButton() && box->text().endsWith(": 1"), "safe default");
      box->reject();
    });
    tabs->tabCloseRequested(2);
    require(tabs->count() == 3 && tabs->currentIndex() == 2, "close guarded");
    command(0, "Close Tab");
    require(tabs->count() == 2 && gTransferRunning.load(), "unrelated close during download");
    QEventLoop wait;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, [&] { if (!gTransferRunning.load()) wait.quit(); });
    poll.start(25);
    QTimer::singleShot(12000, &wait, &QEventLoop::quit);
    wait.exec();
    require(!gTransferRunning.load() && QFileInfo(root + "/Slow/probe.bin").size() == 12 * 8192, "download finished");
    require(tabs->count() == 2 && tabs->currentIndex() == 1 && engine::activeSessionId() == slow &&
            left->path() == root + "/Slow" && right->path() == "/Slow", "inactive close");
    local();
    local();
    command(2, "Close Tab");
    require(tabs->currentIndex() == 2 && !right->isRemote(), "inactive identical local tab");
    command(0, "Close Other Tabs");
    require(tabs->count() == 1 && engine::activeSessionId() == fast && right->path() == "/Fast", "keep remote");
    command(0, "Close Other Tabs", false);
    local();
    command(0, "Close All Tabs");
    require(!tabs->count() && !tabs->isVisible() && !right->isRemote() && !engine::sessionCount(), "all closed");
    local();
    command(0, "Close Tab");
    require(!tabs->count() && savedSiteNames().contains("Slow"), "reopen and close last");
    qInfo("PASS tab context menu, live transfer guard and close actions");
    return;
  }
  if (mode == "jobs" || mode == "ssh") return;
  close(2);
  require(tabs->count() == 2 && engine::activeSessionId() == fast, "remaining session");
  tabs->setCurrentIndex(0);
  require(!right->isRemote(), "preexisting local tab");
  qInfo("PASS session identity, paths, error and cancellation");
}
}
