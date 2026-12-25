  uiCmd["time-test"] = [&](const QStringList & args) {
    using syncTest::require;
    const auto name = qEnvironmentVariable("SYNC_PROTOCOL");
    const bool ftp = name == "ftp", scp = name == "scp" || name == "wall";
    engine::ConnectOptions o;
    if (args.first() == "set") {
      o.host = "127.0.0.1";
      o.user = "test";
      o.port = qEnvironmentVariableIntValue("SYNC_PORT");
      o.protocol = ftp ? engine::Protocol::Ftp : scp ? engine::Protocol::Scp : engine::Protocol::Sftp;
      require(o.serverOffsetMinutes == 0 && o.detectServerOffset && o.adjustDst, "defaults");
    } else {
      require(loadSite(name, o) && o.host == "127.0.0.1", "load time profile");
      require(o.serverOffsetMinutes == (scp || ftp ? -90 : 0) &&
              o.detectServerOffset == !ftp && o.adjustDst, "saved settings");
    }
    if (args.first() == "standard" && name != "sftp") return;
    if (args.first() == "standard") o.adjustDst = false;
    if (args.first() == "set" || args.first() == "reset") {
      QTimer::singleShot(0, &window, [&] {
        auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
        require(d, "advanced time page");
        auto * autoTime = d->findChild<QCheckBox *>("detectTime");
        auto * seasonal = d->findChild<QCheckBox *>("seasonalTime");
        auto * hours = d->findChild<QSpinBox *>("timeHours");
        require(autoTime->isVisibleTo(autoTime->parentWidget()) == ftp, "only FTP automatic");
        require(seasonal->isVisibleTo(seasonal->parentWidget()) == !ftp, "SSH daylight setting");
        if (args.first() == "reset") d->findChild<QPushButton *>("resetTime")->click();
        else {
          if (ftp) { require(!hours->isEnabled(), "automatic ignores manual"); autoTime->click(); }
          d->findChild<QComboBox *>("timeSign")->setCurrentIndex(1);
          hours->setValue(1);
          d->findChild<QSpinBox *>("timeMinutes")->setValue(30);
        }
        d->accept();
      });
      require(testAdvancedTime(&window, o) && saveSite(name, o), "advanced page");
      if (args.first() == "reset") {
        require(o.detectServerOffset && o.adjustDst && !o.serverOffsetMinutes, "reset time options");
        return;
      }
      return;
    }
    o.password = qgetenv("SYNC_PASSWORD").toStdString();
    require(connectWith(o), "time login");
    int checked = 0;
    const auto mirror = qEnvironmentVariable("SYNC_ROOT") + "/mirror";
    require(QDir().mkpath(mirror), "local mirror");
    const QList<QDate> dates{{2026, 1, 15}, {2026, 3, 28}, {2026, 3, 30}, {2026, 7, 15}};
    for (const auto & entry : right->entries()) {
      if (entry.isParent || entry.isDir) continue;
      int i = u8(entry.name).toInt();
      const auto stamp = QDateTime(dates.at(i), QTime(12, 15), QTimeZone::utc()).toSecsSinceEpoch();
      const auto actual = panellogic::wallSecondsSince1970(entry.mtimeSecs);
      qInfo() << name << i << actual - stamp << entry.mtimeHasSeconds;
      const auto expected = stamp + (name == "wall" ? -5400 : i < 2 || !o.adjustDst ? 3600 : 7200);
      require(actual == expected, "winter/summer correction exactly once");
      std::string error;
      const auto data = transfer::inspectPath(u8(engine::joinPath(s8(right->path()), entry.name)), true, error);
      require(error.empty() && data.wall == actual, "panel and fresh comparison agree");
      const auto parts = QDateTime::fromSecsSinceEpoch(expected, QTimeZone::utc());
      QFile local(mirror + "/" + u8(entry.name));
      require(local.open(QIODevice::WriteOnly) && local.write("fixture") == 7 && local.flush() &&
              local.setFileTime(QDateTime(parts.date(), parts.time()), QFileDevice::FileModificationTime),
              "local timestamp");
      ++checked;
    }
    require(checked == 4, "four timestamps");
    std::string error;
    const auto preview = engine::synchronizeCollect(s8(mirror), s8(right->path()), 2, false, &error, false);
    engine::synchronizeRelease();
    require(error.empty() && preview.empty(), "synchronization agrees with listing");
    transfer::Metadata sample{true, false, false, true, 1, QDateTime(QDate(2026, 10, 25), QTime(2, 20), QTimeZone::utc()).toSecsSinceEpoch()};
    require(!sample.comparable(), "autumn repeated hour");
    sample.wall = QDateTime(QDate(2026, 3, 29), QTime(2, 20), QTimeZone::utc()).toSecsSinceEpoch();
    require(!sample.comparable(), "spring missing hour");
    sample.wall += 86400;
    require(sample.comparable(), "ordinary date");
    sample.precise = false;
    require(!sample.comparable(), "coarse precision");
  };
