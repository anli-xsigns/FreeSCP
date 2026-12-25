// Test the real login dialog with a temporary profile and no system keychain backend.
#include "keychain.h"
#include "logindialog.h"
#include <QApplication>
#include <QLineEdit>
#include <QInputDialog>
#include <QMimeData>
#include <QDropEvent>
#include <memory>
#include <QMenu>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QTreeWidget>
#include <QUuid>

#define CHECK(expr) do { if (!(expr)) qFatal("line %d: %s", __LINE__, #expr); } while (0)

static bool moving = false;
static bool multi = false;
static int accesses = 0;
namespace keychain {
bool available() { return true; }
bool authorize(QString *, bool) { return true; }
bool sessionLocked() { return false; }
bool biometricAvailable() { return false; }
bool biometricWanted() { return false; }
void lockSession() {}
QString describe() { return "test"; }
Result read(const Item &, QByteArray &, QString *) { ++accesses; return Result::NotFound; }
bool write(const Item &, const QByteArray &, QString *) { qFatal("Unexpected password write"); }
bool remove(const Item & item, QString *)
{
  ++accesses;
  QSettings().remove("mock/" + item.account + "/" + item.service);
  return true;
}
}

static const QMap<QString, QString> sites = {
  {"Hidden", "A/Kunde/Sub/Deep"}, {"Visible", "A/Kunde"}, {"Single", ""},
  {"Neighbour", "A/Kunde Alt"}, {"Other", "B/Kunde"}
};

static void verify(const QStringList & deleted, bool promoted = false, bool relocated = false)
{
  QSettings s;
  for (auto it = sites.begin(); it != sites.end(); ++it) {
    const auto name = it.key();
    const bool keep = !deleted.contains(name);
    CHECK(s.contains("sites/" + name + "/host") == keep);
    CHECK(s.contains("sync/sites/" + s.value("ids/" + name).toString() + "/history") == keep);
    for (QString service : {"FreeSCP", "FreeSCP proxy", "FreeSCP tunnel"})
      CHECK(s.contains("mock/" + name + "/" + service + " [DeleteTest]") == keep);
    if (keep) {
      QString folder = it.value();
      if (promoted && name == "Visible") folder.clear();
      if (promoted && name == "Hidden") folder = "Sub/Deep";
      if (promoted && name == "Neighbour") folder = "Kunde Alt";
      if (relocated && (name == "Hidden" || name == "Other")) folder = "A/Kunde Alt";
      CHECK(s.value("sites/" + name + "/folder").toString() == folder);
      CHECK(s.value("sites/" + name + "/siteId") == s.value("ids/" + name));
      CHECK(s.value("sites/" + name + "/host") == "test.invalid");
      CHECK(s.value("sites/" + name + "/pass") == "keychain:");
    }
  }
}

static void exercise(bool reopen)
{
  auto * dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
  CHECK(dlg);
  auto * tree = dlg->findChild<QTreeWidget *>();
  auto * search = dlg->findChild<QLineEdit *>("siteSearch");
  QAction * action = nullptr;
  for (auto * a : tree->actions()) if (a->text() == "&Delete") action = a;
  CHECK(action && !action->isEnabled() && search);
  auto find = [&](QString path) {
    auto * node = tree->invisibleRootItem();
    for (const auto & part : path.split('/')) {
      QTreeWidgetItem * next = nullptr;
      for (int i = 0; i < node->childCount(); ++i)
        if (node->child(i)->text(0) == part) next = node->child(i);
      if (!next) return next;
      node = next;
    }
    return node;
  };
  if (multi) {
    const QString hidden = "A/Kunde/Sub/Deep/Hidden", visible = "A/Kunde/Visible";
    const QString neighbour = "A/Kunde Alt/Neighbour", other = "B/Kunde/Other";
    if (!reopen) {
      tree->expandAll();
      auto click = [&](QString path, Qt::KeyboardModifiers mods = Qt::NoModifier,
                       Qt::MouseButton button = Qt::LeftButton) {
        auto * item = find(path);
        CHECK(item);
        tree->scrollToItem(item);
        QTest::mouseClick(tree->viewport(), button, mods, tree->visualItemRect(item).center());
      };
      click(hidden);
      click(other, Qt::ControlModifier);
      CHECK(tree->selectedItems().size() == 2);
      click(other, Qt::ControlModifier);
      CHECK(tree->selectedItems() == QList<QTreeWidgetItem *>{find(hidden)});
      click(hidden);
      click(other, Qt::ShiftModifier);
      CHECK(tree->selectedItems().size() >= 3);
      for (auto * item : tree->selectedItems()) CHECK(!item->data(0, Qt::UserRole).toString().isEmpty());
      click(hidden);
      click(other, Qt::ControlModifier);
      find("A/Kunde")->setExpanded(false);
      CHECK(tree->selectedItems() == QList<QTreeWidgetItem *>{find(other)});
      tree->expandAll();
      click(hidden);
      click(other, Qt::ControlModifier);
      search->setText("Hidden");
      CHECK(tree->selectedItems() == QList<QTreeWidgetItem *>{find(hidden)});
      search->clear();
      tree->expandAll();
      click(hidden);
      click(other, Qt::ControlModifier);
      click(neighbour, Qt::ControlModifier);
      click(hidden, Qt::NoModifier, Qt::RightButton);
      tree->customContextMenuRequested(tree->visualItemRect(find(hidden)).center());
      auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      CHECK(menu && tree->selectedItems().size() == 3);
      QAction * move = nullptr;
      for (auto * a : menu->actions()) {
        if (a->text().startsWith("&Move")) move = a;
        if (a->text().startsWith("&Rename") || a->text().startsWith("D&uplicate")) CHECK(!a->isEnabled());
      }
      CHECK(move && move->isEnabled());
      menu->close();
      auto drag = [&](QString from, QString to) {
        dlg->activateWindow();
        tree->setFocus();
        QApplication::processEvents();
        auto * view = tree->viewport();
        CHECK(find(from)->isSelected());
        const auto end = tree->visualItemRect(find(to)).center();
        auto * model = tree->model();
        std::unique_ptr<QMimeData> data(model->mimeData(tree->selectionModel()->selectedIndexes()));
        QDragEnterEvent enter(end, Qt::MoveAction, data.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view, &enter);
        CHECK(enter.isAccepted());
        QDropEvent drop(end, Qt::MoveAction, data.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view, &drop);
        CHECK(drop.isAccepted());
        tree->expandAll();
      };
      for (bool cancel : {true, false}) {
        QTimer::singleShot(0, [cancel] {
          auto * prompt = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
          CHECK(prompt);
          prompt->setTextValue("/A/Kunde Alt");
          if (cancel) prompt->reject(); else prompt->accept();
        });
        move->trigger();
        verify({}, false, !cancel);
      }
      CHECK(accesses == 0);
      tree->expandAll();
      click("A/Kunde Alt/Hidden");
      click("A/Kunde Alt/Other", Qt::ControlModifier);
      drag("A/Kunde Alt/Hidden", "A/Kunde");
      CHECK(find("A/Kunde/Hidden") && find("A/Kunde/Other"));
      click("A/Kunde/Hidden");
      click("A/Kunde/Other", Qt::ControlModifier);
      drag("A/Kunde/Hidden", "New Site");
      CHECK(find("Hidden") && find("Other"));
      click("Hidden");
      click("Other", Qt::ControlModifier);
      drag("Hidden", "A/Kunde Alt");
      verify({}, false, true);
      tree->expandAll();
      click(visible);
      click("Single", Qt::ControlModifier);
      for (int i = 0; i < 4; ++i) {
        bool asked = false;
        dlg->activateWindow();
        tree->setFocus();
        QApplication::processEvents();
        QTimer::singleShot(0, [&] {
          auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          CHECK(box && box->defaultButton() == box->button(QMessageBox::Cancel));
          for (auto text : {"2 saved sites", "Visible", "Single", "passwords", "sync history"})
            CHECK(box->text().contains(text));
          asked = true;
          if (!i) box->defaultButton()->click();
          else if (i == 1) QTest::keyClick(box, Qt::Key_Escape);
          else if (i == 2) box->close();
          else for (auto * b : box->buttons()) if (box->buttonRole(b) == QMessageBox::DestructiveRole) {
            b->click();
            break;
          }
        });
        if (i == 1) QTest::keyClick(tree, Qt::Key_Backspace, Qt::ShiftModifier);
        else action->trigger();
        CHECK(asked);
        if (i < 3) verify({}, false, true);
      }
    }
    verify({"Single", "Visible"}, false, true);
    CHECK(find("A/Kunde/Sub/Deep") && find("B/Kunde") && !find("Single") && !find(visible));
    CHECK(find("A/Kunde Alt")->childCount() == 3 && find("A/Kunde Alt/Other") && find("A/Kunde Alt/Hidden"));
    qInfo("PASS multi selection, move and delete%s", reopen ? " after restart" : "");
    dlg->reject();
    return;
  }
  if (!reopen) {
    auto * folder = find("A/Kunde");
    CHECK(folder);
    tree->expandAll();
    folder->setExpanded(false);
    tree->setCurrentItem(folder, 0, QItemSelectionModel::ClearAndSelect);
    CHECK(action->isEnabled());
    tree->customContextMenuRequested(tree->visualItemRect(folder).center());
    auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    CHECK(menu && menu->actions().contains(action) && action->isEnabled());
    menu->close();
    search->setText("Visible");
    CHECK(find("A/Kunde/Sub/Deep/Hidden")->isHidden());
    tree->setCurrentItem(folder, 0, QItemSelectionModel::ClearAndSelect);
    const auto before = QSettings().value("siteFolders");
    enum Choice { Cancel, Escape, Close, Confirm, Move, Conflict, Root };
    auto attempt = [&](Choice choice, bool branch, bool shortcut = false) {
      if (shortcut) {
        dlg->activateWindow();
        tree->setFocus();
        QApplication::processEvents();
        CHECK(tree->hasFocus());
      }
      bool asked = false;
      QTimer::singleShot(0, [&] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        CHECK(box && box->defaultButton() == box->button(QMessageBox::Cancel));
        if (choice == Root) {
          CHECK(box->text().contains("main list"));
        } else if (branch) {
          CHECK(box->text().contains("up to “A”"));
          for (auto text : {"A/Kunde", "Subfolders: 3", "Saved sites: 2", "passwords", "sync history"})
            CHECK(box->text().contains(text));
        }
        asked = true;
        if (choice == Escape) QTest::keyClick(box, Qt::Key_Escape);
        else if (choice == Close) box->close();
        else if (choice == Cancel) box->defaultButton()->click();
        else {
          if (choice == Conflict) QTimer::singleShot(0, [] {
            auto * warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            CHECK(warning && warning->text().contains("A/Sub"));
            warning->accept();
          });
          const QString label = choice != Confirm ? "Move contents up and delete folder" :
                                branch ? "Delete folder and contents" : "Delete";
          for (auto * button : box->buttons())
            if (button->text() == label) {
              button->click();
              return;
            }
          qFatal("Missing delete button");
        }
      });
      CHECK(action->isEnabled());
      if (shortcut) {
        QTest::keyClick(tree, Qt::Key_Backspace, Qt::ShiftModifier);
      } else action->trigger();
      CHECK(asked);
    };
    for (auto choice : {Cancel, Escape, Close}) {
      attempt(choice, true, choice == Escape);
      verify({});
      CHECK(QSettings().value("siteFolders") == before && find("A/Kunde") == folder);
    }
    if (moving) {
      attempt(Conflict, true);
      verify({});
      CHECK(QSettings().value("siteFolders") == before && find("A/Sub"));
      search->clear();
      tree->setCurrentItem(find("A/Sub"), 0, QItemSelectionModel::ClearAndSelect);
      attempt(Confirm, false);
      search->setText("Visible");
      tree->setCurrentItem(find("A/Kunde"), 0, QItemSelectionModel::ClearAndSelect);
      attempt(Move, true);
      CHECK(find("A/Visible") && find("A/Sub/Deep/Hidden") && find("A/Leer") && !find("A/Kunde"));
      tree->setCurrentItem(find("A"), 0, QItemSelectionModel::ClearAndSelect);
      attempt(Root, true);
    } else {
      attempt(Confirm, true);
      verify({"Hidden", "Visible"});
      CHECK(!find("A/Kunde") && !action->isEnabled());
      for (auto path : {"Empty", "Single"}) {
        CHECK(find(path));
        tree->setCurrentItem(find(path), 0, QItemSelectionModel::ClearAndSelect);
        attempt(Confirm, false);
      }
    }
  }
  if (moving) {
    verify({}, true);
    CHECK(find("Visible") && find("Sub/Deep/Hidden") && find("Leer") && !find("A"));
    CHECK(find("Kunde Alt/Neighbour") && find("B/Kunde/Other"));
    CHECK(accesses == 0);
    qInfo("PASS conflict, nested and root promotion, no keychain access%s", reopen ? " after restart" : "");
    dlg->reject();
    return;
  }
  verify({"Hidden", "Visible", "Single"});
  CHECK(!find("A/Kunde") && !find("Empty") && !find("Single"));
  CHECK(find("A/Kunde Alt/Neighbour") && find("B/Kunde/Other"));
  CHECK(QSettings().value("siteFolders").toStringList() == QStringList({"A", "A/Kunde Alt", "B/Kunde"}));
  qInfo("PASS %s", reopen ? "reopened profile" : "delete, cancellation, shortcut and mock keychain");
  dlg->reject();
}

int main(int argc, char ** argv)
{
  qputenv("QT_QPA_PLATFORM", "offscreen");
  qunsetenv("WINSCP_LOGIN_SELECT_SITE");
  qunsetenv("WINSCP_LOGIN_SAVE_AS");
  QApplication app(argc, argv);
  QTemporaryDir temp;
  CHECK(temp.isValid());
  multi = qEnvironmentVariableIsSet("TEST_MULTI");
  moving = !multi && qEnvironmentVariableIsSet("TEST_PROMOTE");
  const bool reopen = argc == 2;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, reopen ? argv[1] : temp.path());
  app.setOrganizationName("DeleteTest");
  if (!reopen) {
    QSettings s;
    s.setValue("siteFolders", QStringList{"A", "A/Kunde", "A/Kunde/Sub/Deep", "A/Kunde/Leer",
                                         "A/Kunde Alt", "B/Kunde", "Empty"});
    if (moving) s.setValue("siteFolders", s.value("siteFolders").toStringList() << "A/Sub");
    for (auto it = sites.begin(); it != sites.end(); ++it) {
      const auto name = it.key();
      const auto id = QUuid::createUuid().toString();
      s.setValue("ids/" + name, id);
      s.setValue("sites/" + name + "/siteId", id);
      s.setValue("sites/" + name + "/host", "test.invalid");
      s.setValue("sites/" + name + "/folder", it.value());
      s.setValue("sync/sites/" + id + "/history", true);
      for (QString key : {"pass", "proxyPass", "tunnelPass"})
        s.setValue("sites/" + name + "/" + key, "keychain:");
      for (QString service : {"FreeSCP", "FreeSCP proxy", "FreeSCP tunnel"})
        s.setValue("mock/" + name + "/" + service + " [DeleteTest]", true);
    }
  }
  bool tested = false;
  QTimer::singleShot(0, [&] { exercise(reopen); tested = true; });
  showLoginDialog(nullptr);
  CHECK(tested);
  if (!reopen) {
    CHECK(QProcess::execute(app.applicationFilePath(), {temp.path()}) == 0);
    if (!moving && !multi) {
      qputenv("TEST_MULTI", "1");
      CHECK(QProcess::execute(app.applicationFilePath(), QStringList{}) == 0);
      qunsetenv("TEST_MULTI");
      qputenv("TEST_PROMOTE", "1");
      CHECK(QProcess::execute(app.applicationFilePath(), QStringList{}) == 0);
    }
  }
}
