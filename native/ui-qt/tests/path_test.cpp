#include "filepanel.h"
#include <QtTest/QTest>

#define CHECK(expr) do { if (!(expr)) qFatal("line %d: %s", __LINE__, #expr); } while (0)

static void choose(QWidget * widget, const QString & text, int x = -1)
{
  QTimer::singleShot(20, [text] {
    auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    CHECK(menu);
    for (auto * action : menu->actions()) {
      if (action->text() == text) {
        menu->setActiveAction(action);
        QTest::keyClick(menu, Qt::Key_Return);
        return;
      }
    }
    qFatal("Missing menu action");
  });
  if (x >= 0) QTest::mouseClick(widget, Qt::LeftButton, {}, QPoint(x, 5));
  else {
    QContextMenuEvent context(QContextMenuEvent::Mouse, QPoint(5,5), widget->mapToGlobal(QPoint(5,5)));
    QApplication::sendEvent(widget, &context);
  }
}

static void exercise(FilePanel & panel, const QString & root)
{
  int errors = 0;
  bool active = false;
  panel.onActivated = [&] { active = true; };
  panel.onListError = [&](const QString & msg) { CHECK(!msg.isEmpty()); ++errors; };
  const QString parent = root + "/Ü Test";
  const QString deep = parent + "/Ü Test/Bilder";
  panel.resize(1200, 500);
  panel.show();
  panel.navigate(deep);
  QApplication::processEvents();
  CHECK(errors == 0 && panel.path() == deep);
  auto * caption = dynamic_cast<PathCaption *>(panel.findChild<QStackedWidget *>());
  CHECK(caption);
  auto * bar = caption->currentWidget();
  auto * edit = caption->findChild<QLineEdit *>();
  auto * clip = QApplication::clipboard();
  int x = 0;
  const QFontMetrics fm(bar->font());
  for (const auto & step : panellogic::pathHierarchy(s8(deep))) {
    if (u8(step.path) == parent) break;
    x += fm.horizontalAdvance(u8(step.label)) + 10;
  }
  QTest::mouseClick(bar, Qt::LeftButton, {}, QPoint(x+5, 5));
  CHECK(active && panel.path() == parent);
  panel.goBack(); CHECK(panel.path() == deep);
  int rows = panel.view()->model()->rowCount();
  for (const QString & bad : QStringList{root + "/missing", root + "/file", "/one\n/two", "relative"}) {
    clip->setText(bad);
    QTest::keySequence(bar, QKeySequence::Paste);
    CHECK(panel.path() == deep && panel.view()->model()->rowCount() == rows);
  }
  CHECK(errors == 4);
  panel.goForward(); CHECK(panel.path() == parent);
  QTest::mouseClick(bar, Qt::LeftButton, {}, QPoint(bar->width()-4, 5));
  CHECK(caption->editing() && edit->text() == parent);
  edit->setSelection(0, 2);
  QTest::keySequence(edit, QKeySequence::Copy);
  CHECK(clip->text() == parent.left(2));
  edit->setText("cancel");
  QTest::keyClick(edit, Qt::Key_Escape);
  CHECK(!caption->editing() && panel.path() == parent);
  panel.editPath();
  edit->setText(deep);
  QTest::keyClick(edit, Qt::Key_Return);
  CHECK(panel.path() == deep);
  caption->setFixedWidth(98);
  QApplication::processEvents();
  QTest::keySequence(bar, QKeySequence::Copy);
  CHECK(clip->text() == deep);
  clip->clear();
  choose(bar, "Copy path");
  CHECK(clip->text() == deep);
  choose(bar, parent, fm.horizontalAdvance("/") + 15);
  CHECK(panel.path() == parent);
  panel.goBack();
  clip->setText(parent);
  choose(bar, "Paste");
  CHECK(panel.path() == parent);
  panel.goBack();
  panel.editPath();
  edit->setSelection(0, 3);
  choose(edit, "Copy");
  CHECK(clip->text() == deep.left(3));
  clip->setText(parent);
  QTest::keySequence(edit, QKeySequence::Paste);
  CHECK(!caption->editing() && panel.path() == parent);
  panel.goBack(); CHECK(panel.path() == deep);
  QTest::mouseClick(bar, Qt::LeftButton, {}, QPoint(5, 5));
  CHECK(panel.path() == "/");
  QTest::mouseClick(bar, Qt::LeftButton, {}, QPoint(5, 5));
  CHECK(caption->editing() && edit->text() == "/");
  QTest::keyClick(edit, Qt::Key_Escape);
  CHECK(errors == 4);
  panel.onActivated = nullptr;
  panel.onListError = nullptr;
  qInfo("PASS %s path navigation", panel.isRemote() ? "remote" : "local");
}

int main(int argc, char ** argv)
{
  QApplication app(argc, argv);
  CHECK(argc == 3 && QApplication::platformName() == "offscreen");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, argv[1]);
  app.setOrganizationName("FreeSCPTest");
  FilePanel local, remote;
  exercise(local, argv[1]);
  engine::ConnectOptions o;
  o.protocol = engine::Protocol::Ftp; o.host = "127.0.0.1"; o.port = atoi(argv[2]);
  o.user = "anonymous"; o.password = "test@example.invalid";
  auto result = engine::connect(o);
  CHECK(result.ok);
  remote.setRemote("loopback");
  exercise(remote, "");
  CHECK(local.path() == "/");
  engine::disconnectSftp();
  engine::shutdown(3000);
}
