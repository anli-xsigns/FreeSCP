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

// Compare the pixels of the actual widget with a separately drawn, full label.
// No call to the production layout or hit-test functions.
static void verifyPaint(QWidget *bar, const QString &text, int left, int width, int shift=0)
{
  QTest::mouseMove(bar,QPoint(bar->width()-2,bar->height()-2));
  QEvent leave(QEvent::Leave);
  QApplication::sendEvent(bar,&leave);
  auto actual=bar->grab().toImage().convertToFormat(QImage::Format_ARGB32_Premultiplied);
  auto expected=actual.copy();
  const int natural=qCeil(QFontMetricsF(bar->font(),bar).horizontalAdvance(text))+10;
  const QRect clip(left,0,width,bar->height()-2);
  {
    QPainter painter(&expected);
    painter.setClipRect(clip);
    painter.fillRect(clip,bar->palette().brush(QPalette::Mid));
    painter.setPen(bar->palette().color(QPalette::WindowText));
    painter.setFont(bar->font());
    painter.drawText(QRect(left-shift,0,natural,bar->height()),Qt::AlignCenter|Qt::TextSingleLine,text);
  }
  if (actual!=expected) {
    qWarning()<<text<<bar->font()<<left<<width<<shift;
    qFatal("Rendered text differs from full label");
  }
}

static void geometry(FilePanel &panel,FilePanel &other,const QString &deep)
{
  auto *caption=dynamic_cast<PathCaption*>(panel.findChild<QStackedWidget*>());
  auto *bar=caption->currentWidget();
  const auto original=bar->font();
  const auto sibling=other.path();
  const auto longName=QString("Überblick 名字 ").repeated(5)+"Fin";
  panel.resize(1400,500);
  panel.show();
  panel.setActive(false);
  for (int pt : {10,15,20}) {
    QFont font=original;
    font.setPointSize(pt);
    caption->setFont(font);
    const QFontMetricsF fm(font,bar);
    const int slash=qCeil(fm.horizontalAdvance("/"))+10;
    const int prefix=slash+16;
    const int more=qCeil(fm.horizontalAdvance("…"))+10;
    const int natural=qCeil(fm.horizontalAdvance(longName))+10;
    auto resize=[&](int width) {
      caption->setFixedWidth(width);
      QApplication::processEvents();
      CHECK(bar->width()==width);
    };
    for (int width : {900,130,95,220,120,900}) {
      resize(width);
      caption->setPath("/root");
      verifyPaint(bar,"/",0,slash);
      verifyPaint(bar,"root",prefix,qMin(width-prefix-16,qCeil(fm.horizontalAdvance("root"))+10));
      if (panel.isRemote()) CHECK(panel.navigate("/root"));
      QTest::mouseClick(bar,Qt::LeftButton,{},QPoint(slash/2,bar->height()/2));
      CHECK(!caption->editing() && !QApplication::activePopupWidget() && panel.path()=="/");
      if (panel.isRemote()) { panel.goBack(); CHECK(panel.path()=="/root"); }
      CHECK(panel.navigate(deep));
      QTest::mouseClick(bar,Qt::LeftButton,{},QPoint(slash/2,bar->height()/2));
      CHECK(panel.path()=="/" && !caption->editing() && !QApplication::activePopupWidget());
      panel.goBack();
      CHECK(panel.path()==deep && sibling==other.path());
    }
    const auto target=deep+"/"+longName;
    CHECK(panel.navigate(target));
    resize(170);
    const int viewport=bar->width()-prefix-more-16;
    verifyPaint(bar,longName,prefix+more,viewport);
    QWheelEvent wheel(QPointF(120,6),QPointF(120,6),QPoint(-10000,0),{},Qt::NoButton,
                      Qt::NoModifier,Qt::ScrollUpdate,false);
    QApplication::sendEvent(bar,&wheel);
    verifyPaint(bar,longName,prefix+more,viewport,natural-viewport);
    verifyPaint(bar,"/",0,slash);
    QTest::keySequence(bar,QKeySequence::Copy);
    CHECK(QApplication::clipboard()->text()==target);
    QTest::mouseClick(bar,Qt::LeftButton,{},QPoint(slash+8,bar->height()/2));
    auto *menu=qobject_cast<QMenu*>(QApplication::activePopupWidget());
    CHECK(menu && !caption->editing());
    menu->close();
    QApplication::processEvents();
    choose(bar,deep,prefix+more/2);
    CHECK(panel.path()==deep);
    panel.goBack();
    CHECK(panel.path()==target);
    resize(3500);
    int x=0;
    for (const auto &step : panellogic::pathHierarchy(s8(target))) {
      const auto name=u8(step.label);
      int w=qCeil(fm.horizontalAdvance(name))+10;
      verifyPaint(bar,name,x,w);
      x+=w+16;
    }
    QTest::mouseClick(bar,Qt::LeftButton,{},QPoint(x-natural-16-24,bar->height()/2));
    CHECK(panel.path()==deep);
    panel.goBack();
    CHECK(panel.path()==target);
    resize(170);
    QTest::keyClick(bar,Qt::Key_End);
    QTest::mouseClick(bar,Qt::LeftButton,{},QPoint(slash/2,bar->height()/2));
    CHECK(panel.path()=="/" && sibling==other.path());
    panel.goBack();
    CHECK(panel.path()==target);
  }
  caption->setMinimumWidth(0);
  caption->setMaximumWidth(QWIDGETSIZE_MAX);
  caption->setFont(original);
  qInfo()<<"PASS painted labels, slash, scroll, menu, history"<<panel.isRemote()<<bar->devicePixelRatioF();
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
  const QFontMetricsF fm(bar->font(),bar);
  for (const auto & step : panellogic::pathHierarchy(s8(deep))) {
    if (u8(step.path) == parent) break;
    x += qCeil(fm.horizontalAdvance(u8(step.label))) + 26;
  }
  QTest::mouseClick(bar, Qt::LeftButton, {}, QPoint(x+5+qCeil(fm.horizontalAdvance("Ü Test"))/2,bar->height()/2));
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
  choose(bar, parent, qCeil(fm.horizontalAdvance("/")) + 31);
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
  CHECK((argc == 3 || argc == 4) && QApplication::platformName() == "offscreen");
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, argv[1]);
  app.setOrganizationName("FreeSCPTest");
  FilePanel local, remote;
  const bool ssh=argc==4 && QString(argv[3])=="sftp";
  if (ssh) geometry(local,remote,QString(argv[1])+"/Ü Test/Ü Test/Bilder");
  exercise(local, argv[1]);
  engine::ConnectOptions o;
  o.protocol = engine::Protocol::Ftp; o.host = "127.0.0.1"; o.port = atoi(argv[2]);
  o.user = "anonymous"; o.password = "test@example.invalid";
  if (ssh) {
    o.protocol=engine::Protocol::Sftp;
    o.useAgent=false;
    engine::setQueryCallback([](const engine::ServerQuery &q) {
      if (q.identity && !q.changed)
        for (int i=0;i<int(q.buttons.size());++i) if (q.buttons[i]=="Connect Once") return i;
      return q.cancelIndex;
    });
  }
  auto result = engine::connect(o);
  CHECK(result.ok);
  remote.setRemote("loopback");
  if (ssh) geometry(remote,local,"/Ü Test/Ü Test/Bilder");
  exercise(remote, "");
  CHECK(local.path() == "/");
  engine::disconnectSftp();
  engine::shutdown(3000);
}
