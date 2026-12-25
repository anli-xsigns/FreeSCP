#pragma once

namespace tabTest {
inline void run(const QString & mode, QTabBar * tabs, FilePanel * left, FilePanel * right,
                QPlainTextEdit * log, const std::function<void()> & local,
                const std::function<void()> & login, const std::function<void(int)> & close)
{
  using syncTest::require;
  const bool folder = mode == "folder" || mode == "ssh";
  const QString root = qEnvironmentVariable("SYNC_ROOT");
  const auto ports = qEnvironmentVariable("TEST_PORTS").split(',');
  const QStringList names{"Slow", "Fast", "Cancel", "Failed"};
  for (int i = 0; i < names.size(); ++i) {
    const auto name = names.at(i);
    engine::ConnectOptions o;
    o.host = "127.0.0.1";
    o.user = name.toStdString();
    o.password = "test-" + o.user;
    o.protocol = mode == "ssh" ? engine::Protocol::Sftp : engine::Protocol::Ftp;
    if (mode == "ssh" && i == 1) o.password.clear();
    o.port = ports.value(i, "1").toInt();
    o.localDir = (root + "/" + name).toStdString();
    o.remoteDir = "/" + o.user;
    require(saveSite(name, o), "save fixture");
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
    require(dialog && dialog->windowTitle() == "Login", "login dialog");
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
        qFatal("missing folder action");
      };
      auto * empty = command(tree->findItems("Empty", Qt::MatchExactly).first());
      require(!empty->isEnabled() && empty->text().contains("(0)"), "empty branch");
      auto * group = tree->findItems("Slow", Qt::MatchRecursive | Qt::MatchExactly).first()->parent();
      auto * outside = tree->findItems("Outside", Qt::MatchRecursive | Qt::MatchExactly).first();
      tree->setCurrentItem(outside, 0, QItemSelectionModel::ClearAndSelect);
      group->setExpanded(false);
      require(command(group)->text().contains("(4)"), "only selected branch");
      dialog->findChild<QLineEdit *>("siteSearch")->setText("Slow");
      group->setExpanded(false);
      auto * action = command(group);
      require(action->isEnabled() && action->text().contains("(4)") && action->text().contains("hidden"), "filtered count");
      action->trigger();
      return;
    }
    tree->clearSelection();
    for (const auto & name : names) tree->findItems(name, Qt::MatchRecursive | Qt::MatchExactly).first()->setSelected(true);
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
  close(2);
  require(tabs->count() == 2 && engine::activeSessionId() == fast, "remaining session");
  tabs->setCurrentIndex(0);
  require(!right->isRemote(), "preexisting local tab");
  qInfo("PASS session identity, paths, error and cancellation");
}
}
