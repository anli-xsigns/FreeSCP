#pragma once
// Only compiled into test_sync_ui. Drive the actual modal dialog with the Qt
// event loop, including the preview, confirmation and persistence on close.
#include <QJsonObject>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QMessageBox>
#include <QTableView>
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QTimer>
#include <cstdlib>
#include <filesystem>

namespace syncTest {
inline void require(bool ok, const char * message)
{
  if (!ok) {
    fprintf(stderr, "sync test: %s\n", message);
    fflush(stderr);
    std::_Exit(2); // Don't tear down an active terminal inside a Qt callback.
  }
}

inline void isolateSettings()
{
  const auto root = qEnvironmentVariable("SYNC_ROOT");
  require(QFileInfo(root + "/.sync-test").isFile() && QDir(root).isAbsolute() &&
          (QApplication::platformName() == "offscreen" ||
           (QApplication::platformName() == "cocoa" && (qgetenv("WINSCP_UITEST") == "preset-test|layout" ||
            qgetenv("WINSCP_UITEST") == "history-input|native" ||
            qgetenv("WINSCP_UITEST") == "finder-test" || qgetenv("WINSCP_UITEST") == "drag-test|move" || qgetenv("WINSCP_UITEST") == "drag-test|copy" ||
            qgetenv("WINSCP_UITEST") == "drag-test|across|move" || qgetenv("WINSCP_UITEST") == "drag-test|across|copy" ||
            qgetenv("WINSCP_UITEST") == "drag-test|reverse|move" || qgetenv("WINSCP_UITEST") == "drag-test|reverse|copy" ||
            qgetenv("WINSCP_UITEST") == "drag-test|folder|move" || qgetenv("WINSCP_UITEST") == "drag-test|folder|copy" ||
            qgetenv("WINSCP_UITEST") == "drag-test|row|move" || qgetenv("WINSCP_UITEST") == "drag-test|row|copy" ||
            qgetenv("WINSCP_UITEST") == "quicklook-test" || qgetenv("WINSCP_UITEST") == "menu-test|init" || qgetenv("WINSCP_UITEST") == "menu-test|run" ||
            qgetenv("WINSCP_UITEST") == "tab-test|rename" || qgetenv("WINSCP_UITEST") == "tab-test|reopen" ||
            qgetenv("WINSCP_UITEST") == "menu-test|background" ||
            qgetenv("WINSCP_UITEST") == "dock-test|show" || qgetenv("WINSCP_UITEST") == "dock-test|restart" ||
            qgetenv("WINSCP_UITEST") == "sidebar-test" || qgetenv("WINSCP_UITEST") == "dock-menu-test" || qgetenv("WINSCP_UITEST") == "service-test" ||
            qgetenv("WINSCP_UITEST") == "link-test" || qgetenv("WINSCP_UITEST") == "folder-service-test" || qgetenv("WINSCP_UITEST") == "shortcut-test" || qgetenv("WINSCP_UITEST") == "share-test") &&
            qEnvironmentVariable("HOME") == root && qEnvironmentVariable("CFFIXED_USER_HOME") == root)) &&
          qgetenv("FREESCP_KEYCHAIN") == "off",
          "run via sync_e2e.py");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, root + "/settings");
}

inline void run(FilePanel * left, FilePanel * right,
                const std::function<bool(const engine::ConnectOptions &)> & connectWith,
                const std::function<void()> & openDialog)
{
  QSettings().setValue("updates/check", false);
  const auto root = qEnvironmentVariable("SYNC_ROOT");
  const auto protocol = qgetenv("SYNC_PROTOCOL");
  const auto options = QJsonDocument::fromJson(qgetenv("SYNC_CASE")).object();
  const auto site = options.value("site").toString("Test");
  const bool local = protocol == "local";
  if (local) right->navigate(root + "/right");
  else {
    require(protocol == "scp" || protocol == "sftp", "invalid protocol");
    engine::ConnectOptions o;
    const auto port = qEnvironmentVariableIntValue("SYNC_PORT");
    const auto proto = protocol == "scp" ? engine::Protocol::Scp : engine::Protocol::Sftp;
    if (!savedSiteNames().contains(site)) {
      o.host = "127.0.0.1";
      o.port = port;
      o.user = "test";
      o.password = qgetenv("SYNC_PASSWORD").toStdString();
      o.protocol = proto;
      require(saveSite(site, o), "cannot create test site");
    }
    require(loadSite(site, o) && o.host == "127.0.0.1" && o.protocol == proto && o.port == port,
            "wrong saved endpoint");
    require(connectWith(o), "test connection failed");
  }
  const QString source = root + (local && site == "Other" ? "/other" : "/left");
  left->navigate(source);
  if (options.contains("marked")) {
    left->view()->clearSelection();
    right->view()->clearSelection();
    left->selectNames(options["marked"].toVariant().toStringList());
    right->selectNames(options["other"].toVariant().toStringList());
  }
  require(left->path() == source && !left->isRemote() && right->isRemote() == !local &&
          right->path() == (local ? root + "/right" : protocol == "scp" ? "/home/test" : "/"),
          "wrong panel roots");

  QJsonObject result;
  QTimer::singleShot(0, qApp, [&] {
    auto * d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
    require(d && d->windowTitle() == "Synchronize", "missing sync dialog");
    auto * mode = d->findChild<QComboBox *>("syncDirection");
    auto * masks = d->findChild<QLineEdit *>("syncExclude");
    auto * table = d->findChild<QTableView *>();
    auto * buttons = d->findChild<QDialogButtonBox *>();
    QCheckBox * del = nullptr, * track = nullptr;
    for (auto * box : d->findChildren<QCheckBox *>()) {
      if (box->text().startsWith("Track")) track = box;
      if (box->text().startsWith("Delete")) del = box;
    }
    QAbstractButton * compare = nullptr, * apply = nullptr, * reset = nullptr;
    require(mode && masks && table && buttons && del && track, "missing sync controls");
    for (auto * button : buttons->buttons()) {
      switch (buttons->buttonRole(button)) {
        case QDialogButtonBox::ActionRole: compare = button; break;
        case QDialogButtonBox::AcceptRole: apply = button; break;
        case QDialogButtonBox::ResetRole: reset = button; break;
        default: break;
      }
    }
    require(compare && apply && reset, "missing sync actions");
    result = {{"mode", mode->currentIndex()}, {"delete", del->isChecked()},
              {"track", track->isChecked()}, {"masks", masks->text()}, {"baseline", reset->isEnabled()}};
    if (options.contains("mode")) mode->setCurrentIndex(options["mode"].toInt());
    if (options.contains("masks")) masks->setText(options["masks"].toString());
    if (options.contains("delete")) del->setChecked(options["delete"].toBool());
    if (options.contains("track")) track->setChecked(options["track"].toBool());
    if (options["checkSwitch"].toBool()) {
      const int original = mode->currentIndex();
      const bool checked = del->isChecked();
      mode->setCurrentIndex(2);
      require(!del->isEnabled() && !del->isChecked() && track->isVisible(), "delete active in both directions");
      mode->setCurrentIndex(original);
      require(del->isEnabled() && del->isChecked() == checked, "lost one-way setting");
    }
    require(del->isEnabled() == (mode->currentIndex() != 2) &&
            (mode->currentIndex() != 2 || !del->isChecked()), "invalid delete option");
    const auto action = options["action"].toString("apply");
    if (action == "save") { d->reject(); return; }

    if (options.contains("marked")) {
      auto *only=d->findChild<QCheckBox *>("syncSelectionOnly");
      require(only && !only->isChecked(),"no stored selection");
      if (action=="empty") { require(!only->isEnabled(),"empty selection"); d->reject(); return; }
      require(only->isEnabled(),"selection available");
      only->click();
    }
    compare->click();
    auto * model = table->model();
    QJsonArray rows;
    for (int i = 0; i < model->rowCount(); ++i)
      rows.append(QJsonArray{model->index(i, 0).data().toString(), model->index(i, 1).data().toString()});
    result["rows"] = rows;
    require(apply->isEnabled(), "comparison did not produce an applicable plan");
    if (action=="stale-selection" || action=="missing-selection") {
      if (action=="missing-selection") {
        require(QFile::remove(source+"/one"),"remove fixture");
      } else {
        left->view()->clearSelection();
        right->view()->clearSelection();
      }
      apply->click();
      require(!apply->isEnabled(),"invalid selection must not apply");
      d->reject();
      return;
    }
    if (action.startsWith("move-")) {
      auto *moves=d->findChild<QComboBox *>("syncMoves");
      require(moves && moves->count()==options["pairs"].toInt()+1,"move candidate count");
      if (action=="move-none") { d->reject(); return; }
      const bool cancel=action=="move-cancel";
      for (int n=0;n<options["take"].toInt(1);++n) {
        require(moves->isVisible() && moves->itemText(1).contains(" → "),"move paths");
        QTimer::singleShot(0,d,[cancel]{
          auto *box=qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          require(box && box->defaultButton()==box->button(QMessageBox::Cancel),"explicit choice");
          box->button(cancel?QMessageBox::Cancel:QMessageBox::Yes)->click();
        });
        moves->activated(1);
        require(model->rowCount()==rows.size()-(cancel?0:n+1),"move preview size");
      }
      if (cancel) { d->reject(); return; }
      if (action=="move-conflict") {
        QFile late(source+"/neu/Bild.jpg");
        require(late.open(QIODevice::WriteOnly|QIODevice::NewOnly) && late.write("new")==3,"late target");
      }
    }
    if (action == "retry-conflict") {
      require(protocol == "scp" && rows.size() == 1 &&
              rows.at(0).toArray().at(1).toString() == "payload-large", "unexpected conflict fixture");
      if (options["editLocal"].toBool()) {
        // Modify one byte after comparison, keeping both size and mtime.
        const auto path = source + "/payload-large";
        const auto stamp = std::filesystem::last_write_time(path.toStdString());
        QFile file(path);
        require(file.open(QIODevice::ReadWrite) && file.write("X", 1) == 1, "cannot alter local fixture");
        file.close();
        std::filesystem::last_write_time(path.toStdString(), stamp);
      }
      apply->click();
      require(d->isVisible() && !apply->isEnabled() && model->rowCount() == 0,
              "SCP conflict did not invalidate the preview");
      d->reject();
      return;
    }
    if (action == "interrupt" || action == "interrupt-file") {
      const bool midFile = action == "interrupt-file";
      require(!local && reset->isEnabled() && rows.size() == (midFile ? 1 : 3) && !del->isChecked(),
              "unexpected transfer plan for interruption");
      // Abort between files or during the first file, bypassing normal cleanup.
      engine::setProgressSink([first = QString(), midFile](const engine::TransferProgress & progress) mutable {
        const auto name = QFileInfo(QString::fromStdString(progress.file)).fileName();
        if (!name.startsWith("payload-")) return false;
        if (first.isEmpty()) first = name;
        if (midFile ? (progress.transferred >= 524288 && progress.transferred < progress.total) : name != first) {
          fprintf(stdout, "SYNC_INTERRUPTED\n");
          fflush(stdout);
          std::_Exit(42);
        }
        return false;
      });
      apply->click();
      engine::setProgressSink({});
      require(false, "transfer interruption point not reached");
    }
    if (action == "preview-retry") {
      require(!reset->isEnabled() && mode->currentIndex() != 2, "unexpected retry settings");
      d->reject();
      return;
    }
    if (action == "recover") {
      require(!reset->isEnabled() && mode->currentIndex() == 2 && track->isChecked(),
              "unexpected recovery mode or stale baseline");
      for (const auto & row : rows)
        require(!row.toArray().at(0).toString().startsWith("Delete"), "deletion during recovery");
    }
    if (action == "cancel-delete") {
      QTimer::singleShot(0, d, [d] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        require(box && box->parentWidget() == d && box->text().startsWith("Permanently delete") &&
                box->defaultButton() == box->button(QMessageBox::Cancel), "expected safe deletion prompt");
        box->button(QMessageBox::Cancel)->click();
      });
      apply->click();
      require(d->isVisible() && apply->isEnabled() && model->rowCount() == rows.size(),
              "canceled deletion lost preview");
      for (int i = 0; i < rows.size(); ++i)
        for (int column = 0; column < 2; ++column)
          require(model->index(i, column).data().toString() == rows.at(i).toArray().at(column).toString(),
                  "canceled deletion changed preview");
      masks->setText(masks->text() + "; another.tmp");
      require(!apply->isEnabled() && model->rowCount() == 0, "stale preview after editing exclusions");
      masks->setText(result["masks"].toString());
      d->reject();
      return;
    }
    if (action == "reset" || action == "cancel-reset") {
      require(reset->isEnabled(), "no history to reset");
      QTimer::singleShot(0, d, [action] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        require(box && box->text().startsWith("Reset sync history"), "missing reset confirmation");
        if (action == "cancel-reset") { box->reject(); return; }
        for (auto * button : box->buttons())
          if (box->buttonRole(button) == QMessageBox::DestructiveRole) { button->click(); return; }
        require(false, "no reset button");
      });
      reset->click();
      const bool canceled = action == "cancel-reset";
      require(reset->isEnabled() == canceled && apply->isEnabled() == canceled &&
              model->rowCount() == (canceled ? rows.size() : 0), "stale preview after reset");
      d->reject();
      return;
    }
    if (options["confirm"].toBool()) {
      QTimer::singleShot(0, d, [&, d] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        require(box && box->parentWidget() == d && box->button(QMessageBox::Yes) &&
                (box->text().startsWith("Permanently delete") || box->text().contains("deletion enabled")),
                "missing deletion confirmation");
        result["confirmed"] = true;
        box->button(QMessageBox::Yes)->click();
      });
    }
    apply->click();
    if (action=="move-conflict" || action=="move-error") {
      require(!apply->isEnabled() && !model->rowCount(),"stale move after failure");
      d->reject();
      return;
    }
    require(d->result() == QDialog::Accepted, "sync failed");
  });
  openDialog();
  require(!result.isEmpty() && result.value("confirmed").toBool() == options["confirm"].toBool(),
          "unexpected dialog outcome");
  fprintf(stdout, "SYNC_RESULT %s\n", QJsonDocument(result).toJson(QJsonDocument::Compact).constData());
  fflush(stdout);
}
}
