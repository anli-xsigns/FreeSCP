// Run test_site_rename without arguments. A second process reopens the same temporary profile.
#include "logindialog.h"
#include <QAction>
#include <QApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QProcess>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>
#include <QUuid>

#define CHECK(expr) do { if (!(expr)) qFatal("line %d: %s", __LINE__, #expr); } while (0)

static void exercise(bool reopen)
{
  auto * dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget());
  CHECK(dialog);
  auto * tree = dialog->findChild<QTreeWidget *>();
  auto * search = dialog->findChild<QLineEdit *>("siteSearch");
  QAction * rename = nullptr;
  for (auto * action : dialog->findChildren<QAction *>())
    if (action->text().startsWith("&Rename")) rename = action;
  CHECK(tree && search && rename && !rename->isEnabled());

  auto find = [&](QString path) {
    auto * node = tree->invisibleRootItem();
    for (auto part : path.split('/')) {
      QTreeWidgetItem * next = nullptr;
      for (int i = 0; i < node->childCount(); ++i)
        if (node->child(i)->text(0) == part) next = node->child(i);
      if (!next) return next;
      node = next;
    }
    return node;
  };
  auto change = [&](const QString & path, const QString & proposed, bool cancel = false) {
    auto * node = find(path);
    CHECK(node);
    tree->setCurrentItem(node);
    CHECK(rename->isEnabled());
    QTimer::singleShot(0, [=] {
      auto * prompt = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
      CHECK(prompt && prompt->textValue() == path.section('/', -1));
      prompt->setTextValue(proposed);
      if (cancel) prompt->reject(); else prompt->accept();
    });
    rename->trigger();
  };

  QSettings settings;
  if (!reopen) {
    const auto before = settings.value("siteFolders");
    change("A/Kunde", "Cancel", true);
    for (auto name : {"Kunde", "", "   ", ".", "..", "a/b", "a\\b", "Taken"}) {
      change("A/Kunde", name);
      CHECK(find("A/Kunde") && settings.value("siteFolders") == before);
    }
    change("A/Kunde/Empty", "Leer");
    CHECK(find("A/Kunde/Leer"));
    search->setText("Visible");
    CHECK(find("A/Kunde/Sub/Hidden")->isHidden());
    change("A/Kunde", "Taken"); // collision hidden by search
    CHECK(find("A/Kunde"));
    change("A/Kunde", "Grüner Ordner");
    CHECK(search->text() == "Visible");
    search->clear();
    change("B", "Other");
    change("Single", "Renamed");
  }
  CHECK(find("A/Grüner Ordner/Leer") && find("A/Grüner Ordner/Visible"));
  CHECK(find("A/Grüner Ordner/Sub/Hidden") && !find("A/Kunde"));
  CHECK(find("A/Kunde Alt/Unchanged") && find("Other/Kunde") && find("A/Taken"));
  CHECK(find("Renamed") && !find("Single"));
  const auto styles = settings.value("folderStyles").toMap();
  CHECK(styles.size() == 2 && styles.value("A/Grüner Ordner/Sub").toMap().value("symbol") == "circle");
  CHECK(styles.value("Other/Kunde").toMap().value("color") == "#3588ee");
  CHECK(settings.value("sites/Hidden/folder") == "A/Grüner Ordner/Sub");
  CHECK(settings.value("sites/Visible/folder") == "A/Grüner Ordner");
  CHECK(settings.value("sites/Unchanged/folder") == "A/Kunde Alt");
  CHECK(settings.value("sites/Hidden/pass") == "keychain:fixture");
  CHECK(settings.value("sites/Hidden/port").toInt() == 2022);
  CHECK(settings.value("sites/Hidden/custom") == "keep me");
  for (const auto & p : settings.value("siteFolders").toStringList())
    CHECK(p != "A/Kunde" && !p.startsWith("A/Kunde/") && p != "B" && !p.startsWith("B/"));
  qInfo("PASS %s", reopen ? "reopened profile" : "folder and site menu actions");
  dialog->reject();
}

int main(int argc, char ** argv)
{
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qunsetenv("FREESCP_KEYCHAIN");
  qunsetenv("WINSCP_LOGIN_SELECT_SITE");
  qunsetenv("WINSCP_LOGIN_SAVE_AS");
  QApplication app(argc, argv);
  QTemporaryDir temp;
  CHECK(temp.isValid());
  const bool reopen = argc == 2;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, reopen ? argv[1] : temp.path());
  app.setOrganizationName("FreeSCPSiteTest");
  if (!reopen) {
    QSettings s;
    s.setValue("folderStyles", QVariantMap{{"A/Kunde/Sub", QVariantMap{{"symbol", "circle"}}},
                                             {"B/Kunde", QVariantMap{{"color", "#3588ee"}}}});
    s.setValue("siteFolders", QStringList{"A", "A/Kunde", "A/Kunde/Sub", "A/Kunde/Empty",
                                        "A/Kunde Alt", "A/Taken", "B", "B/Kunde"});
    for (QString name : {"Hidden", "Visible", "Unchanged", "Single"}) {
      s.setValue("sites/" + name + "/siteId", QUuid::createUuid().toString());
      s.setValue("sites/" + name + "/host", "test.invalid");
    }
    s.setValue("sites/Hidden/folder", "A/Kunde/Sub");
    s.setValue("sites/Hidden/port", 2022);
    s.setValue("sites/Hidden/pass", "keychain:fixture");
    s.setValue("sites/Hidden/custom", "keep me");
    s.setValue("sites/Visible/folder", "A/Kunde");
    s.setValue("sites/Unchanged/folder", "A/Kunde Alt");
    s.sync();
  }
  bool tested = false;
  QTimer::singleShot(0, [&] { exercise(reopen); tested = true; });
  showLoginDialog(nullptr);
  CHECK(tested);
  if (!reopen) CHECK(QProcess::execute(app.applicationFilePath(), {temp.path()}) == 0);
}
