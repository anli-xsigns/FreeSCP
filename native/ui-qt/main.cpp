//---------------------------------------------------------------------------
// WinSCP native port — Qt 6 GUI, faithful to WinSCP's Commander interface.
//
// Skeleton mirrors WinSCP: an iconic Login dialog (sites tree + Session form) on startup, then
// the dual-pane Commander (local | remote) with per-panel address bars, the Name/Size/Changed/
// Rights/Owner columns, and the classic bottom function-key bar (F5 Copy / F6 Move / F7 Create
// Directory / F8 Delete / ...). Both panels talk to the ported engine through enginebridge.
//---------------------------------------------------------------------------
#include "handbook.h"
#include "translations.h"
#include "transfernotifications.h"
#include <QTemporaryDir>
#include "hostkeys.h"
#include "installkey.h"
#include "cloudstorage.h"
#include <QScopeGuard>
#include <cstdlib>
#include <cstdio>
#include <QScreen>
#include "displaylayout.h"
#include <QGuiApplication>
#include <QApplication>
#include <QTextBlock>
#include <QMainWindow>
#include <QSplitter>
#include <QTableView>
#include <QStandardItemModel>
#include <QHeaderView>
#include <QLineEdit>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QWidget>
#include <QLabel>
#include <QScopedValueRollback>
#include <QStatusBar>
#include <QMenuBar>
#include <QToolBar>
#include <QToolButton>
#include <QAccessible>
#include <QFocusFrame>
#include <QAction>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QMouseEvent>
#include <QDrag>
#include <QMimeData>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileDialog>
#include <QClipboard>
#include <QSysInfo>
#include "buildinfo.h"
#include "commandline.h"
#include <QUuid>
#include <QTreeView>
#include <QTabBar>
#include "tabhandoff.h"
#include <QSplitter>
#include <QFileSystemWatcher>
#include <QProcess>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QComboBox>
#include <QTabWidget>
#include <QString>
#include <QDialog>
#include <QFormLayout>
#include <QListWidget>
#include <QGridLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QSpinBox>
#include <QDialogButtonBox>
#include <QFrame>
#include <QPlainTextEdit>
#include <QTextDocument>
#include <QTextCursor>
#include <QCloseEvent>
#include <QDockWidget>
#include <QCheckBox>
#include <QProgressDialog>
#include <QRadioButton>
#include <QMenu>
#include <QTimer>
#include <QElapsedTimer>
#include <QSettings>
#include <QPainter>
#include <QPointer>
#include <QSaveFile>
#include "updatecheck.h"
#include "releasecatalog.h"
#include <QDesktopServices>
#include <QUrl>
#include <QDir>
#include <QFile>
#include <QTemporaryFile>
#include <QFileInfo>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <QFileIconProvider>
#include <QHash>
#include <QIcon>
#include <QFont>
#include <QStyle>
#include <algorithm>
#include <map>
#include <QEventLoop>
#include <functional>
#include <thread>
#include <atomic>
#include <future>
#include <deque>

#include "enginebridge.h"
#include "uicommon.h"
#include "logindialog.h"
#include "workspace.h"
#include "recentsites.h"
#include "connectiontest.h"
#include <QScopedValueRollback>
#include "transferjob.h"
#include "transferlimits.h"
#include "bandwidth.h"
#include "queuestore.h"
#include "scheduledjob.h"
#include "s3prefix.h"
#include "transferhistory.h"
#include "verifiedmove.h"
#include "overwrite.h"
#include "duplicatetree.h"
#include "servertrash.h"
#include "previewsource.h"
#include "checksums.h"
#include "transferverify.h"
#include "editguard.h"
#include "filetemplates.h"
#include "fileversions.h"
#include "comparetools.h"
#ifdef __APPLE__
#include "quicklook.h"
#endif
#include "queuetotals.h"
#include "transferstats.h"
#ifdef Q_OS_MACOS
#include "macmenu.h"
#include "macservices.h"
#ifdef FREESCP_SYNC_TEST
#include "tests/historyevents.h"
#endif
#include "loginitem.h"
#include "connectionlinks.h"
#include "shortcuts/bridge.h"
#include "dockprogress.h"
#endif
#include "finderupload.h"
#ifdef Q_OS_LINUX
#include "linuxdesktop.h"
#endif
#include "queueview.h"
#include <QTextDocument>
#include "batchlogin.h"
#include "terminallogic.h"
#include "sshterminal.h"
#include "jumpeditor.h"
#include "transferdialog.h"
#include "finddialog.h"
#include "diffview.h"
#include "panelcompare.h"
#include "filepanel.h"
#include "previewdock.h"
#include "storagelimits.h"
#include "storagereports.h"
#include "storagemap.h"
#include "storageexport.h"
#include "serverresources.h"
#include "serverdashboard.h"
#include "servercompare.h"
#include "serversearch.h"
#include "serverinspector.h"
#include "serverconfig.h"
#include "usercron.h"
#include "mounts.h"
#include "gittransfer.h"
#include "deployment.h"
#include "offlinequeue.h"
#include "offlinelist.h"
#include "deploypreview.h"
#include "deploymulti.h"
#include "networkshares.h"
#include "nfsshares.h"
#include "azureblob.h"
#include "nextcloud.h"
#include "onedrive.h"
#include "dropboxpanel.h"
#include "googledrive.h"
#include "googlebucket.h"
#include "storagecomparison.h"
#include "serverarchive.h"
#include "logviewer.h"
#include "batchrename.h"
#include "fileundo.h"
#include "protectiondialog.h"
#include "operationhistory.h"
#include "openrules.h"
#include <unistd.h>
#include <QUuid>
#include <fcntl.h>
#include <QDateTimeEdit>
#include "bookmarkbar.h"
#include "directorypairs.h"
#include "syncbrowse.h"
#include "recenttargets.h"
#include "serverpair.h"
#include "serversync.h"
#include "syncschedule.h"
#include "automationdialog.h"
#include "maintenancedialog.h"
#include "syncalerts.h"
#include "serveralerts.h"
#include "eventsounds.h"
#include "customcommands.h"
#include "workflows.h"
#include "sessionlogs.h"
#include "diagnostics.h"
#include "crashreports.h"
#ifdef FREESCP_SYNC_TEST
#include <sys/resource.h>
#include <signal.h>
#endif
#include "destinationnames.h"
#include "appendfile.h"
#ifdef Q_OS_MACOS
#include "finderdrag.h"
#include <QTemporaryDir>
#endif
#ifdef FREESCP_SYNC_TEST
#include "tests/syncdriver.h"
#include "tests/tabdriver.h"
#endif
#include "icons.h"
#include "propsdialog.h"
#include <QTableWidget>
#include "localops.h"
#include "batchprops.h"
#include "syncdialog.h"
#include "keepuptodate.h"
#include "connectwindow.h"
#include "lanaccess.h"
#include "launcherenv.h"
#include "externaleditor.h"
#include "editor.h"
#include "editortabs.h"
#include "documentsearch.h"
#include "editordrafts.h"
#include "editorhistory.h"
#include "editorformatter.h"
#ifdef FREESCP_SYNC_TEST
#include "structured.h"
#endif
#include "workrecovery.h"
#include "networkstate.h"
#include "editorfont.h"
#ifdef FREESCP_SYNC_TEST
#include "folderstyle.h"
#include <QTreeWidget>
#endif
#include "appearance.h"
#include "preferencesearch.h"
#include "quicksearch.h"
#include "preferencefile.h"
#include "secrets.h"
#include "credentiallock.h"

#ifndef FREESCP_VERSION
#define FREESCP_VERSION "dev"
#endif

static ConnectWindow * gConnectWindow = nullptr;   // up while a session opens (see the GUI pump)
// Preferences > Endurance (WinSCP's defaults). The transfer and stall ones are the engine's
// (engine::setEndurance); these two are the GUI's, as in WinSCP's GUIConfiguration.
static int gReopenAutoIdleMs = 9000;   // "if it breaks while idle": Reconnect presses itself after this (0 = off)
static int gReopenTimeoutMs = 0;       // "Keep reconnecting for" (0 = unlimited)
static engine::Endurance gEndurance;

//--- Preferences > Editors (WinSCP's editor list; externaleditor.h) ---------
static std::vector<exteditor::Editor> gEditors = exteditor::defaults();
static std::vector<exteditor::Editor> loadEditors()
{
  QSettings s;
  std::vector<exteditor::Editor> list;
  const int n = s.beginReadArray("editors");
  for (int i = 0; i < n; ++i)
  {
    s.setArrayIndex(i);
    exteditor::Editor e;
    e.kind = qBound(0, s.value("kind", 0).toInt(), 2);
    e.command = s.value("command").toString().toStdString();
    e.arguments=s.value("arguments").toString().toStdString();
    e.separate=s.value("separate",false).toBool();
    e.text=s.value("textMode",false).toBool();
    e.mask = s.value("mask", "*.*").toString().toStdString();
    list.push_back(e);
  }
  s.endArray();
  return list.empty() ? exteditor::defaults() : list;
}
static void saveEditors(const std::vector<exteditor::Editor> & list)
{
  QSettings s;
  s.remove("editors");
  s.beginWriteArray("editors", (int)list.size());
  for (int i = 0; i < (int)list.size(); ++i)
  {
    s.setArrayIndex(i);
    s.setValue("kind", list[i].kind);
    s.setValue("command", QString::fromStdString(list[i].command));
    s.setValue("arguments",QString::fromStdString(list[i].arguments));
    s.setValue("separate",list[i].separate);
    s.setValue("textMode",list[i].text);
    s.setValue("mask", QString::fromStdString(list[i].mask));
  }
  s.endArray();
  s.sync();
}
// WinSCP's Add / Edit Editor dialog: which editor, and for which files.
static bool editEditorDialog(QWidget * parent, exteditor::Editor & e, bool adding)
{
  QDialog d(parent);
  d.setWindowTitle(adding ? FscText::tr("Add Editor") : FscText::tr("Edit Editor"));
  auto * lay = new QVBoxLayout(&d);
  auto * edBox = new QGroupBox(FscText::tr("Editor"));
  auto * edGrid = new QGridLayout(edBox);
  auto * rbInternal = new QRadioButton(FscText::tr("&Internal editor")); rbInternal->setObjectName("editorInternal");
  auto * rbExternal = new QRadioButton(FscText::tr("&External editor:")); rbExternal->setObjectName("editorExternal");
  auto * rbAssoc = new QRadioButton(FscText::tr("&Associated application")); rbAssoc->setObjectName("editorAssociated");
  auto * cmd = new QLineEdit(QString::fromStdString(e.command)); cmd->setObjectName("editorCommand");
#ifdef __APPLE__
  cmd->setPlaceholderText(FscText::tr("/Applications/BBEdit.app"));
#else
  cmd->setPlaceholderText(FscText::tr("gedit !.!"));
#endif
  auto * browse = new QPushButton(FscText::tr("B&rowse\xE2\x80\xA6"));
  edGrid->addWidget(rbInternal, 0, 0, 1, 3);
  edGrid->addWidget(rbExternal, 1, 0, 1, 3);
  auto * cmdRow = new QHBoxLayout; cmdRow->addSpacing(20); cmdRow->addWidget(cmd, 1); cmdRow->addWidget(browse);
  edGrid->addLayout(cmdRow, 2, 0, 1, 3);
  auto * cmdHint = new QLabel(FscText::tr("The file is passed at the end of the command, or where !.! is written.")
#ifdef __APPLE__
                              + FscText::tr(" An application (.app) opens the file in its running window.")
#endif
                              );
  cmdHint->setWordWrap(true); cmdHint->setStyleSheet("color: gray;");
  edGrid->addWidget(cmdHint, 3, 0, 1, 3);
  auto *arguments=new QLineEdit(QString::fromStdString(e.arguments));
  arguments->setPlaceholderText(FscText::tr("Startup arguments"));
  auto *separate=new QCheckBox(FscText::tr("Start a new instance"));
  auto *textMode=new QCheckBox(FscText::tr("Remote text files: edit with LF and restore CRLF on upload"));
  auto *instanceHint=new QLabel(FscText::tr("New instances require a macOS application bundle. For other editors, use their startup arguments."));
  instanceHint->setWordWrap(true);
  separate->setChecked(e.separate);
  textMode->setChecked(e.text);
  edGrid->addWidget(arguments,4,0,1,3);
  edGrid->addWidget(separate,5,0,1,3);
  edGrid->addWidget(instanceHint,6,0,1,3);
  edGrid->addWidget(textMode,7,0,1,3);
  edGrid->addWidget(rbAssoc, 8, 0, 1, 3);
  edGrid->setColumnStretch(2, 1);
  (e.kind == exteditor::External ? rbExternal : e.kind == exteditor::Associated ? rbAssoc : rbInternal)->setChecked(true);
  auto * maskBox = new QGroupBox(FscText::tr("Editor autoselection"));
  auto * maskLay = new QVBoxLayout(maskBox);
  auto * mask = new QLineEdit(QString::fromStdString(e.mask)); mask->setObjectName("editorMask");
  auto * maskLabel = new QLabel(FscText::tr("Use this editor for &following files:")); maskLabel->setBuddy(mask);
  auto * maskHint = new QLabel(FscText::tr("For example *.php; *.html. *.* is every file. The first editor of the list whose mask matches is used."));
  maskHint->setWordWrap(true); maskHint->setStyleSheet("color: gray;");
  maskLay->addWidget(maskLabel); maskLay->addWidget(mask); maskLay->addWidget(maskHint);
  lay->addWidget(edBox); lay->addWidget(maskBox);
  auto * bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  lay->addWidget(bb);
  auto sync = [=] {
    const bool external=rbExternal->isChecked();
    cmd->setEnabled(external);
    browse->setEnabled(external);
    arguments->setEnabled(external);
    textMode->setEnabled(external);
#ifdef __APPLE__
    const bool app=exteditor::bundle(cmd->text().toStdString(),true);
#else
    const bool app=false;
#endif
    separate->setEnabled(external && app);
    instanceHint->setVisible(external && !app);
  };
  QObject::connect(cmd,&QLineEdit::textChanged,&d,sync);
  sync();
  for (QRadioButton * r : { rbInternal, rbExternal, rbAssoc }) QObject::connect(r, &QRadioButton::toggled, &d, sync);
  QObject::connect(browse, &QPushButton::clicked, &d, [&d, cmd] {
#ifdef __APPLE__
    const QString start = "/Applications";
#else
    const QString start = "/usr/bin";
#endif
    const QString f = QFileDialog::getOpenFileName(&d, "Select editor", start);
    if (!f.isEmpty()) cmd->setText(QString::fromStdString(exteditor::quoteIfNeeded(f.toStdString())));
  });
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] {
    if (rbExternal->isChecked() && exteditor::splitCommand(cmd->text().toStdString()).empty())
    { appMessage(&d, FscText::tr("Editor"), FscText::tr("Enter the external editor's command, or select it with Browse.")); return; }
    if (mask->text().trimmed().isEmpty()) { appMessage(&d, FscText::tr("Editor"), FscText::tr("Enter the files this editor is used for (*.* for every file).")); return; }
    d.accept();
  });
  QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  d.resize(500, d.sizeHint().height());
  if (execDialog(d, "editorpref") != QDialog::Accepted) return false;
  e.kind = rbExternal->isChecked() ? exteditor::External : rbAssoc->isChecked() ? exteditor::Associated : exteditor::Internal;
  e.command = (e.kind == exteditor::External) ? cmd->text().trimmed().toStdString() : std::string();
  e.mask = mask->text().trimmed().toStdString();
  e.arguments=arguments->text().toStdString();
  e.separate=separate->isEnabled() && separate->isChecked();
  e.text=textMode->isEnabled() && textMode->isChecked();
  return true;
}
// Runs fn now - or, when called while the engine is busy on this thread (inside its GUI pump: a
// timer, a finished worker, a file watcher), as soon as the engine is free. Work that calls the
// engine must never run inside the pump.
static void afterEngine(QObject * context, std::function<void()> fn)
{
  if (!engine::insideEngine()) { fn(); return; }
  QTimer::singleShot(50, context, [context, fn] { afterEngine(context, fn); });
}
static bool gConfirmDelete = true;     // confirm before deleting
static bool gConfirmOverwrite = true;  // confirm before overwriting (stored; enforcement TBD)
static transfer::Limits gLimits;
static transfer::Bandwidth bandwidth;
static bool gAltColors = true;         // alternating row colors in panels
static bool gCompareByTime = true;     // Compare Directories criteria (WinSCP defaults: time on, size off)
static bool gCompareBySize = false;


//===========================================================================

int main(int argc, char ** argv)
{
  if (!portable::prepare(argc,argv)) {
    std::fprintf(stderr,"FreeSCP: --portable requires a readable, writable profile directory without plaintext credentials.\n");
    return 2;
  }
#if defined(FREESCP_SYNC_TEST) && defined(Q_OS_MACOS)
  // LaunchServices sets HOME independently. Keep app-launched fixtures in
  // the same disposable profile as directly launched integration tests.
  const auto fixture=qgetenv("SYNC_ROOT");
  if ((qgetenv("WINSCP_UITEST")=="shortcut-test" || qgetenv("WINSCP_UITEST")=="share-test" || qgetenv("WINSCP_UITEST")=="folder-service-test" || qgetenv("WINSCP_UITEST")=="service-test" || qgetenv("WINSCP_UITEST")=="link-test") && fixture=="/private/tmp/fixture/profile" &&
      qgetenv("FREESCP_KEYCHAIN")=="off" && !access("/private/tmp/fixture/profile/.sync-test",F_OK)) {

    qputenv("HOME",fixture);
    qputenv("CFFIXED_USER_HOME",fixture);
  }
#endif
#ifdef Q_OS_LINUX
  QStringList desktopPaths;
  if (argc>1 && QByteArray(argv[1])=="--desktop-open") {
    for (int i=2;i<argc;++i) desktopPaths<<QFile::decodeName(argv[i]);
    argc=1;
    argv[1]=nullptr;
  }
#endif
  if (commandLine::requested(argc,argv)) return commandLine::run(argc,argv);
  QApplication app(argc, argv);
  cloudstorage::setup();
  // File and server names are data, including in Qt-created form labels.
  struct PlainLabels final : QObject {
    bool eventFilter(QObject *object,QEvent *event) override {
      if (event->type()==QEvent::Polish || event->type()==QEvent::ParentChange)
        if (auto *label=qobject_cast<QLabel*>(object); label && label->textFormat()==Qt::AutoText)
          label->setTextFormat(Qt::PlainText);
      return false;
    }
  } plainLabels;
  app.installEventFilter(&plainLabels);
#ifdef Q_OS_MACOS
  connectionLinks::Receiver incomingLinks;
#endif
#ifdef FREESCP_SYNC_TEST
  // Scripted tests which locate controls by their English labels must be
  // independent of the host language. Locale tests opt in explicitly.
  if (!qEnvironmentVariableIsSet("FREESCP_LANGUAGE") &&
      !qgetenv("WINSCP_UITEST").startsWith("access-test|") &&
      !qgetenv("WINSCP_UITEST").startsWith("locale-test|")) qputenv("FREESCP_LANGUAGE","en_US");
  syncTest::isolateSettings();
#endif
  // QSettings scope. Headless/offscreen test runs use an ISOLATED org so they never read or wipe the
  // user's real saved sites/prefs. Every QSettings() default-ctor below inherits this org + app name.
  // WINSCP_SETTINGS_ORG names another store (e.g. to render screenshots with the real platform
  // plugin without touching the user's settings).
  commandLine::settingsScope();
#ifdef Q_OS_LINUX
  DesktopInbox inbox;
  const auto forwarded=portable::active()?-1:inbox.start(desktopPaths);
  if (forwarded>=0) return forwarded;
  if (portable::active() && !desktopPaths.isEmpty() && !inbox.Open(desktopPaths)) return 2;
  bool externalLaunch=!desktopPaths.isEmpty();
#endif
  webhooks::initialize(false);
  sessionLogs::writer().configure(sessionLogs::Options::load());
  engine::setApplicationLog([](const std::string &entry){sessionLogs::writer().write(entry);});
  crashes::Capture crashCapture;
  const bool captureReady=crashCapture.set(crashes::enabled());
  engine::logLine("=== session start ===");
  AppCatalog catalog;
  FscText::install(catalog);
#ifdef Q_OS_MACOS
  QTranslator noticeCatalog;
  if (catalog.filePath()==":/i18n/freescp_de.qm" &&
      noticeCatalog.load(":/i18n/notifications_de.qm"))
    QCoreApplication::installTranslator(&noticeCatalog);
#endif
  app.setApplicationVersion(FREESCP_VERSION);
  app.setApplicationDisplayName("FreeSCP");   // stable app-menu name (avoids LaunchServices "FreeSCP 2")
#ifndef Q_OS_MACOS
  // The settings file holds the saved sites - with their passwords, unless a master password is set.
  // Qt creates it with the umask's permissions (0644: readable by every local user). Make the file
  // and its directory the user's alone before anything is written; Qt keeps an existing file's
  // permissions when it rewrites it. (macOS: the preferences system already writes 0600.)
  {
    const QString file = QSettings().fileName();
    const QString dir = QFileInfo(file).absolutePath();
    QDir().mkpath(dir);
    ::chmod(QFile::encodeName(dir).constData(), 0700);
    const int fd = ::open(QFile::encodeName(file).constData(), O_WRONLY | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
    if (fd >= 0) { ::fchmod(fd, 0600); ::close(fd); }
  }
#endif
  Appearance appearance;
  shortcuts::init();
  app.setWindowIcon(QIcon(":/winscp.png"));
  // AppImage: Qt has its plugin paths now (read once, kept); the programs this process opens get
  // the user's environment back (launcherenv.h)
  (void)QCoreApplication::libraryPaths();
  launcherenv::restore();
  { QSettings s;
    gShowHidden = s.value("prefs/showHidden", true).toBool();
    gConfirmDelete = s.value("prefs/confirmDelete", true).toBool();
    gConfirmOverwrite = s.value("prefs/confirmOverwrite", true).toBool();
    gLimits.load(s);
    bandwidth.load(s);
    gAltColors = s.value("prefs/altColors", true).toBool();
    gCompareByTime = s.value("prefs/compareByTime", true).toBool();
    gCompareBySize = s.value("prefs/compareBySize", false).toBool();
    engine::setAgentSocket(s8(s.value("ssh/agentSocket").toString()));     // "" = $SSH_AUTH_SOCK
    gReopenAutoIdleMs = qBound(0, s.value("endurance/reopenAutoIdle", 9000).toInt(), 300000);
    gReopenTimeoutMs = qBound(0, s.value("endurance/reopenTimeout", 0).toInt(), 86400000);
    gEndurance.reopenAuto = qBound(0, s.value("endurance/reopenAuto", 5000).toInt(), 300000);
    gEndurance.reopenAutoStall = qBound(0, s.value("endurance/reopenAutoStall", 60000).toInt(), 300000);
    gEndurance.reopenTimeout = gReopenTimeoutMs;
    engine::setEndurance(gEndurance);
    gEditors = loadEditors(); }
  engine::setTransferSettings(loadTransferSettings());   // text/binary, timestamps, masks, resume, speed limit

  displayLayout::Monitor displayMonitor;
  QMainWindow window;
  window.setProperty("commanderWindow",true);
  // A double edge remains distinct on both light and dark surfaces.
  class FocusRing final : public QFocusFrame {
  public:
    using QFocusFrame::QFocusFrame;
    void paintEvent(QPaintEvent *) override {
      QPainter painter(this);
      painter.setPen(Qt::black);
      painter.drawRect(rect().adjusted(0,0,-1,-1));
      painter.setPen(Qt::white);
      painter.drawRect(rect().adjusted(1,1,-2,-2));
    }
  };
  QObject::connect(qApp,&QApplication::focusChanged,&window,
      [ring=QPointer<FocusRing>()](QWidget*,QWidget *now) mutable {
    if (ring) ring->setWidget(nullptr);
    if (!now || qobject_cast<QMenu*>(now)) return;
    if (!ring) ring=new FocusRing(now->window());
    ring->setWidget(now);
  });
  CredentialLock credentialLock(window.statusBar());
  // Scripted-UI commands (WINSCP_UITEST); each feature registers the ones that exercise it.
  std::map<QString, std::function<void(const QStringList &)>> uiCmd;
  window.setWindowTitle(FscText::tr("FreeSCP"));
  if (portable::active()) {
    auto *profile=new QLabel(FscText::tr("Portable profile: %1").arg(portable::root),&window);
    profile->setTextFormat(Qt::PlainText);
    profile->setObjectName("portableProfile");
    auto help=FscText::tr("Passwords are saved only with a master password.");
    if (!portable::missing.isEmpty()) {
      profile->setText(profile->text()+" · "+FscText::tr("Missing or changed reference"));
      help+="\n"+portable::missing.join('\n').toHtmlEscaped();
    }
    profile->setToolTip(help);
    window.statusBar()->addPermanentWidget(profile);
  }
  // Wide enough for the six columns of a remote panel (Name ... Owner, Group) without a horizontal
  // scroll bar; never larger than the screen it opens on. A saved geometry wins.
  { QSize sz(1280, 760);
    const QScreen * scr = QGuiApplication::primaryScreen();
    if ((scr != nullptr) && (QGuiApplication::platformName() != "offscreen"))
      sz = sz.boundedTo(scr->availableGeometry().size() - QSize(40, 60));
    window.resize(sz); }
  { QSettings s;
    if (s.contains("win/geometry")) window.restoreGeometry(s.value("win/geometry").toByteArray());
    displayLayout::restore(&window,s.value("win/logicalRect").toRect()); }

  // Main toolbar, in the order of WinSCP's Commander: session, synchronization, tools, queue,
  // transfer settings. File operations live on each panel's own toolbar (see filepanel.h).
  auto * tb = window.addToolBar("Main");
  tb->setMovable(false);
  tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  tb->setIconSize(iconsizes::tools());
  auto * newTabTool = new QToolButton; newTabTool->setText(FscText::tr("New Tab")); newTabTool->setIcon(appIcon("newtab"));
  newTabTool->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); newTabTool->setToolTip(FscText::tr("Open a remote or local tab"));
  auto * newTabMenu = new QMenu(newTabTool);
  newTabTool->setMenu(newTabMenu); newTabTool->setPopupMode(QToolButton::InstantPopup);
  tb->addWidget(newTabTool);
  auto * actDisconnect = tb->addAction(appIcon("disconnect"), FscText::tr("Disconnect")); actDisconnect->setEnabled(false);
  tb->addSeparator();
  auto * tbSyncDirs = tb->addAction(appIcon("sync"), FscText::tr("Synchronize")); tbSyncDirs->setToolTip(FscText::tr("Synchronize the local directory with the remote one (Ctrl+S)"));
  auto * tbCompare = tb->addAction(appIcon("compare"), FscText::tr("Compare")); tbCompare->setToolTip(FscText::tr("Compare directories: mark the files that differ (Shift+F2)"));
  auto * actSync = tb->addAction(appIcon("syncbrowse"), FscText::tr("Sync browsing")); actSync->setCheckable(true);
  actSync->setToolTip(FscText::tr("Synchronized browsing: changing directory in one panel does the same in the other"));
  tb->addSeparator();
  auto * tbTerminal = tb->addAction(appIcon("terminal"), FscText::tr("Terminal")); tbTerminal->setToolTip(FscText::tr("Open the server in a terminal (Ctrl+T)"));
  tb->addSeparator();
  auto * tbQueue  = tb->addAction(appIcon("queue"), FscText::tr("Queue")); tbQueue->setCheckable(true); tbQueue->setToolTip(FscText::tr("Transfer queue (Ctrl+Q)"));
  auto * tbLog    = tb->addAction(appIcon("log"), FscText::tr("Log")); tbLog->setCheckable(true); tbLog->setToolTip(FscText::tr("Session log (Ctrl+L)"));
  tb->addSeparator();
  auto * tbXfer   = tb->addAction(appIcon("transfer"), FscText::tr("Transfer Settings")); tbXfer->setToolTip(FscText::tr("How files are transferred: text/binary, timestamps, masks, speed limit"));
  auto * tbPrefs  = tb->addAction(appIcon("settings"), FscText::tr("Preferences"));
  auto * actTree = new QAction(appIcon("tree"), FscText::tr("Directory &tree"), &window); actTree->setCheckable(true);
  auto *mainTools=new ToolbarLayout(tb,"main",{"tab","disconnect","sync","compare","browse","terminal","queue","log","transfer","preferences"});
  displayLayout::restore(&window,window.geometry());

  // Panels.
  auto * splitter = new QSplitter(Qt::Horizontal);
  auto * left = new FilePanel;
  auto * right = new FilePanel(nullptr,false,"right");
  left->setLocal();
  right->setLocal();
  splitter->addWidget(left);
  splitter->addWidget(right);
  { QSettings s;
    if (s.contains("win/splitter")) splitter->restoreState(s.value("win/splitter").toByteArray());
    else splitter->setSizes({ 550, 550 }); }

  auto * central = new QWidget;
  auto * centralLay = new QVBoxLayout(central);
  centralLay->setContentsMargins(0, 0, 0, 0);
  centralLay->setSpacing(0);
  // Session tab bar (one tab per open connection); hidden until the first connect.
  // Only the public endpoint is retained for an unsaved login. Never keep
  // ConnectOptions in the closed-tab stack (passwords, keys, tokens).
  struct Endpoint {
    std::string host, user;
    int port = 22;
    engine::Protocol protocol = engine::Protocol::Sftp;
    bool tls = false, explicitTls = true;
  };
  static quint64 nextTab = 0;
  struct ReopenPlan {
    QElapsedTimer elapsed;
    qint64 due = 0;
    bool paused = false;
    bool dismissed = false;
  };
  struct TabInfo {
    int session;
    QString standardTitle;
    QString siteId;
    QString color;
    QString symbol;
    Endpoint endpoint;
    int sessionId = 0; // immutable even when earlier tabs close
    bool lost = false;
    bool pinned = false;
    quint64 identity = ++nextTab;
    FilePanel::History localHistory = std::make_shared<FilePanel::Navigation>();
    FilePanel::History otherHistory = std::make_shared<FilePanel::Navigation>();
    ReopenPlan retry;
    bool directoryChanged = false;
  };
  class SessionTabs final : public QTabBar {
  public:
    std::vector<TabInfo> metadata;
    struct Destination {
      int session=0;
      quint64 identity=0;
      QString path;
      bool matches(const TabInfo &tab,QString dir) const {
        return session && session==tab.sessionId && identity==tab.identity && !tab.lost && path==dir;
      }
    } hovered;
    std::function<void(Destination,FilePanel *,QStringList)> dropFiles;
    std::function<void(Destination)> activateDrop;
    quint64 hoverEpoch=0,originIdentity=0;
    void clearHint() {
      ++hoverEpoch;
      if (hovered.session) QToolTip::hideText();
      hovered={};
    }
    QString folder(int i) const {return tabData(i).toStringList().value(0);}
    static QString endpointLabel(const TabInfo &tab) {
      const auto &e=tab.endpoint;
      const auto protocol=QStringList{"SFTP","SCP","WebDAV","S3","FTP","rclone"}.value(int(e.protocol));
      auto host=u8(e.host);
      if (host.contains(QRegularExpression("[/@?#\\s]"))) host=FscText::tr("Server");
      return QString("%1 · %2:%3 · #%4").arg(protocol,host).arg(e.port).arg(tab.sessionId);
    }
    bool eligible(int i) const {
      return FilePanel::s_dragSource && !FilePanel::s_dragSource->sessionList && i >= 0 && i < int(metadata.size()) && i != currentIndex() &&
             metadata[i].identity!=originIdentity && metadata[i].session >= 0 && metadata[i].sessionId && !metadata[i].lost &&
             FilePanel::s_dragSource->dragCurrent() && !gTransferRunning.load() &&
             folder(i).startsWith('/') && folder(i)==QDir::cleanPath(folder(i)) &&
             !folder(i).contains("://") && !folder(i).contains(QRegularExpression("[\\r\\n]"));
    }
    void dragEnterEvent(QDragEnterEvent * event) override {
      clearHint();
      if (FilePanel::s_dragSource && event->possibleActions().testFlag(Qt::CopyAction)) { event->setDropAction(Qt::CopyAction); event->accept(); }
    }
    void dragMoveEvent(QDragMoveEvent * event) override {
      const auto point=event->position().toPoint();
      int i=tabAt(point);
      if (!eligible(i) || !event->possibleActions().testFlag(Qt::CopyAction)) {
        clearHint();event->ignore();return;
      }
      const auto &tab=metadata[i];
      const auto path=folder(i);
      if (!hovered.matches(tab,path)) {
        const auto epoch=++hoverEpoch;
        hovered={tab.sessionId,tab.identity,path};
        if (activateDrop && QSettings().value("drag/openTabs",true).toBool()) {
          QTimer::singleShot(700,Qt::PreciseTimer,this,[this,epoch,i] {
            if (epoch!=hoverEpoch || !eligible(i) || !hovered.matches(metadata[i],folder(i))) return;
            const auto target=hovered;
            clearHint();
            activateDrop(target);
          });
        }
      }
      const auto text=FscText::tr("Copy")+" → "+endpointLabel(tab)+"\n"+path;
      QToolTip::showText(mapToGlobal(point),Qt::convertFromPlainText(text),this,tabRect(i),30000);
      event->setDropAction(Qt::CopyAction);
      event->accept();
    }
    void dragLeaveEvent(QDragLeaveEvent *event) override {clearHint();event->accept();}
    void dropEvent(QDropEvent * event) override {
      const auto expected=hovered;
      clearHint();
      const auto i = tabAt(event->position().toPoint());
      if (!eligible(i) || !dropFiles || !event->possibleActions().testFlag(Qt::CopyAction) || !expected.matches(metadata[i],folder(i))) { event->ignore(); return; }
      auto * panel = FilePanel::s_dragSource;
      event->setDropAction(Qt::CopyAction);
      event->accept();
      dropFiles(expected,panel,panel->dragItems());
    }
    int pinnedCount() const {
      return int(std::count_if(metadata.begin(), metadata.end(), [](const TabInfo & t) { return t.pinned; }));
    }
    void togglePin(int i) {
      if (gTransferRunning.load() || i < 0 || i >= count()) return;
      const int boundary = pinnedCount();
      const bool pin = !metadata[i].pinned;
      metadata[i].pinned = pin;
      refreshMarker(i);
      moveTab(i, pin ? boundary : boundary - 1);
    }
    void refreshMarker(int i) {
      const bool pin=metadata[i].pinned;
      const auto side = style()->styleHint(QStyle::SH_TabBar_CloseButtonPosition) == QTabBar::LeftSide
                      ? QTabBar::RightSide : QTabBar::LeftSide;
      auto *previous=tabButton(i,side);
      const bool marked=production::marked(metadata[i].siteId);
      const auto key=marked ? (pin?"productionPinned":"productionLabel") : (pin?"pinLabel":"");
      if (previous ? previous->objectName()==key : !*key) return;
      if (previous) previous->deleteLater();
      if (marked) {
        auto *label=new QLabel((pin?QStringLiteral("📌 "):QString())+FscText::tr("Production"),this);
        label->setObjectName(key);
        label->setAttribute(Qt::WA_TransparentForMouseEvents);
        label->adjustSize();
        setTabButton(i,side,label);
      } else if (pin) {
        auto * marker = new QLabel(this);
        marker->setObjectName(key);
        marker->setAttribute(Qt::WA_TransparentForMouseEvents);
        marker->setAccessibleName(FscText::tr("Pinned"));
        marker->setFixedSize(14, 16);
        QPixmap image(28, 32);
        image.setDevicePixelRatio(2);
        image.fill(Qt::transparent);
        QPainter p(&image);
        p.setRenderHint(QPainter::Antialiasing);
        p.setBrush(QColor("#e69925"));
        p.setPen(QPen(palette().windowText(), 1));
        p.drawPolygon(QPolygonF{{3,2},{11,2},{10,4},{10,8},{13,10},{1,10},{4,8},{4,4}});
        p.drawLine(7,10,7,15);
        p.end();
        marker->setPixmap(image);
        setTabButton(i, side, marker);
      } else {
        setTabButton(i, side, nullptr);
      }
    }
    void refreshIcon(int index) {
      const auto & t = metadata.at(index);
      if (t.session >= 0) setTabIcon(index, tabColor::icon(t.symbol, t.color, t.lost));
    }
    void paintEvent(QPaintEvent * event) override {
      QTabBar::paintEvent(event);
      QPainter paint(this);
      for (int i = 0; i < count() && i < int(metadata.size()); ++i) {
        if (eligible(i)) {
          paint.setPen(QPen(palette().highlight().color(), 2));
          paint.drawRoundedRect(tabRect(i).adjusted(2,2,-2,-2), 4, 4);
        }
        if (metadata[i].retry.paused || metadata[i].directoryChanged) {
          paint.setPen(Qt::NoPen);
          paint.setBrush(QColor("#C65700"));
          const auto dot=tabRect(i).bottomLeft()+QPoint(8,-8);
          paint.drawEllipse(dot,6,6);
          paint.setPen(Qt::white);
          paint.drawText(QRect(dot-QPoint(6,7),QSize(12,14)),Qt::AlignCenter,"!");
        }
        if (metadata[i].color.isEmpty()) continue;
        auto strip = tabRect(i).adjusted(5, 1, -5, 0);
        strip.setHeight(4);
        paint.fillRect(strip, QColor("#696969"));
        paint.fillRect(strip.adjusted(0, 0, 0, -1), QColor(metadata[i].color));
      }
    }
    void mousePressEvent(QMouseEvent * event) override {
      if (event->button() == Qt::LeftButton && gTransferRunning.load() && !queueNavigation) { event->accept(); return; }
      QTabBar::mousePressEvent(event);
    }
    void mouseMoveEvent(QMouseEvent * event) override {
      if (gTransferRunning.load()) return;
      if (event->buttons() & Qt::LeftButton) {
        const int target = tabAt(event->pos());
        if (target < 0 || currentIndex() < 0 || metadata[target].pinned != metadata[currentIndex()].pinned) return;
      }
      QTabBar::mouseMoveEvent(event);
    }
  };
  auto * tabBar = new SessionTabs;
#ifdef Q_OS_MACOS
  auto updateWindowTitle = [tabBar, &window] {
    const int index = tabBar->currentIndex();
    const auto name = index < 0 ? QString() : tabBar->tabText(index);
    window.setWindowTitle(name.isEmpty() ? QStringLiteral("FreeSCP") : name + QStringLiteral(" — FreeSCP"));
  };
  QObject::connect(tabBar, &QTabBar::currentChanged, &window, updateWindowTitle);
#endif
  auto setTabTitle = [&](int index, const QString &name) {
    tabBar->setTabText(index, name);
#ifdef Q_OS_MACOS
    if (index == tabBar->currentIndex()) updateWindowTitle();
#endif
  };
  tabBar->setAccessibleName(FscText::tr("Session tabs"));
  tabBar->setFocusPolicy(Qt::StrongFocus);
  tabBar->setMovable(true);
  tabBar->setAcceptDrops(true);

  // Only the presentation order changes. A local tab has no engine session.
  auto & tabSessions = tabBar->metadata;
  QHash<quint64, transfer::Job> records;
  bool queueUnavailable=false;
  auto siteStatus = [&] {
    struct Count { int connected = 0, total = 0; };
    QMap<QString, Count> counts;
    for (const auto & tab : tabSessions) {
      if (tab.session < 0 || tab.siteId.isEmpty()) continue;
      auto & count = counts[tab.siteId];
      ++count.total;
      if (!tab.lost && engine::connectedSession(tab.session)) ++count.connected;
    }
    QMap<QString, QString> descriptions;
    for (auto it = counts.cbegin(); it != counts.cend(); ++it) {
      const auto & c = it.value();
      descriptions[it.key()] = c.total == 1 ? (c.connected ? "Connected" : "Disconnected")
          : QString("%1 of %2 connected").arg(c.connected).arg(c.total);
    }
    for (const auto &job:records)
      if (!job.site.isEmpty() && !descriptions.contains(job.site)) descriptions.insert(job.site,FscText::tr("In queue"));
    if (queueUnavailable) descriptions.insert("*",QString());
    return descriptions;
  };
  auto rememberTab = [&](int i) {
    const auto & tab = tabSessions.at(i);
    if (tab.session>=0) rememberSiteFolders(tab.siteId,tab.localHistory->lastListed,tab.otherHistory->lastListed);
  };
  tabBar->setTabsClosable(true);
  tabBar->setExpanding(false);
  tabBar->setDrawBase(false);
  tabBar->setDocumentMode(true);          // left-aligns tabs (macOS centers them otherwise)

  auto * tabRow = new QWidget;
  auto * tabRowLay = new QHBoxLayout(tabRow);
  tabRowLay->setContentsMargins(0, 0, 0, 0); tabRowLay->setSpacing(0);
  auto * newTabBtn = new QToolButton; newTabBtn->setText(FscText::tr("New Tab")); newTabBtn->setIcon(appIcon("newtab"));
  newTabBtn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); newTabBtn->setIconSize(iconsizes::tools());
  newTabBtn->setToolTip(FscText::tr("New session (Ctrl+N)")); newTabBtn->setFocusPolicy(Qt::TabFocus);
  newTabBtn->setAutoRaise(true);
  tabRow->setStyleSheet(kFlatButtons);
  tabRowLay->addWidget(tabBar); tabRowLay->addWidget(newTabBtn); tabRowLay->addStretch(1);   // tabs + "+" to the left
  tabRow->hide();
  centralLay->addWidget(tabRow);
  centralLay->addWidget(splitter, 1);

  // Bottom function-key bar (the iconic WinSCP/Norton-Commander row).
  auto * fkeys = new iconsizes::FunctionBar;
  fkeys->setObjectName("fkeys");
  fkeys->setStyleSheet(QString("QWidget#fkeys { border-top:1px solid palette(mid); } ") + kFlatButtons);
  central->setLayout(centralLay);
  centralLay->addWidget(fkeys);
  window.setCentralWidget(central);

  FilePanel * active = left;
  auto *explorer=new QAction(FscText::tr("Explorer mode"),&window);
  explorer->setCheckable(true);
  auto *otherSide=new QAction(FscText::tr("Show other side"),&window);
  otherSide->setEnabled(false);
  QByteArray commanderLayout;
  bool previousSync=false;
  QList<QAction*> bothPanels{actTree,actSync,tbSyncDirs,tbCompare};
  auto showSide=[&](FilePanel *side) {
    if (!explorer->isChecked()) return;
    auto *other=side==left ? right : left;
    side->show();
    other->hide();
    side->setExplorerTree(true);
    otherSide->setText(side==left ? FscText::tr("Show right side") : FscText::tr("Show left side"));
  };

  // Main status bar, like WinSCP's: messages on the left; on the right a lock when the session is
  // encrypted, the protocol and the time the session has been open.
  auto * sbLock = new QLabel; auto * sbProto = new QLabel; auto * sbTime = new QLabel;
  sbLock->setFixedSize(18, 16); sbProto->setMinimumWidth(52); sbTime->setMinimumWidth(52);
  sbProto->setAlignment(Qt::AlignCenter); sbTime->setAlignment(Qt::AlignCenter);
  for (QLabel * l : { sbLock, sbProto, sbTime }) window.statusBar()->addPermanentWidget(l);
  static QString sessProtocol; static bool sessEncrypted = false; static qint64 sessLoginWall = 0;
  auto wallNow = [] { const QDateTime n = QDateTime::currentDateTime(); return n.toSecsSinceEpoch() + n.offsetFromUtc(); };
  auto showSessionStatus = [&] {
    const bool on = !sessProtocol.isEmpty();
    sbLock->setPixmap(on ? appIcon(sessEncrypted ? "lock" : "unlock").pixmap(16, 16) : QPixmap());
    sbLock->setToolTip(!on ? QString() : sessEncrypted ? FscText::tr("The connection is encrypted") : FscText::tr("The connection is NOT encrypted"));
    sbProto->setText(sessProtocol);
    sbTime->setText(on ? u8(panellogic::elapsedText(wallNow() - sessLoginWall)) : QString());
  };
  // Ask the engine about the active session (not while a transfer holds it).
  auto readSessionStatus = [&] {
    if (gTransferRunning.load() && !queueNavigation) return;
    if (!right->isRemote() || !engine::remoteConnected()) { sessProtocol.clear(); sessEncrypted = false; sessLoginWall = 0; }
    else
    {
      const engine::SessionInformation in = engine::sessionInformation();
      sessProtocol = u8(in.protocol); sessEncrypted = in.encrypted;
      sessLoginWall = panellogic::wallSecondsSince1970(in.loginSecs);
    }
    showSessionStatus();
  };
  auto * sessTimer = new QTimer(&window);
  QObject::connect(sessTimer, &QTimer::timeout, [&] { if (!sessProtocol.isEmpty() && !engine::insideEngine()) showSessionStatus(); });
  sessTimer->start(1000);

  auto updateStatuses = [&] { left->updateStatus(); right->updateStatus(); };
  // What each panel's transfer button does, and whether links can be created there.
  std::function<void()> updateBookmarks;
  auto refreshPanelRoles = [&] {
    if (updateBookmarks) updateBookmarks();
    for (FilePanel * p : { left, right })
    {
      FilePanel * other = (p == left) ? right : left;
      if (!p->isRemote()) p->setTransferCaption(other->isRemote() ? FscText::tr("Upload") : FscText::tr("Copy"), other->isRemote() ? "upload" : "copy");
      p->setLinkEnabled(!p->isRemote() || (!gTransferRunning.load() && (engine::remoteCapable(engine::Capability::SymbolicLink) || engine::remoteCapable(engine::Capability::HardLink))));
    }
  };
  left->onStatusChanged = updateStatuses;
  right->onStatusChanged = updateStatuses;
  left->onActivated = [&] { active = left; showSide(active); left->setActive(true); right->setActive(false); updateStatuses(); };
  right->onActivated = [&] { active = right; showSide(active); right->setActive(true); left->setActive(false); updateStatuses(); };
  static QString remoteHome = "/";
  static QString connHost, connUser; static int connPort = 22; static bool connSsh = false;  // for Open Terminal
  left->onHome  = [&] { left->navigate(u8(engine::homeDir())); };
  right->onHome = [&] { right->navigate(right->isRemote() ? remoteHome : u8(engine::homeDir())); };
  // Synchronized browsing: entering/leaving a dir in one panel mirrors to the other.
  auto *syncBanner=new SyncBrowse(left,right,actSync,central);
  centralLay->insertWidget(1,syncBanner);
  QObject::connect(tabBar,&QTabBar::currentChanged,syncBanner,[syncBanner]{syncBanner->reset();});
  QObject::connect(actTree, &QAction::toggled, [&](bool v){ left->setTreeVisible(v); right->setTreeVisible(v); });
  QObject::connect(otherSide,&QAction::triggered,&window,[&] {
    auto *side=active==left ? right : left;
    side->onActivated();
    side->view()->setFocus();
  });
  QObject::connect(explorer,&QAction::toggled,&window,[&](bool enabled) {
    if (enabled) {
      commanderLayout=splitter->saveState();
      previousSync=actSync->isChecked();
      actSync->setChecked(false);
      showSide(active);
    } else {
      for (auto *pane : {left,right}) {
        pane->setExplorerTree(false);
        pane->show();
      }
      splitter->restoreState(commanderLayout);
      actSync->setChecked(previousSync);
    }
    for (auto *action : bothPanels) action->setEnabled(!enabled);
    otherSide->setEnabled(enabled);
    active->view()->setFocus();
    QSettings().setValue("win/explorer",enabled);
  });
  left->otherPane=right;
  right->otherPane=left;
  left->onSwitchPanel  = [&] { if (!explorer->isChecked()) right->view()->setFocus(); };
  right->onSwitchPanel = [&] { if (!explorer->isChecked()) left->view()->setFocus(); };

  // Session log dock (see what the engine does — invaluable for testing).
  auto * logDock = new QDockWidget(FscText::tr("Session log"), &window);
  auto * logView = new QPlainTextEdit; logView->setReadOnly(true);
  logView->setMaximumBlockCount(2000);
  logDock->setWidget(logView);
  window.addDockWidget(Qt::BottomDockWidgetArea, logDock);
  logDock->hide();
  auto log = [&](const QString & s) {
    if (!sessionLogs::writer().level()) return;
    QString category;
    for (auto tag:{"Connecting","Connected","Disconnected","Connection cancelled","Reconnected",
                   "Reconnect FAILED:","FAILED:","Error listing directory","The connection to the server was lost",
                   "Opened terminal","Editing","[keep up to date]"})
      if (s.startsWith(tag)) { category=tag; break; }
    if (category.isEmpty()) category=FscText::tr("Session event");
    logView->appendPlainText(category);
    engine::logLine("[ui] "+s8(category));
  };
  QTimer logCheck;
  bool logWarningShown=false;
  QObject::connect(&logCheck,&QTimer::timeout,&window,[&] {
    const auto failed=sessionLogs::writer().error();
    if (failed && !logWarningShown) window.statusBar()->showMessage(sessionLogs::warning(),30000);
    logWarningShown=failed;
  });
  logCheck.start(2000);

  // The GUI receives absolute progress samples from transfer workers.
  auto * queueDock = new QDockWidget(FscText::tr("Transfer queue"), &window);
  auto * queueWidget = new QWidget;
  auto * queueLay = new QVBoxLayout(queueWidget);
  queueLay->setContentsMargins(0, 0, 0, 0); queueLay->setSpacing(2);
  auto * queueBtns = new QHBoxLayout; queueBtns->setContentsMargins(3, 2, 3, 0);
  auto * btnCancel = new QPushButton(FscText::tr("Cancel active")); btnCancel->setEnabled(false);
  transfer::VerifiedMove moves;
  transfer::History history;
  auto * btnHistory = new QPushButton(FscText::tr("History…"));
  queueBtns->addWidget(btnHistory);
  transfer::Statistics traffic;
  QElapsedTimer trafficClock;
  trafficClock.start();
  auto tickSecond=[&]{return trafficClock.elapsed()/1000;};
  auto *trafficTimer=new QTimer(&window);
  QObject::connect(trafficTimer,&QTimer::timeout,&window,[&]{traffic.tick(tickSecond());});
  trafficTimer->start(1000);
  auto *statsButton=new QPushButton(FscText::tr("Transfer statistics"));
  statsButton->setObjectName("transferStatistics");
  queueBtns->addWidget(statsButton);
  QObject::connect(statsButton,&QPushButton::clicked,&window,[&]{transfer::showStats(&window,traffic,trafficClock);});
  QObject::connect(btnHistory, &QPushButton::clicked, &window, [&] { history.show(&window); });
  auto * btnClear = new QPushButton(FscText::tr("Clear finished"));
  queueBtns->addWidget(btnCancel); queueBtns->addWidget(btnClear); queueBtns->addStretch(1);
  auto * copyPaths = new QPushButton(FscText::tr("Copy paths"));
  auto * summary = new QLabel;
  summary->setObjectName("queueSummary");
  queueBtns->insertWidget(2, copyPaths);
  queueBtns->addWidget(handbook::button(queueWidget,"queue"));
  queueBtns->addWidget(summary);
  auto * queueView = new transfer::QueueView;
  queueView->setAccessibleName(FscText::tr("Transfer queue"));
  queueView->setTabKeyNavigation(false);
  queueView->setObjectName("transferQueue");
  queueView->setSelectionBehavior(QAbstractItemView::SelectRows);
  queueView->setSelectionMode(QAbstractItemView::ExtendedSelection);
  queueView->setContextMenuPolicy(Qt::CustomContextMenu);
  auto * queueModel = new transfer::QueueModel(0, 11, &window);
  queueModel->setHorizontalHeaderLabels({ FscText::tr("Operation"), FscText::tr("File"), FscText::tr("Size"), FscText::tr("Progress"), FscText::tr("Speed"), FscText::tr("Time left"), FscText::tr("Status"), FscText::tr("Source"), FscText::tr("Destination"), FscText::tr("Connection"), FscText::tr("Priority") });
  queueModel->setSortRole(Qt::UserRole + 2);
  queueView->setModel(queueModel);
  for (int column : {0,6,10}) queueView->setItemDelegateForColumn(column,new transfer::QueueLabel(queueView));
  queueView->verticalHeader()->setVisible(false);
  auto refreshStyles = [&] {
    auto table = [](QTableView *view, const editorfont::Style &style, int minimum) {
      style.apply(view);
      view->verticalHeader()->setDefaultSectionSize(qMax(minimum,view->fontMetrics().height()+4));
    };
    const editorfont::Style lists("lists",denseFont(QApplication::font()));
    const auto tools=iconsizes::tools();
    mainTools->resizeIcons(tools);
    newTabBtn->setIconSize(tools);
    fkeys->refresh();
    for (auto *panel : {left,right}) {
      table(panel->view(),lists,18);
      panel->updateIconSizes(tools,iconsizes::lists());
    }
    table(queueView,editorfont::Style("queue",QApplication::font()),20);
    editorfont::Style("log",QApplication::font()).apply(logView);
    for (auto *widget : QApplication::topLevelWidgets())
      if (auto *editor=dynamic_cast<EditorWindow*>(widget)) editor->applyStyle();
  };
  refreshStyles();
  queueView->setShowGrid(false);
  queueView->setAlternatingRowColors(true);
  queueView->setEditTriggers(QAbstractItemView::NoEditTriggers);
  queueView->horizontalHeader()->setStretchLastSection(true);
  queueView->setColumnWidth(1, 150);
  for (int c : {7, 8, 9}) {
    queueView->horizontalHeader()->moveSection(queueView->horizontalHeader()->visualIndex(c), c - 5);
    queueView->setColumnWidth(c, 150);
  }
  queueView->horizontalHeader()->moveSection(10, 1);
  copyPaths->setEnabled(false);
  btnClear->setEnabled(false);
  QObject::connect(queueView->selectionModel(), &QItemSelectionModel::selectionChanged, &window, [=] {
    copyPaths->setEnabled(queueView->selectionModel()->hasSelection());
  });
  QObject::connect(copyPaths, &QPushButton::clicked, &window, [=] {
    QStringList paths;
    for (const auto & index : queueView->selectionModel()->selectedRows())
      paths << queueModel->item(index.row(), 7)->text() + " → " + queueModel->item(index.row(), 8)->text();
    if (!paths.isEmpty()) QApplication::clipboard()->setText(paths.join("\n"));
  });
  queueLay->addLayout(queueBtns); queueLay->addWidget(queueView);
  queueDock->setWidget(queueWidget);
  window.addDockWidget(Qt::BottomDockWidgetArea, queueDock);
  queueDock->hide();
  auto openSyncRun=[w=QPointer<QMainWindow>(&window)](QString id) {
    if (!w || !syncLog::ids().contains(id)) return;
    if (w->isMinimized()) w->showNormal();
    w->show();
    w->raise();
    w->activateWindow();
    syncLog::show(QApplication::activeModalWidget()?QApplication::activeModalWidget():w.data(),id);
  };
#ifdef Q_OS_LINUX
  syncAlerts::Desktop desktop;
  desktop.open=openSyncRun;
#endif
  eventSounds::Player sounds;
  syncLog::finished=[&](QString id) {
    if (webhooks::routed(id)) return;
    const auto run=syncLog::read(id);
    const auto a=syncAlerts::summarize(run);
    if (a.key=="error") sounds.signal(eventSounds::Failure);
    else if (a.key=="success") sounds.signal(run["source"].toInt()==syncLog::Watch?eventSounds::Change:eventSounds::Success);
    if (!a.enabled()) return;
    window.statusBar()->showMessage(a.title+" — "+a.body,15000);
    if (app.applicationState()==Qt::ApplicationActive) return;
#ifdef Q_OS_MACOS
    notices::postSync(id,a.title,a.body);
#elif defined(Q_OS_LINUX)
    desktop.post(id,a);
#endif
  };
  auto resetAlerts=qScopeGuard([]{syncLog::finished={};});
  notices::Batches noticesByJob;
#ifdef Q_OS_MACOS
  auto revealQueue = [w = QPointer<QMainWindow>(&window), queueDock] {
    if (!w) return;
    if (w->isMinimized()) w->showNormal();
    w->show();
    queueDock->show();
    queueDock->raise();
    w->raise();
    w->activateWindow();
  };
  if (!portable::active()) notices::install(revealQueue,openSyncRun);
  bool notifySuccess = QSettings().value("notifications/success", false).toBool();
  bool notifyError = QSettings().value("notifications/error", false).toBool();
#endif
  auto reportResult = [&](quint64 id, const QString & status) {
    auto summary = noticesByJob.finish(id, status);
    if (summary && summary->send(false,true,true)) sounds.signal(summary->failed?eventSounds::Failure:eventSounds::Success);
#ifdef Q_OS_MACOS
    if (summary && summary->send(app.applicationState() == Qt::ApplicationActive, notifySuccess, notifyError))
      notices::post(*summary);
#else
    Q_UNUSED(summary);
#endif
  };

  auto fmtSpeed = [](qint64 cps) -> QString { return cps > 0 ? u8(engine::formatSize(cps)) + "/s" : QString(); };
  auto fmtEta = [](qint64 secs) -> QString {
    if (secs <= 0) return QString();
    return QString::asprintf("%lld:%02lld", (long long)(secs / 60), (long long)(secs % 60));
  };
  transfer::Totals totals;
  QSet<quint64> running;
  QSet<quint64> parked; // acknowledged pauses retain their path reservations, but not a slot
  bool queuePaused = false;
#ifdef Q_OS_MACOS
  bool showDock=QSettings().value("menu/dockProgress",true).toBool();
  bool dockAll=QSettings().value("menu/dockAll",false).toBool();
  auto refreshDock=[&] {
    int active=0;
    for (auto id:std::as_const(running)) if (!parked.contains(id)) ++active;
    dockProgress::display(showDock && !totals.empty(),dockAll ? totals.openCount() : active,totals.percent(),
                          queuePaused || (!active && !parked.isEmpty()));
  };
  macMenu::Status menuBarStatus;
  bool menuFailed=false;
#endif
  using Estimate=transfer::QueueEstimate;
  Estimate estimation;
  Estimate::Result remainingTime;
  QSet<quint64> confirming;
  auto *omitted=new QLabel;
  omitted->setObjectName("etaExclusions");
  omitted->hide();
  omitted->setWordWrap(true);
  queueLay->insertWidget(1,omitted);
  auto showTotals = [&] {
#ifdef Q_OS_MACOS
    menuBarStatus.update(totals,queuePaused,menuFailed);
    refreshDock();
#endif
    if (totals.empty()) {
      remainingTime={};
      summary->clear();
      omitted->hide();
      return;
    }
    QString remaining = u8(engine::formatSize(totals.remaining));
    if (totals.percent()>=0) remaining+=QString(" (%1%)").arg(totals.percent());
    if (totals.unknown) remaining += QString(" + %1 unknown").arg(totals.unknown);
    const auto seconds = remainingTime.seconds;
    summary->setText(FscText::tr("Remaining: %1   Speed: %2   Time left: %3")
        .arg(remaining, totals.rate ? fmtSpeed(totals.rate) : "0 B/s",
             seconds<=0 ? FscText::tr("Unknown") : fmtEta(seconds)));
  };
  showTotals();
  auto queueAdd = [&](const transfer::Job & job, qint64 size, bool folder) -> int {
    const auto op = job.operation;
    const auto file = QFileInfo(job.source).fileName();
    QString connection = "Local";
    QIcon symbol;
    const int current = tabBar->currentIndex();
    if (job.download || job.upload) {
      if (job.restored) {
        connection = workspace::profileName(job.site);
        if (connection.isEmpty()) connection = "Assign connection";
      } else connection = FscText::tr("Session %1").arg(job.session);
      if (!job.restored && current >= 0 && current < int(tabSessions.size())) {
        const auto name = workspace::profileName(tabSessions[current].siteId);
        if (!name.isEmpty()) {
          connection = name + " · " + connection;
          symbol = tabColor::profileIcon(name);
        }
      }
    }
    if (job.relay.to) connection = job.relay.connections;
    QList<QStandardItem *> row;
    row << new QStandardItem(op) << new QStandardItem(appIcon(folder ? "folder" : "file"), file)
        << new QStandardItem(size >= 0 ? u8(engine::formatSize(size)) : QString("unknown"))
        << new QStandardItem(size < 0 ? "unknown" : "0%") << new QStandardItem() << new QStandardItem("unknown")
        << new QStandardItem("queued")
        << new QStandardItem((job.download ? "Remote: " : "Local: ") + job.source)
        << new QStandardItem(job.relay.to ? "Remote: " + job.relay.destination : (job.upload ? "Remote: " : "Local: ") + job.destination)
        << new QStandardItem(symbol, connection) << new QStandardItem("Normal");
    for (int c : {1, 7, 8, 9}) row[c]->setToolTip(Qt::convertFromPlainText(row[c]->text()));
    totals.add(job.id, size);
    queueModel->appendRow(row);
    return queueModel->rowCount() - 1;
  };
  auto queueCell = [&](int r, int c, const QString & v) { if (r >= 0 && r < queueModel->rowCount()) queueModel->item(r, c)->setText(v); };
  auto queueStatus = [&](int r, const QString & s) { queueCell(r, 6, s); };

  using Jobs = std::deque<transfer::Job>;
  QHash<quint64, QPersistentModelIndex> jobRows;
  QList<quint64> pendingTransfers;
  const QStringList priorities{FscText::tr("High"), FscText::tr("Normal"), FscText::tr("Low")};
  QSet<int> serialFtp; // Do not repeat a rejected extra login for this session.
  QMultiMap<int, int> availableHandles; // immutable session id -> idle worker handle
  bool poolOpen = false;
  transfer::QueueStore store;
  std::function<qint64()> startClock=[] {return QDateTime::currentSecsSinceEpoch();};
  bool schedulePaused=false;
  auto redistribute = [&] { bandwidth.distribute(records, running, parked); };
  auto *rateSummary=new QLabel;
  rateSummary->setTextFormat(Qt::PlainText);
  rateSummary->setWordWrap(true);
  queueLay->insertWidget(1,rateSummary);
  std::function<QDateTime()> rateNow=[] {return QDateTime::currentDateTime();};
  auto refreshRates=[&](bool force){
    if (!bandwidth.schedule.update(rateNow(),force)) return;
    rateSummary->setText(bandwidth.schedule.summary());
    rateSummary->setVisible(!rateSummary->text().isEmpty());
    redistribute();
  };
  auto *rateTimer=new QTimer(&window);
  QObject::connect(rateTimer,&QTimer::timeout,&window,[&]{refreshRates(false);});
  rateTimer->start(2000);
  refreshRates(true);
  QSet<quint64> suspending;
  bool savingExit = false;
  auto persistQueue = [&](bool verify) {
    redistribute();
    QJsonArray rows;
    for (int r = 0; r < queueModel->rowCount(); ++r) {
      const auto id = queueModel->item(r, 0)->data().toULongLong();
      if (!running.contains(id) && !pendingTransfers.contains(id)) continue;
      auto j = records.value(id);
      if (j.cancelled->load() && !suspending.contains(id)) continue;
      if (j.editor || j.promised || j.relay.to) {
        if (verify) return false;
        continue;
      }
      j.interrupted |= running.contains(id);
      if (j.startAt) j.scheduledHold=schedulePaused;
      rows.append(transfer::encode(j));
    }
    return store.save(rows, verify);
  };
  auto saveQueue = [&] {
    if (!savingExit && !persistQueue(false)) window.statusBar()->showMessage(FscText::tr("Could not save pending transfers"));
  };
  auto displayOrder = [&] {
    // Reorder only waiting slots. Qt keeps persistent indexes and selection
    // attached to the corresponding records when sorting the model.
    QList<int> slotsInView;
    for (int row = 0; row < queueModel->rowCount(); ++row)
      queueModel->item(row, 0)->setData(row, Qt::UserRole + 2);
    for (const auto id : pendingTransfers) slotsInView << jobRows.value(id).row();
    std::sort(slotsInView.begin(), slotsInView.end());
    int i = 0;
    for (const auto id : pendingTransfers) {
      const int row = jobRows.value(id).row();
      queueModel->item(row, 0)->setData(slotsInView[i++], Qt::UserRole + 2);
      queueModel->item(row, 10)->setText(priorities.at(records.value(id).priority));
    }
    queueModel->sort(0);
    saveQueue();
  };
  auto sortPending = [&] {
    std::stable_sort(pendingTransfers.begin(), pendingTransfers.end(), [&](quint64 a, quint64 b) {
      return records[a].priority < records[b].priority;
    });
    displayOrder();
  };
  quint64 nextJob = 0;
  bool draining = false;

  // Cancel only the active workers. Independent pending work keeps its place.
  QObject::connect(btnCancel, &QPushButton::clicked, [&]{
    for (auto id : running) {
      records[id].cancelled->store(true);
      records[id].pause->set(false);
    }
    window.statusBar()->showMessage(FscText::tr("Cancelling\xE2\x80\xA6"));
  });
  QObject::connect(btnClear, &QPushButton::clicked, [&]{
    btnClear->setEnabled(false);
    // Retire consecutive finished jobs in one model notification. Persistent
    // indexes for the remaining jobs continue to refer to the same identities.
    int end=queueModel->rowCount();
    for (int r=end-1;r>=-1;--r) {
      const auto st=r<0?QString():queueModel->item(r,6)->text();
      if (st=="done" || st=="skipped" || st.startsWith("failed") ||
          st.startsWith("partial") || st.startsWith("cancelled")) {
        const auto id=queueModel->item(r,0)->data().toULongLong();
        records.remove(id);
        jobRows.remove(id);
      } else {
        if (end>r+1) queueModel->removeRows(r+1,end-r-1);
        end=r;
      }
    }
  });

  static engine::ConnectOptions connOpts;   // the active session's options (Open Terminal, copy URL)
  // Opens (or reopens) a session with the Connecting window up - WinSCP's Authenticate form: the
  // steps of the login, the time taken, Cancel. Test hooks: WINSCP_CONNECT_CANCEL_MS=<ms> presses
  // Cancel after that long; with WINSCP_DIALOG_SHOTS the window is saved as connecting.png when the
  // login ends.
  bool lanTimeout=false;
  auto connectShowing = [&](const engine::ConnectOptions & o, bool reopen, QWidget *parent=nullptr) -> engine::ConnectResult {
    ConnectWindow cw(parent?parent:&window, QString("%1@%2").arg(u8(o.user), u8(o.host)), [] { engine::cancelConnect(); });
    engine::setInformationCallback([&cw](const std::string & step) { cw.addStep(u8(step)); });
    gConnectWindow = &cw;
    cw.show();
    const int cancelMs = qEnvironmentVariableIntValue("WINSCP_CONNECT_CANCEL_MS");
    if (cancelMs > 0) QTimer::singleShot(cancelMs, &cw, [&cw] { cw.cancel(); });
    QApplication::processEvents();
    lanTimeout=false;
    engine::ConnectResult r;
    if (cw.cancelled()) r.cancelled=true;
    else r=reopen?engine::reconnect():engine::connect(o);
#ifdef Q_OS_MACOS
    if (!reopen && !r.ok && !r.cancelled && lanAccess::candidate(u8(r.error),o.tunnel,o.proxyMethod)) {
      auto outcome=lanAccess::wait(u8(o.host),o.port,[&]{return cw.cancelled() || engine::credentialsLocked;},[&] {
        cw.addStep(FscText::tr("Waiting for local network access (up to 30 seconds)…"));
      });
      if (outcome==lanAccess::Result::Retry) r=engine::connect(o);
      if (outcome==lanAccess::Result::Cancelled) r.cancelled=true;
      lanTimeout=outcome==lanAccess::Result::Timeout;
      if (lanTimeout) {
        r.error+="\n"+s8(FscText::tr("Check System Settings → Privacy & Security → Local Network."));
      }
    }
#endif
    const QString shots = qEnvironmentVariable("WINSCP_DIALOG_SHOTS");
    if (!shots.isEmpty()) cw.grab().save(shots + "/connecting.png");
    gConnectWindow = nullptr;
    engine::setInformationCallback(nullptr);
    cw.hide();
    return r;
  };
  // A lost connection (dropped by the server or the network, a laptop that slept): WinSCP's error
  // with "Reconnect", which presses itself after a few seconds (Preferences > Endurance, "if it breaks
  // while idle") and is offered again while reconnecting fails (for "Keep reconnecting for", or
  // until OK). The session reopens in the same tab, back in the directory the panel was showing.
  connectivity::Monitor networkState;
  QSet<int> networkSessions;
  auto *networkHint=new QLabel(FscText::tr("Waiting for network"));
  networkHint->hide();
  window.statusBar()->addPermanentWidget(networkHint);
  static bool reconnecting = false;
  auto offerReconnect = [&](const QString & reason, const QString & dir = QString()) -> bool {
    if (networkState.waiting() || engine::credentialsLocked || reconnecting || gTransferRunning.load() || !engine::sessionLost()) return false;
    reconnecting = true;
    engine::acknowledgeLost();                 // offered once: the upkeep timer does not offer it again
    bool ok = false;
    QString why = !reason.isEmpty() ? reason : u8(engine::sessionLostReason());
    log("The connection to the server was lost." + (why.isEmpty() ? QString() : " " + why));
    QElapsedTimer since; since.start();
    const QString where = dir.isEmpty() ? right->path() : dir;   // dir: a tab's own directory
    for (;;)
    {
      QueryView q;
      q.title = "Error";
      q.mainInstruction = "The connection to the server was lost.";
      q.message = why;
      q.buttons = QStringList{ "Reconnect", "OK" };
      q.cancelIndex = 1;
      const bool keepTrying = (gReopenTimeoutMs == 0) || (since.elapsed() < gReopenTimeoutMs);
      const int visible=tabBar->currentIndex();
      const bool manual=visible>=0 && visible<int(tabSessions.size()) && tabSessions[visible].retry.paused;
      if (!manual && gReopenAutoIdleMs > 0 && keepTrying) { q.timeoutMs = gReopenAutoIdleMs; q.timeoutIndex = 0; }
      else q.defaultIndex = 1;   // no countdown: Enter leaves the session disconnected
      const int answer = askQuery(&window, q);   // -3: the countdown ran out = "Reconnect" pressed by itself
      if ((answer != 0) && !(answer == -3 && q.timeoutIndex == 0)) { window.statusBar()->showMessage(FscText::tr("Disconnected")); break; }
      window.statusBar()->showMessage(FscText::tr("Reconnecting\xE2\x80\xA6"));
      const engine::ConnectResult cr = connectShowing(connOpts, true);
      if (cr.ok)
      {
        log("Reconnected. Remote directory: " + u8(cr.currentDir));
        if (tabBar->currentIndex() >= 0) { tabSessions.at(tabBar->currentIndex()).retry={}; tabSessions.at(tabBar->currentIndex()).lost = false; tabBar->refreshIcon(tabBar->currentIndex()); tabBar->setTabToolTip(tabBar->currentIndex(), QString()); }
        readSessionStatus(); refreshPanelRoles();
        right->navigate(where.isEmpty() ? u8(cr.currentDir) : where);
        window.statusBar()->showMessage(FscText::tr("Reconnected"));
        ok = true;
        break;
      }
      log("Reconnect FAILED: " + u8(cr.error));
      if (cr.cancelled) { window.statusBar()->showMessage(FscText::tr("Disconnected")); break; }
      why = u8(cr.error);
    }
    reconnecting = false;
    return ok;
  };

  // The engine's upkeep of the sessions while the application is idle (WinSCP runs TTerminal::Idle
  // from its idle handler): keepalives, and noticing a connection that was closed meanwhile. A lost
  // active session gets the Reconnect error at once; a lost session in another tab is marked and
  // offered again when its tab is opened. WINSCP_IDLE_MS changes the period (tests).
  static bool tabSwitching = false;
  bool reopenInactive = QSettings().value("endurance/inactiveTabs", false).toBool();
  struct InactiveAttempt {
    int id;
    QString directory;
    std::atomic<bool> cancelled{false};
    bool attention = false;
    engine::ConnectResult result;
    std::shared_ptr<engine::PendingSession> pending;
  };
  std::shared_ptr<InactiveAttempt> attempt;
  std::future<void> opening;
  auto stopInactive = [&](int id) {
    if (attempt && attempt->id == id) attempt->cancelled = true;
  };
  auto * idleTimer = new QTimer(&window);
  QObject::connect(idleTimer, &QTimer::timeout, &window, [&] {
    if (networkState.waiting() || engine::insideEngine() || gTransferRunning.load() || reconnecting || QApplication::activeModalWidget() != nullptr) return;
    for (const engine::LostSession & l : engine::idle())
    {
      const auto found = std::find_if(tabSessions.begin(), tabSessions.end(),
        [&](const TabInfo & tab) { return tab.session == l.index; });
      if (found == tabSessions.end()) continue;
      const int index = int(found - tabSessions.begin());
      if (l.active && networkState.recent()) networkSessions.insert(found->sessionId);
      if (l.active && !networkSessions.contains(found->sessionId) && tabBar->currentIndex() == index) { QTimer::singleShot(0, &window, [&, l] { afterEngine(&window, [&, l] { offerReconnect(u8(l.reason)); }); }); continue; }
      if (index >= 0 && index < tabBar->count())
      {
        tabSessions.at(index).lost = true;
        if (auto scan=tabSessions.at(index).otherHistory->measurement) scan->cancel();
        tabSessions.at(index).retry = {};
        tabSessions.at(index).directoryChanged = false;
        tabBar->refreshIcon(index);
        tabBar->setTabToolTip(index, "The connection to the server was lost." + (l.reason.empty() ? QString() : "\n" + u8(l.reason)));
        log(QString("Session %1: the connection to the server was lost.").arg(tabBar->tabText(index)));
      }
    }
  });
  // A single private login can run at a time. Only this UI callback may
  // publish its result. Tab order and engine indices may change in flight.
  QObject::connect(idleTimer, &QTimer::timeout, &window, [&] {
    const auto blocked = [&](int id) {
      for (auto it=records.cbegin(); it!=records.cend(); ++it) {
        if (!pendingTransfers.contains(it.key()) && !running.contains(it.key())) continue;
        if (it->session==id || it->relay.from==id || it->relay.to==id) return true;
      }
      return false;
    };
    const auto automatic=[&](int id){
      auto active=tabBar->currentIndex();
      return active>=0 && active<int(tabSessions.size()) && tabSessions[active].sessionId==id ?
        networkSessions.contains(id) : reopenInactive;
    };
    if (attempt && (!automatic(attempt->id) || networkState.waiting() || engine::credentialsLocked ||
                    !gReopenAutoIdleMs || blocked(attempt->id)))
      attempt->cancelled = true;
    if (engine::insideEngine() || gTransferRunning.load() || reconnecting ||
        QApplication::activeModalWidget() || tabSwitching) return;
    auto pause = [&](int i, const QString &hint) {
      tabSessions[i].retry.paused=true;
      tabBar->setTabToolTip(i,hint);
      tabBar->update();
    };
    if (attempt && opening.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
      auto done=std::move(attempt);
      try { opening.get(); } catch (...) { done->attention=true; }
      for (int i=0; i<int(tabSessions.size()); ++i) {
        auto &tab=tabSessions[i];
        if (done->cancelled || !automatic(tab.sessionId) || !tab.lost ||
            tab.sessionId!=done->id || blocked(tab.sessionId)) continue;
        if (done->pending && engine::replaceLostSession(done->id,done->pending)) {
          tab.lost=false;
          networkSessions.remove(tab.sessionId);
          tab.retry={};
          auto paths=tabBar->tabData(i).toStringList();
          const auto actual=u8(done->result.currentDir);
          tab.directoryChanged=!done->directory.isEmpty() && done->directory!=actual;
          if (!paths.isEmpty()) { paths[0]=actual; tabBar->setTabData(i,paths); }
          if (i==tabBar->currentIndex() && right->isRemote()) {
            const auto id=tab.sessionId;
            QTimer::singleShot(0,&window,[&,id,actual]{
              if (!engine::insideEngine() && !gTransferRunning.load() && engine::activeSessionId()==id &&
                  !engine::credentialsLocked && !networkState.waiting()) right->navigate(actual);
            });
          }
          tabBar->setTabToolTip(i, tab.directoryChanged ?
              FscText::tr("Reconnected in %1. The previous folder is unavailable.").arg(actual) : QString());
          tabBar->refreshIcon(i);
          tabBar->update();
        } else if (done->attention || !transfer::transient(u8(done->result.error))) {
          pause(i,FscText::tr("Reconnect paused. Open this tab to verify the server or sign in."));
        } else {
          tab.retry.due=tab.retry.elapsed.elapsed()+gReopenAutoIdleMs;
          tabBar->setTabToolTip(i,FscText::tr("Connection lost. Waiting to retry."));
        }
      }
    }
    if (engine::credentialsLocked || networkState.waiting() || !gReopenAutoIdleMs) return;
    for (int i=0; i<int(tabSessions.size()); ++i) {
      auto &tab=tabSessions[i];
      if (!tab.lost || !tab.sessionId || tab.retry.paused || tab.retry.dismissed ||
          !automatic(tab.sessionId)) continue;
      if (blocked(tab.sessionId)) {
        tab.retry={}; // the queue owns recovery until it releases this session
        continue;
      }
      auto &plan=tab.retry;
      if (!plan.elapsed.isValid()) {
        plan.elapsed.start();
        plan.due=gReopenAutoIdleMs;
      }
      if (attempt && attempt->id==tab.sessionId) continue;
      if (gReopenTimeoutMs && plan.elapsed.elapsed()>=gReopenTimeoutMs) {
        pause(i,FscText::tr("Reconnect time limit reached. Open this tab to retry."));
        continue;
      }
      if (attempt || plan.elapsed.elapsed()<plan.due) continue;
      attempt=std::make_shared<InactiveAttempt>();
      attempt->id=tab.sessionId;
      attempt->directory=i==tabBar->currentIndex()?right->path():tabBar->tabData(i).toStringList().value(0);
      tabBar->setTabToolTip(i,FscText::tr("Reconnecting…"));
      opening=std::async(std::launch::async,[job=attempt] {
        job->pending=engine::reopenInactive(job->id,s8(job->directory),
            [&] { return job->cancelled.load(); },job->result,job->attention);
      });
    }
  });
  idleTimer->start(qEnvironmentVariableIsEmpty("WINSCP_IDLE_MS") ? 1000 : qMax(50, qEnvironmentVariableIntValue("WINSCP_IDLE_MS")));

  auto busy = [&]() -> bool {
    if (gTransferRunning.load()) { window.statusBar()->showMessage(FscText::tr("Transfer in progress\xE2\x80\xA6 please wait")); return true; }
    return false;
  };

  auto rowOf = [&](quint64 id) { return jobRows.value(id).row(); };
  QSet<int> backgroundSessions, companionSessions;
  bool pendingActivation = false;
  QTimer closeTimer;
  closeTimer.setSingleShot(true);
  auto scheduleCleanup = [&] {
    if (pendingActivation || !backgroundSessions.isEmpty()) closeTimer.start(0);
  };
  bool quitAfterQueue = false;
  quint64 failures = 0;
  auto * stay = new QPushButton(FscText::tr("Cancel scheduled quit"));
  queueBtns->insertWidget(0, stay);
  stay->hide();
  auto scheduleQuit = [&](bool enabled) {
    quitAfterQueue = enabled;
    stay->setVisible(enabled);
    if (enabled) queueDock->show();
  };
  QObject::connect(stay, &QPushButton::clicked, &window, [&] { scheduleQuit(false); });
  bool explicitQuit=false;
  auto doQuit = [&] {
    QScopedValueRollback<bool> quitGuard(explicitQuit,true);
#ifdef Q_OS_MACOS
    if (window.isHidden()) { window.show(); window.raise(); window.activateWindow(); }
#endif
    if (window.close()) app.quit();
  };
  updates::setQuitHandler(doQuit);
  QTimer checkQuit;
  checkQuit.setSingleShot(true);
  QObject::connect(&checkQuit, &QTimer::timeout, &window, [&] {
    if (!quitAfterQueue || !pendingTransfers.isEmpty() || !running.isEmpty()) return;
    if (gTransferRunning.load() || QApplication::activeModalWidget() || engine::insideEngine()) {
      checkQuit.start(250);
      return;
    }
    scheduleQuit(false);
    doQuit();
  });
  QHash<quint64, std::function<QString(QString)>> deliveries;
  QHash<QString,QByteArray> watchedVersion,watchedRemoteVersion;
  QHash<QString,bool> watchedCRLF;
  auto convertEditorText=[](const QString &path,bool outgoing,bool &crlf) {
    QFile input(path);
    if (!input.open(QIODevice::ReadOnly)) return false;
    auto bytes=input.readAll();
    if (input.error()!=QFileDevice::NoError || bytes.contains('\0')) return false;
    input.close();
    if (!outgoing) crlf=bytes.contains("\r\n");
    bytes.replace("\r\n","\n");
    if (outgoing && crlf) bytes.replace("\n","\r\n");
    if (!writeGuard::allow(false,path.toStdString())) return false;
    QSaveFile output(path);
    return output.open(QIODevice::WriteOnly) && output.write(bytes)==bytes.size() && output.commit();
  };
  struct EditorUpload {
    std::shared_ptr<QTemporaryDir> stage;
    QString path;
    QByteArray digest,remoteDigest;
  };
  QHash<quint64,EditorUpload> editUploads;
  QHash<quint64,std::shared_ptr<versions::Backup>> backups;
  QPointer<sshTerminal::Tabs> terminals;
  auto visibleSession = [&] {
    const int index = tabBar->currentIndex();
    return index >= 0 && index < int(tabSessions.size()) ? tabSessions[index].sessionId : 0;
  };
  auto productionSite=[&]() -> QString {
    const auto index=tabBar->currentIndex();
    if (index<0 || index>=int(tabSessions.size())) return {};
    const auto &tab=tabSessions[index];
    return tab.sessionId && production::marked(tab.siteId)?tab.siteId:QString();
  };
  auto updateProduction=[&] {
    for (int i=0;i<tabBar->count() && i<int(tabSessions.size());++i) tabBar->refreshMarker(i);
    const auto site=productionSite();
    auto *button=right->productionButton;
    button->setVisible(!site.isEmpty() && right->isRemote());
    if (site.isEmpty()) return;
    const auto id=visibleSession();
    const auto unlocked=production::permitted(site,id);
    button->setText(unlocked ? FscText::tr("Production · Writes enabled · Lock now") :
                               FscText::tr("Production · Read only · Allow writes…"));
    button->setToolTip(FscText::tr("Existing shells and external programs are outside this protection."));
  };
  auto *accessTimer=new QTimer(&window);
  QObject::connect(accessTimer,&QTimer::timeout,&window,updateProduction);
  accessTimer->start(1000);
  QObject::connect(tabBar,&QTabBar::currentChanged,&window,[&]{
    QTimer::singleShot(0,&window,updateProduction);
  });
  QObject::connect(right->productionButton,&QPushButton::clicked,&window,[&]{
    const auto site=productionSite();
    const auto id=visibleSession();
    if (!id || site.isEmpty()) return;
    if (production::permitted(site,id)) {
      production::revoke(id);
      updateProduction();
      return;
    }
    if (busy() || engine::credentialsLocked || !engine::remoteConnected() || id!=engine::activeSessionId()) return;
    const auto &e=tabSessions[tabBar->currentIndex()].endpoint;
    const auto generation=production::lockGeneration.load();
    const auto details=FscText::tr("Allow writes for 10 minutes?\nHost: %1\nUser: %2\nSession: %3")
        .arg(u8(e.host),u8(e.user),QString::number(id))+"\n"+
        FscText::tr("Existing shells and external programs are outside this protection.");
    QMessageBox ask(QMessageBox::Warning,FscText::tr("Production"),details,QMessageBox::Yes|QMessageBox::Cancel,&window);
    ask.setTextFormat(Qt::PlainText);
    ask.setDefaultButton(QMessageBox::Cancel);
    if (ask.exec()==QMessageBox::Yes && productionSite()==site && visibleSession()==id &&
        !engine::credentialsLocked && engine::remoteConnected() && engine::activeSessionId()==id &&
        generation==production::lockGeneration.load()) production::grant(site,id,10);
    updateProduction();
  });
  struct ProductionPrompt : QObject {
    std::function<bool()> active;
    bool eventFilter(QObject *object,QEvent *event) override {
      if (event->type()==QEvent::Show && qobject_cast<QMessageBox*>(object) && active()) {
        auto *box=static_cast<QMessageBox*>(object);
        const auto label=FscText::tr("Production");
        if (!box->text().startsWith(label)) box->setText(label+" · "+box->text());
        if (!box->windowTitle().startsWith(label)) box->setWindowTitle(label+" · "+box->windowTitle());
      }
      return false;
    }
  } productionPrompt;
  productionPrompt.active=[&]{return !productionSite().isEmpty();};
  qApp->installEventFilter(&productionPrompt);
  auto endpointKey=[](const Endpoint &e,const QString &site){
    const auto server=transfer::serverKey(e);
    if (server.isEmpty()) return QString();
    const auto hash=QCryptographicHash::hash(server.toUtf8()+'\0'+QByteArray::fromStdString(e.user),
                                             QCryptographicHash::Sha256);
    return QString::fromLatin1(site.toUtf8().toHex()+"/"+hash.toHex());
  };
  OperationHistory operations;
  QHash<quint64,QString> operationGroups;
  auto actionSite=[&](int id) {
    if (!id) return FscText::tr("Local");
    for (const auto &tab:tabSessions) if (tab.sessionId==id)
      return QString("%1:%2 · #%3").arg(u8(tab.endpoint.host)).arg(tab.endpoint.port).arg(id);
    return FscText::tr("Remote")+" #"+QString::number(id);
  };
  auto logAction=[&](FilePanel *pane,QString bundle,QString action,QString from,QString to,bool ok,quint64 token=0){
    operations.add(bundle,actionSite(pane->isRemote()?visibleSession():0),action,from,to,
                   ok?FscText::tr("Success"):FscText::tr("Failed"),ok?token:0);
  };
  auto *undoAction=new QAction(&window);
  FileUndo fileUndo(undoAction);
  fileUndo.report=[&](quint64 token,QString from,QString to,bool ok){
    operations.undoResult(token,from,to,ok);
#ifdef Q_OS_MACOS
    if (ok) for (auto *pane:{left,right}) {
      auto &scan=pane->history->analysis;
      if (!pane->isRemote() && storage::under(scan.root,to)) scan.invalidate(QFileInfo(to).path());
    }
#endif
  };
  auto beginUndo=[&](FilePanel *pane,QString title) {
    return fileUndo.begin(title,pane->markScope(),pane->isRemote()?pane->label():FscText::tr("Local"),
                          pane->isRemote()?visibleSession():0);
  };
  QHash<quint64,quint64> undoMoves;
  auto storageJob=[&](const transfer::Job &job,const QString &status) {
    if (status=="skipped") return;
    const bool done=status=="done";
    if (done && (job.move || job.relay.move)) {
      const int origin=job.relay.move?job.relay.from:(job.download?job.session:0);
      if (!origin) fileMarks::relocate("local",job.source,job.upload?QString():job.destination);
      else for (const auto &tab:tabSessions) if (tab.sessionId==origin) {
        fileMarks::relocate(endpointKey(tab.endpoint,tab.siteId),job.relay.move?job.relay.source:job.source);
        break;
      }
    }
    const auto bytes=done && job.settings.mode==0 && job.appendExpected.isEmpty() && !job.folder?job.size:qint64(-1);
    auto change=[&](int session,const QString &path,bool removal) {
      if (path.isEmpty()) return;
      QSet<storage::Scan*> scans;
      for (auto &tab:tabSessions) {
        if (!session) {
          scans.insert(&tab.localHistory->analysis);
          scans.insert(&tab.localHistory->browse);
        }
        if ((!session && tab.session<0) || (session && tab.sessionId==session))
        {
          scans.insert(&tab.otherHistory->analysis);
          scans.insert(&tab.otherHistory->browse);
        }
      }
      for (auto *pane:{left,right})
        if ((!session && !pane->isRemote()) || (session && pane->isRemote() &&
            (pane->spaceSession?pane->spaceSession:visibleSession())==session)) scans.insert(&pane->history->analysis);
      for (auto *scan:scans) if (scan && !scan->root.isEmpty()) scan->change(path,removal,done,bytes);
    };
    if (job.relay.to) {
      if (job.upload) change(job.relay.to,job.relay.destination,false);
      if (job.relay.move && done) change(job.relay.from,job.relay.source,true);
    } else {
      change(job.upload?job.session:0,job.destination,false);
      if (job.move) change(job.download?job.session:0,job.source,true);
    }
  };
  auto finishJob = [&](quint64 id, QString status) {
    estimation.reset(id);
    if (records[id].startAt) transfer::timed::forget(records[id]);
    const auto &measured=records.value(id);
    traffic.finish(id,status=="done"?measured.size:-1,transfer::transient(status),tickSecond());
    if (auto backup=backups.take(id); backup && status=="done") {
      const auto &completed=records[id];
      const int prior=engine::activeSession();
      const int owner=completed.upload ? engine::sessionIndex(completed.session) : -1;
      if (owner>=0 && owner!=prior) engine::switchSession(owner);
      backup->finish();
      if (owner>=0 && owner!=prior && prior>=0) engine::switchSession(prior);
    }
    if (editUploads.contains(id)) {
      const auto copy=editUploads.take(id);
      const auto path=records.value(id).source;
      if (status=="done") { watchedVersion[path]=copy.digest; watchedRemoteVersion[path]=copy.remoteDigest; }
      else if (editguard::preserve(&window,copy.path).isEmpty()) copy.stage->setAutoRemove(false);
    }
    if (auto deliver = deliveries.take(id)) status = deliver(status);
    const auto group=undoMoves.take(id);
    if (group && status=="done") fileUndo.add(group,records[id].source,records[id].destination);
    else if (!group && status=="done" && (records[id].move || records[id].relay.move))
      fileUndo.exclude(FscText::tr("Only verified moves to an unused path on the same filesystem are reversible."));
    storageJob(records[id],status);
    if (records[id].promised) records[id].staging.reset();
    const int row = rowOf(id);
    pendingTransfers.removeOne(id);
    parked.remove(id);
    running.remove(id);
    reportResult(id, status);
    scheduleCleanup();
    saveQueue();
    totals.remove(id);
    showTotals();
    btnClear->setEnabled(true);
    if (records[id].relay.to) {
      auto & job = records[id];
      job.staging.reset();
      job.source = job.relay.source;
      if (job.download) job.destination = job.relay.destination;
      job.operation = job.relay.move ? "Server move" : "Server copy";
    }
    if (row >= 0) {
      const auto job=records.value(id);
      const auto link=history.finish(job,queueModel->item(row,9)->text(),status);
      auto endpoint=job.relay.to?actionSite(job.relay.from)+" → "+actionSite(job.relay.to):
        job.upload?actionSite(0)+" → "+actionSite(job.session):job.download?
          actionSite(job.session)+" → "+actionSite(0):actionSite(0);
      operations.add(operationGroups.take(id),endpoint,job.move||job.relay.move?FscText::tr("Move"):FscText::tr("Copy"),
        job.source,job.deliveryTarget.isEmpty()?job.destination:job.deliveryTarget,
        status=="done"?FscText::tr("Success"):status=="skipped"?FscText::tr("Skipped"):
        status.startsWith("partial")?FscText::tr("Partial"):status.startsWith("failed")?FscText::tr("Failed"):
        FscText::tr("Cancelled"),status=="done"?group:0,link);
    }
    queueStatus(row, status);
    if (status.startsWith("failed") || status.startsWith("partial")) {
      ++failures;
      if (quitAfterQueue) {
        scheduleQuit(false);
        queueDock->show();
        queueView->selectRow(row);
      }
    }
    if (quitAfterQueue) checkQuit.start(0);
    if (row >= 0) queueModel->item(row, 6)->setToolTip(Qt::convertFromPlainText(status));
    if (status == "done" || status.startsWith("partial")) queueCell(row, 3, "100%");
    queueCell(row, 4, {});
    queueCell(row, 5, {});
  };
  auto preflight = [&](const transfer::Job & job) {
    if (job.folder && (job.settings.verifyContent || job.relay.settings.verifyContent))
      return QString("failed: ")+FscText::tr("Select individual files to verify contents.");
    if (job.relay.to && job.download) {
      if (!job.staging || !job.staging->isValid()) return QString("failed: no private staging directory");
      const QStorageInfo disk(job.staging->path());
      if (job.size > 0 && disk.isValid() && disk.bytesAvailable() < job.size)
        return QString("failed: insufficient local space");
    }
    if (!job.editor && (job.settings.excludeHidden || !job.settings.fileMask.empty())) {
      std::string maskError;
      if (!job.included(job.source, job.folder, job.size, job.modified, maskError))
        return maskError.empty() ? QString("skipped") : "failed: " + u8(maskError);
    }
    if (job.retries && (!job.restored || job.firstFailure)) {
      if (!gEndurance.reopenAuto || (gReopenTimeoutMs &&
          QDateTime::currentMSecsSinceEpoch() - job.firstFailure > gReopenTimeoutMs))
        return QString("failed: retry limit reached · ") + job.reason;
      if (job.session != engine::activeSessionId()) return QString("failed: original session unavailable");
      if (engine::sessionLost()) {
        const auto result = connectShowing(connOpts, true);
        if (result.cancelled) return QString("cancelled");
        if (!result.ok) return "failed: " + u8(result.error);
        int tab = -1;
        for (int i = 0; i < int(tabSessions.size()); ++i)
          if (tabSessions[i].session == engine::activeSession()) tab = i;
        if (tab >= 0) {
          tabSessions[tab].retry={};
          tabSessions[tab].lost = false;
          tabBar->refreshIcon(tab);
          tabBar->setTabToolTip(tab, {});
        }
      }
    }
    if (job.restored && (job.download || job.upload) &&
        (!job.session || job.session != engine::activeSessionId() || !engine::remoteConnected()))
      return QString("failed: original session unavailable");
    if (!job.reportOrigin.isEmpty() || job.startAt || job.restored || job.retries || job.pasted || (job.settings.namePolicy && !job.move && !job.folder && !job.editor && !job.relay.to && !job.promised)) {
      bool unchanged = false;
      const QFileInfo source(job.source);
      if (job.download) {
        std::string error;
        const auto entries = engine::listRemoteDir(s8(source.path()), &error, true);
        if (!error.empty()) return "failed: " + u8(error);
        for (const auto & e : entries)
          if (u8(e.name) == source.fileName() && !e.isLink &&
              ((job.folder && e.isDir) || (!job.folder && !e.isDir && e.size == job.size &&
               e.mtimeSecs == job.modified))) unchanged = true;
      } else if (job.folder) unchanged = source.isDir() && !source.isSymLink();
      else unchanged = source.isFile() && !source.isSymLink() && source.size() == job.size &&
                         source.lastModified().toMSecsSinceEpoch() == job.modified;
      if (!job.reportOrigin.isEmpty() && !job.download && job.sourceChange &&
          source.metadataChangeTime().toMSecsSinceEpoch()!=job.sourceChange) unchanged=false;
      if (!unchanged) return QString("failed: source missing or changed");
    }
    if (job.download || job.upload) {
      if (!job.session || job.session != engine::activeSessionId() || !engine::remoteConnected())
        return QString("failed: original session unavailable");
    } else {
      const QFileInfo src(job.source), dst(job.destination);
      const auto root = src.canonicalFilePath();
      const auto target = dst.dir().canonicalPath() + "/" + dst.fileName();
      if (src == dst || (!root.isEmpty() && (root == target || (src.isDir() && target.startsWith(root + "/")))))
        return QString("failed: invalid copy destination");
    }
    if (!job.download && !QFileInfo::exists(job.source)) return QString("failed: source unavailable");
    auto confirmRestored = [&](const QString & title, const QString & text) {
      QMessageBox box(QMessageBox::Question, title, text, QMessageBox::Yes | QMessageBox::No, &window);
      box.setTextFormat(Qt::PlainText);
      box.setDefaultButton(QMessageBox::No);
      return box.exec() == QMessageBox::Yes;
    };
    if (job.restored && (job.folder || job.move)) {
      if (!confirmRestored("Review restored transfer",
          "Verify both paths before copying. Folder contents may have changed. Existing files may be replaced. "
          "Restored moves keep the original.\n" + job.source + "\n" + job.destination)) return QString("skipped");
    }
    return QString();
  };

  // Reserve the connection before asking. A later login prompt must not
  // separate consent from the final comparison.
  std::function<QWidget*(const transfer::Job&)> dialogOwner=[&](const transfer::Job&){return &window;};
  auto checkOverwrite = [&](transfer::Job & job, bool & prompted, bool exclusive) {
    job.replaceLocal = false;
    auto *parentWindow=dialogOwner(job);
    using transfer::Decision;
    if (job.editor) {
      const auto path=job.source;
      if (!watchedVersion.contains(path) || job.session!=engine::activeSessionId())
        return QString("failed: editor session unavailable");
      auto temp=std::make_shared<QTemporaryDir>();
      const auto snapshot=temp->filePath(QFileInfo(path).fileName());
      if (!temp->isValid() || QFileInfo(path).isSymLink() || !QFileInfo(path).isFile() || !QFile::copy(path,snapshot))
        return QString("failed: cannot snapshot editor changes");
      const auto hash=editguard::version(snapshot,false);
      if (hash.size()!=64 || hash!=editguard::version(path,false)) return QString("failed: working copy changed");
      if (hash==watchedVersion.value(path)) return QString("skipped");
      prompted=true;
      const auto action=editguard::decide(parentWindow,job.destination,job.session,watchedRemoteVersion.value(path,watchedVersion.value(path)),job.editorExpected);
      if (action==editguard::Action::Copy) editguard::preserve(parentWindow,snapshot);
      if (action==editguard::Action::Reload && hash==editguard::version(path,false)) {
        engine::TransferSettings binary;
        binary.resume=2;
        std::string error;
        QTemporaryDir fresh;
        if (!fresh.isValid() || !engine::downloadFromRemote(s8(job.destination),s8(fresh.path()),&error,false,&binary))
          return QString("failed: reload unavailable");
        QFile input(fresh.filePath(QFileInfo(path).fileName()));
        if (!writeGuard::allow(false,path.toStdString())) return QString("failed: protected");
        QSaveFile output(path);
        if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) return QString("failed: reload");
        auto bytes=input.readAll();
        const auto remoteDigest=editguard::digest(bytes);
        const bool crlf=bytes.contains("\r\n");
        if (watchedCRLF.contains(path)) {
          if (bytes.contains('\0')) return QString("failed: binary data in text mode");
          bytes.replace("\r\n","\n");
        }
        if (input.error()!=QFileDevice::NoError || output.write(bytes)!=bytes.size() ||
            hash!=editguard::version(path,false) || !output.commit()) return QString("failed: reload");
        watchedVersion[path]=editguard::digest(bytes);
        watchedRemoteVersion[path]=remoteDigest;
        if (watchedCRLF.contains(path)) watchedCRLF[path]=crlf;
      }
      if (action!=editguard::Action::Write) return QString("skipped");
      if (job.cancelled->load() || job.pause->pending() || !records.contains(job.id)) return QString("cancelled");
      if (watchedCRLF.contains(path) && !convertEditorText(snapshot,true,watchedCRLF[path]))
        return QString("failed: text conversion refused");
      const auto remoteDigest=editguard::version(snapshot,false);
      if (remoteDigest.size()!=64) return QString("failed: cannot verify text conversion");
      editUploads.insert(job.id,EditorUpload{temp,snapshot,hash,remoteDigest});
      job.source=snapshot;
      return QString();
    }
    // Nested files have no per-file prefix check. Do not let the engine
    // append to an arbitrary pre-existing partial inside a directory.
    if (job.folder) job.settings.resume = 2;
    job.ftpOffset=job.verifiedOffset=0;
    job.settings.confirmedPlainPath.clear();
    const bool ask = job.confirm || job.retries || job.restored || job.manualRetry;
    bool changed = false, partialReviewed = false;
    for (;;) {
      std::string error;
      QSet<QString> names;
      const auto target = transfer::inspectPath(job.destination, job.upload, error, &names);
      if (!error.empty()) return "failed: " + u8(error);
      if (job.restored && target.partial && !partialReviewed && (job.upload || job.download)) {
        prompted = true;
        if (QMessageBox::question(parentWindow, FscText::tr("Partial transfer"),
            FscText::tr("Restart from the beginning and keep the unverified partial file?\n") + job.destination,
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return QString("skipped");
        partialReviewed = true;
        continue;
      }
      const bool partial = target.partial && !partialReviewed && !target.exists && (job.upload || job.download);
      if (!target.exists && !partial && job.reviewed && (job.reviewed->target.exists || job.reviewed->target.partial))
        return QString("failed: destination changed");
      job.approvedTarget=target;
      if (!target.exists && !partial) return changed ? QString("cancelled") : QString();
      const auto source = transfer::inspectPath(job.source, job.download, error);
      if (!error.empty()) return "failed: " + u8(error);
      if (!source.exists) return QString("failed: source unavailable");
      const auto shown = partial ? transfer::inspectPath(job.destination + ".filepart", job.upload, error) : target;
      if (!error.empty()) return "failed: " + u8(error);
      const bool blocked = source.folder != shown.folder || source.link || shown.link;
      const bool canAppend=!job.settings.verifyContent && exclusive && !partial && !blocked && !source.folder && !job.relay.to &&
        !job.move && !job.promised && !job.folder && job.settings.mode==0 && source.size==job.size &&
        source.size>=0 && shown.size>=0 && shown.size<=std::numeric_limits<qint64>::max()-source.size &&
        (!job.upload || engine::editorSftp());
      const bool reliable = !partial && source.comparable() && target.comparable();
      const bool ftpCandidate=exclusive && !partial && !blocked && job.modified && source.size==job.size && job.ftpCandidate(shown.size,source.size);
      const bool resumable = ftpCandidate || (partial && transfer::verifiedPrefix(job, source, shown));
      if (partial && job.retries && !resumable) return QString("failed: unverified partial file");
      auto & rule = source.folder ? job.rules->folders : job.rules->files;
      const auto &review=job.reviewed;
      const bool accepted=review && !changed && !blocked && !job.retries && !job.manualRetry &&
        review->path==job.destination && review->source.sameAs(source) && review->target.sameAs(target) &&
        review->shown.sameAs(shown) && review->action!=Decision::Ask;
      if (review && !accepted) changed=true;
      auto choice = accepted ? review->action : changed || blocked ? Decision::Ask : rule;
      if (choice==Decision::Append && !canAppend) choice=Decision::Ask;
      if (partial) {
        if (job.retries && resumable) choice = Decision::Resume;
        else if (choice != Decision::Skip && choice != Decision::Rename &&
                 !(choice == Decision::Resume && resumable)) choice = Decision::Ask;
      } else {
        if (choice == Decision::Resume && !(accepted && ftpCandidate)) choice = Decision::Ask;
        if (job.settings.newerOnly && !blocked && !changed && !accepted) choice = Decision::Newer;
        if (choice == Decision::Newer && !reliable) choice = Decision::Ask;
        if (!ask && !changed && !job.settings.newerOnly && choice == Decision::Ask)
          choice = blocked ? Decision::Cancel : Decision::Overwrite;
      }
      if (ftpCandidate && !accepted) choice=Decision::Ask;
      bool apply = false;
      const bool individual = choice == Decision::Ask;
      if (individual) {
        int previous = 0, remaining = 0;
        for (const auto & other : std::as_const(records)) {
          if (other.id == job.id || other.batch != job.batch || other.session != job.session ||
              QFileInfo(other.destination).path() != QFileInfo(job.destination).path()) continue;
          if (other.conflictNumber) previous = qMax(previous, other.conflictNumber);
          else if (pendingTransfers.contains(other.id) &&
                   (job.upload ? (names.contains(QFileInfo(other.destination).fileName()) ||
                                  names.contains(QFileInfo(other.destination).fileName() + ".filepart")) :
                                 (QFileInfo::exists(other.destination) || QFileInfo::exists(other.destination + ".filepart")))) ++remaining;
        }
        if (!records.contains(job.id)) return QString("cancelled");
        auto & number = records[job.id].conflictNumber;
        if (!number) number = previous + 1;
        prompted = true;
        auto connection = queueModel->item(rowOf(job.id), 9)->text();
        if (job.session) connection += " · " + u8(engine::sessionLabel(engine::sessionIndex(job.session)));
        choice = transfer::compareFiles(parentWindow, source, shown, job.source,
            partial ? job.destination + ".filepart" : job.destination,
            connection, job.upload, job.download, number,
            qMax(previous, number) + remaining, changed, partial, resumable, apply, canAppend);
      }
      QByteArray appendVersion;
      if (choice==Decision::Append) {
        if (!canAppend) return QString("cancelled");
        appendVersion=editguard::version(job.destination,job.upload);
        if (appendVersion.size()!=64) return QString("failed: target not verified");
        QMessageBox box(QMessageBox::Question,FscText::tr("Append"),
          FscText::tr("Append the entire source to %1?\nExpected final size: %2 bytes.").arg(job.destination).arg(source.size+shown.size),
          QMessageBox::Yes|QMessageBox::Cancel,parentWindow);
        box.setObjectName("appendConfirmation");
        box.setTextFormat(Qt::PlainText);
        box.setDefaultButton(QMessageBox::Cancel);
        if ((!accepted || review->action!=Decision::Append) && box.exec()!=QMessageBox::Yes) return QString("cancelled");
        apply=false;
      }
      if (choice == Decision::Cancel || job.cancelled->load()) return QString("cancelled");
      if (choice == Decision::Skip || (choice == Decision::Newer && reliable && source.wall <= target.wall)) {
        if (apply) rule = choice;
        return QString("skipped");
      }
      if (choice == Decision::Rename) {
        const QFileInfo path(job.destination);
        QString name;
        bool ok = true;
        if (individual) {
          name = QInputDialog::getText(parentWindow, FscText::tr("Rename destination"),
              FscText::tr("New name in the same directory"), QLineEdit::Normal, path.fileName(), &ok);
          if (!ok) return QString("cancelled");
          if (!transfer::validTargetName(name) || name == path.fileName()) {
            appMessage(parentWindow, FscText::tr("Rename destination"), FscText::tr("Enter a different file name without paths or wildcards."));
            changed = true;
            continue;
          }
        } else {
          const QString suffix = path.suffix().isEmpty() ? QString() : "." + path.suffix();
          for (int n = 2; ; ++n) {
            name = path.completeBaseName() + " (" + QString::number(n) + ")" + suffix;
            const auto dest = path.dir().filePath(name);
            if (job.upload ? !names.contains(name) && !names.contains(name + ".filepart")
                           : !QFileInfo::exists(dest) && !QFileInfo::exists(dest + ".filepart")) break;
          }
          if (!transfer::validTargetName(name)) return QString("failed: invalid alternative name");
        }
        const auto destination = path.dir().filePath(name);
        auto candidate = job;
        candidate.destination = destination;
        if ((!job.download && !job.upload && QFileInfo(destination) == QFileInfo(job.source)) ||
            std::any_of(records.cbegin(), records.cend(), [&](const auto & other) {
              return other.id != job.id && (running.contains(other.id) || pendingTransfers.contains(other.id)) &&
                     candidate.conflicts(other);
            })) return QString("failed: destination already reserved");
        if (apply) rule = Decision::Rename;
        job.destination = destination;
        job.settings.targetName = name.toStdString();
        records[job.id].destination = destination;
        records[job.id].settings.targetName = job.settings.targetName;
        auto * cell = queueModel->item(rowOf(job.id), 8);
        cell->setText((job.upload ? "Remote: " : "Local: ") + destination);
        cell->setToolTip(Qt::convertFromPlainText(cell->text()));
        saveQueue();
        // An explicit replacement name never inherits an overwrite decision.
        partialReviewed = false;
        changed = false;
        if (transfer::inspectPath(destination, job.upload, error).exists) changed = true;
        if (!error.empty()) return "failed: " + u8(error);
        continue;
      }
      if (blocked || (choice == Decision::Newer && !reliable) ||
          (partial && choice != Decision::Resume)) return QString("cancelled");
      const auto refreshed = transfer::inspectPath(job.source, job.download, error);
      if (!error.empty()) return "failed: " + u8(error);
      const auto latest = transfer::inspectPath(job.destination, job.upload, error);
      if (!error.empty()) return "failed: " + u8(error);
      if (target.sameAs(latest) && source.sameAs(refreshed)) {
        if (choice==Decision::Append) {
          if (appendVersion!=editguard::version(job.destination,job.upload)) { changed=true; continue; }
          job.appendExpected=appendVersion;
          job.appendSize=shown.size;
        } else if (choice==Decision::Resume && ftpCandidate) {
          job.ftpOffset=shown.size;
          apply=false;
        } else if (choice == Decision::Resume) {
          const auto current = transfer::inspectPath(job.destination + ".filepart", job.upload, error);
          if (!error.empty() || !resumable || !shown.sameAs(current) ||
              (individual && !transfer::verifiedPrefix(job, refreshed, current)))
            return QString("failed: partial file changed");
          job.verifiedOffset=shown.size;
          job.settings.resume = 0;
        } else if (target.partial) job.settings.resume = 2;
        if (job.upload && !job.folder && target.plainInEncryptedSession) {
          prompted=true;
          if (QMessageBox::question(parentWindow,FscText::tr("File encryption"),
                FscText::tr("This existing file will remain unencrypted. Overwrite it?")+ "\n"+job.destination,
                QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes)
            return QString("cancelled");
          job.settings.confirmedPlainPath=s8(job.destination);
        }
        job.replaceLocal = target.exists && !job.download && !job.upload;
        if (apply) rule = choice;
        // A deliberate per-file choice supersedes a coarse engine time filter.
        if (!job.folder && !job.move) job.settings.newerOnly = false;
        return QString();
      }
      changed = true;
    }
  };

  // Dispatch one wave at a time. Session switches remain locked until all
  // queued work drains. Only the GUI thread ever resolves ids to model rows.
  std::function<void()> dispatch;
  transfer::Adaptive adaptive;
  QElapsedTimer slotClock;
  slotClock.start();
  auto manualSlots=[&](const QString &key){
    const int cap=gLimits.perServer(key);
    return cap?qMin(cap,gLimits.global):gLimits.global;
  };
  auto updateEstimate=[&] {
    if (totals.empty()) return;
    QList<Estimate::Task> tasks;
    const auto now=trafficClock.elapsed();
    auto include=[&](quint64 id,bool active) {
      const auto it=records.constFind(id);
      if (it==records.cend()) return;
      const auto &job=it.value();
      auto state=active?Estimate::Running:Estimate::Ready;
      if (job.startAt>startClock() && !job.pause->pending() && !queuePaused) state=Estimate::Scheduled;
      else if (confirming.contains(id) || (!active && job.restored)) state=Estimate::Approval;
      else if (queuePaused || job.pause->pending() || parked.contains(id)) state=Estimate::Paused;
      else if (job.retryAt>0) state=Estimate::Scheduled;
      if (state==Estimate::Running) estimation.sample(id,job.historyBytes->load(),now);
      else estimation.reset(id);
      if (active && !job.upload && !job.download)
        totals.update(id,job.historyBytes->load(),qint64(estimation.rate(id)));
      const auto left=totals.bytesLeft(id);
      int cap=adaptive.effective(job.server,manualSlots(job.server));
      if (serialFtp.contains(job.session) || (!job.upload && !job.download) || job.settings.verifyContent ||
          job.move || job.relay.move || job.editor) cap=1;
      const qint64 maximum=active?qint64(job.rate->load()):qint64(job.settings.speedLimitKB)*1024;
      tasks.append({id,job.server,left,state,cap,maximum});
    };
    for (auto id:running) include(id,true);
    for (auto id:pendingTransfers) if (!running.contains(id)) include(id,false);
    remainingTime=estimation.calculate(tasks,gLimits.global);
    const auto &r=remainingTime;
    omitted->setText(FscText::tr("Outside estimate: %1 paused · %2 awaiting approval · %3 scheduled · %4 without size or rate")
                     .arg(r.paused).arg(r.approval).arg(r.scheduled).arg(r.unknown));
    omitted->setVisible(r.paused+r.approval+r.scheduled+r.unknown>0);
    showTotals();
  };
  auto *estimateTimer=new QTimer(&window);
  QObject::connect(estimateTimer,&QTimer::timeout,&window,updateEstimate);
  estimateTimer->start(1000);
  auto *slotSummary=new QLabel;
  slotSummary->setTextFormat(Qt::PlainText);
  slotSummary->setWordWrap(true);
  slotSummary->hide();
  queueLay->insertWidget(1,slotSummary);
  QHash<quint64,qint64> sampled;
  auto sampleSlots=[&] {
    if (!adaptive.enabled || (running.empty() && pendingTransfers.empty())) {
      sampled.clear();
      slotSummary->hide();
      return;
    }
    QMap<QString,int> counts;
    QSet<QString> waiting,serial;
    QHash<QString,qint64> delta;
    QHash<quint64,qint64> current;
    for (auto id:pendingTransfers) {
      const auto job=records.value(id);
      if (job.server.isEmpty() || job.pause->pending() || job.retryAt) continue;
      waiting.insert(job.server);
      counts[job.server]+=0;
      if (serialFtp.contains(job.session)) serial.insert(job.server);
    }
    for (auto id:running) {
      if (parked.contains(id)) continue;
      const auto job=records.value(id);
      if (job.server.isEmpty()) continue;
      const auto bytes=job.historyBytes->load();
      delta[job.server]+=qMax<qint64>(0,bytes-sampled.value(id,bytes));
      current[id]=bytes;
      ++counts[job.server];
      if (serialFtp.contains(job.session) || !poolOpen) serial.insert(job.server);
    }
    sampled.swap(current);
    QStringList lines;
    bool changed=false;
    for (auto it=counts.cbegin();it!=counts.cend();++it) {
      const auto &key=it.key();
      const auto manual=serial.contains(key)?1:manualSlots(key);
      const int old=adaptive.effective(key,manual);
      adaptive.sample(key,manual,it.value(),!queuePaused && waiting.contains(key),delta.value(key),slotClock.elapsed());
      const int limit=adaptive.effective(key,manual);
      changed|=limit>old;
      lines << key+" · "+QString::number(limit)+" · "+(serial.contains(key)?
               FscText::tr("Serial connection"):adaptive.reason(key));
    }
    slotSummary->setText(lines.join("   "));
    slotSummary->setVisible(!lines.isEmpty());
    if (changed && !queuePaused) dispatch();
  };
  auto *slotTimer=new QTimer(&window);
  QObject::connect(slotTimer,&QTimer::timeout,&window,sampleSlots);
  slotTimer->start(2000);
  auto completeAttempt = [&](quint64 id, QString status) {
    if (!records.contains(id)) return;
    auto & job = records[id];
    if (status.startsWith("failed")) adaptive.overload(job.server,status,slotClock.elapsed());
    if (suspending.remove(id) && (status == "cancelled" || status.startsWith("failed"))) {
      // A controlled interruption is still an open job. Use recovery's
      // source/partial checks even if the second disk write fails.
      running.remove(id);
      parked.remove(id);
      traffic.finish(id,-1,false,tickSecond());
      job.restored = job.interrupted = true;
      job.cancelled = std::make_shared<std::atomic<bool>>(false);
      job.pause->set(true);
      if (!pendingTransfers.contains(id)) pendingTransfers.append(id);
      queueStatus(rowOf(id), "Restored · interrupted");
      return;
    }
    if (job.cancelled->load() && status.startsWith("failed")) status = "cancelled";
    if (job.relay.to && job.download && status == "done") {
      const QFileInfo staged(job.destination);
      if (job.cancelled->load()) status = "cancelled";
      else if (!staged.exists() || staged.isSymLink() || staged.isDir() != job.folder ||
               (!job.folder && job.size >= 0 && staged.size() != job.size))
        status = "failed: incomplete intermediate copy";
      else {
        running.remove(id);
        parked.remove(id);
        traffic.finish(id,job.size,false,tickSecond());
        job.session = job.relay.to;
        job.site = job.relay.site;
        job.endpoint = job.relay.endpoint;
        job.server = job.relay.server;
        job.sftp = job.relay.sftp;
        job.pause->ftp = job.relay.ftp;
        job.upload = true;
        job.download = false;
        job.source = job.destination;
        job.destination = job.relay.destination;
        job.settings = job.relay.settings;
        job.operation = job.relay.move ? "2/3 Upload" : "2/2 Upload";
        job.modified = staged.lastModified().toMSecsSinceEpoch();
        const int row = rowOf(id);
        queueCell(row, 0, job.operation);
        queueCell(row, 3, "0%");
        totals.remove(id);
        totals.add(id,job.size);
        pendingTransfers.append(id);
        sortPending();
        queueStatus(row, queuePaused || job.pause->pending() ? "paused" : "waiting");
        return;
      }
    }
    if (status=="done" && job.settings.verifyContent && !job.editor) {
      const auto frozen=job;
      const auto label=FscText::tr("Verify file contents");
      queueCell(rowOf(id),0,label);
      const auto verified=transfer::verifyCopy(&window,frozen);
      job.verification=verified?FscText::tr("SHA-256 verified"):FscText::tr("Verification incomplete or mismatched");
      queueCell(rowOf(id),0,job.operation+" · "+job.verification);
      if (!verified) status="partial: "+job.verification;
      else if (job.move) {
        const int previous=engine::activeSession();
        const int owner=engine::sessionIndex(job.session);
        if ((job.download || job.upload) && owner<0) status="partial: source retained";
        else {
          if (owner>=0) engine::switchSession(owner);
          status=frozen.removeOriginal([&]{return frozen.cancelled->load();});
          if (previous>=0) engine::switchSession(previous);
        }
      }
    }
    if (job.relay.move && job.upload && status == "done") {
      queueCell(rowOf(id), 0, FscText::tr("3/3 Verify"));
      const auto frozen = job;
      if (!moves.finish(frozen)) status = "partial: Copied, source not removed";
    }
    const bool lost = status.startsWith("failed") && transfer::transient(status);
    const auto now = QDateTime::currentMSecsSinceEpoch();
    const auto delay = qint64(gEndurance.reopenAuto) * (1 << job.retries);
    if (lost && job.move) status = "failed: move outcome uncertain, inspect both paths · " + status;
    if (job.relay.to || !lost || !job.session || job.editor || job.move || !job.modified || job.size < 0 ||
        job.retries >= 3 || delay <= 0 || (gReopenTimeoutMs && now + delay >
        (job.firstFailure ? job.firstFailure : now) + gReopenTimeoutMs)) {
      if (job.retries && status.startsWith("failed")) status += QString(" · retries: %1/3").arg(job.retries);
      finishJob(id, status);
      return;
    }
    parked.remove(id);
    running.remove(id);
    traffic.finish(id,-1,true,tickSecond());
    job.reason = status.mid(8);
    if (!job.firstFailure) job.firstFailure = now;
    job.retryAt = now + delay;
    ++job.retries;
    if (!pendingTransfers.contains(id)) pendingTransfers.append(id);
    sortPending();
    totals.pause(id);
    showTotals();
    const int row = rowOf(id);
    queueCell(row, 4, {});
    queueCell(row, 5, "unknown");
    queueStatus(row, job.pause->pending() ? "paused" : networkState.waiting()?FscText::tr("Waiting for network"):job.retryLabel());
    queueModel->item(row, 6)->setToolTip(Qt::convertFromPlainText(job.retryLabel()));
    QTimer::singleShot(int(delay), Qt::PreciseTimer, &window, [&, id] {
      if (!records.contains(id) || !pendingTransfers.contains(id)) return;
      records[id].retryAt = 0;
      if (!queuePaused && !records[id].pause->pending()) dispatch();
    });
  };
  bool scheduling = false, scheduleAgain = false;
  auto offlineReady=[&](const transfer::Job &job){
    if (!job.deferred) return true;
    if (job.earliest>startClock() || networkState.waiting() || engine::credentialsLocked) return false;
    for (const auto &tab:tabSessions)
      if (tab.sessionId && !tab.lost && tab.siteId==job.site &&
          transfer::endpointId(tab.endpoint)==job.endpoint) return true;
    return false;
  };
  auto offlineStatus=[&](const transfer::Job &job)->QString{
    if (job.pause->individual || queuePaused) return FscText::tr("Offline · resume to review");
    if (job.earliest>startClock()) return FscText::tr("Offline · scheduled");
    if (engine::credentialsLocked) return FscText::tr("Unlock to continue");
    if (networkState.waiting()) return FscText::tr("Waiting for network");
    return FscText::tr("Offline · connect matching profile");
  };
  dispatch = [&] {
    if (scheduling) { scheduleAgain = true; return; }
    QScopedValueRollback<bool> guard(scheduling, true);
    const auto reschedule = qScopeGuard([&] {
      if (!scheduleAgain) return;
      scheduleAgain = false;
      QMetaObject::invokeMethod(&window, [&] { dispatch(); }, Qt::QueuedConnection);
    });
    if (networkState.waiting() || engine::credentialsLocked) {
      for (auto id:pendingTransfers) {
        const auto &j=records[id];
        if ((j.download || j.upload) && !j.pause->pending() && !j.pause->individual)
          queueStatus(rowOf(id),networkState.waiting()?FscText::tr("Waiting for network"):FscText::tr("Unlock to continue"));
      }
    }
    if (!draining && !pendingTransfers.empty() && std::all_of(pendingTransfers.cbegin(),pendingTransfers.cend(),[&](quint64 id){
          const auto &j=records[id];
          return !offlineReady(j) || j.startAt>startClock() || j.pause->pending() || j.retryAt ||
            ((j.upload || j.download) && (networkState.waiting() || engine::credentialsLocked));
        })) return;
    if (!draining) {
      if (queuePaused || pendingTransfers.empty() || gTransferRunning.load()) return;
      draining = true;
      gTransferRunning = true;
    }
    if (!running.isEmpty() && !poolOpen) return;
    refreshRates(false);
    const int limit = gLimits.global;
    while (!pendingTransfers.isEmpty() && !queuePaused) {
      int activeCount = running.size() - parked.size();
      if (activeCount >= limit) return;
      QHash<QString, int> counts;
      for (const auto id : running)
        if (!parked.contains(id)) ++counts[records.value(id).server];
      QList<transfer::Job> occupied;
      for (const auto id : running) occupied.append(records.value(id));
      Jobs jobs;
      QList<int> handles;
      // A synchronous dispatch wave may share one fresh probe. Debit before
      // scheduling the next worker. Never keep results across pauses or retries.
      QMap<QPair<int,QString>,qint64> freeSpace;
      QSet<quint64> checkedSpace,rejectedSpace;
      const auto waiting = pendingTransfers;
      for (const auto id : waiting) {
        if (rejectedSpace.contains(id)) continue;
        auto job = records.value(id);
        if (!job.id || job.retryAt || job.cancelled->load() || job.startAt>startClock()) continue;
        if ((job.upload || job.download) && (networkState.waiting() || engine::credentialsLocked)) {
          if (!job.pause->pending()) queueStatus(rowOf(id),networkState.waiting()?
            FscText::tr("Waiting for network"):FscText::tr("Unlock to continue"));
          continue;
        }
        if (job.deferred) {
          if (job.pause->pending() || !offlineReady(job)) continue;
          if (!offline::profile(job)) {
            job.pause->individual=true;job.pause->set(true);
            queueStatus(rowOf(id),FscText::tr("Offline · profile changed"));
            continue;
          }
          auto it=std::find_if(tabSessions.begin(),tabSessions.end(),[&](const auto &tab){
            return !tab.lost && tab.sessionId && tab.siteId==job.site && transfer::endpointId(tab.endpoint)==job.endpoint;
          });
          if (it==tabSessions.end()) continue;
          records[id].session=job.session=it->sessionId;
          records[id].server=job.server=transfer::serverKey(it->endpoint);
          records[id].sftp=job.sftp=it->endpoint.protocol==engine::Protocol::Sftp;
          job.pause->ftp=it->endpoint.protocol==engine::Protocol::Ftp;
        }
        if (job.startAt && !job.pause->pending()) {
          if (!transfer::timed::allowed(job)) {
            job.pause->individual=true;
            job.pause->set(true);
            queueStatus(rowOf(id),"Restored · review required");
            continue;
          }
          if ((job.download || job.upload) && engine::sessionIndex(job.session)<0) {
            for (const auto &tab:tabSessions)
              if (tab.session>=0 && !job.site.isEmpty() && tab.siteId==job.site &&
                  transfer::endpointId(tab.endpoint)==job.endpoint) {
                records[id].session=job.session=tab.sessionId;
                records[id].server=job.server=transfer::serverKey(tab.endpoint);
                records[id].sftp=job.sftp=tab.endpoint.protocol==engine::Protocol::Sftp;
                job.pause->ftp=tab.endpoint.protocol==engine::Protocol::Ftp;
                break;
              }
            if (engine::sessionIndex(job.session)<0) {
              job.pause->individual=true;
              job.pause->set(true);
              queueStatus(rowOf(id),"Restored · connect and resume");
              continue;
            }
          }
          job.confirm=true;
          job.rules=std::make_shared<transfer::ConflictRules>();
        }
        // Content verification temporarily owns the foreground session(s).
        auto exclusive=[](const transfer::Job &other){
          return (other.reviewed && (other.reviewed->action==transfer::Decision::Append ||
                 other.reviewed->action==transfer::Decision::Resume)) || other.relay.move || other.settings.verifyContent || other.relay.settings.verifyContent;
        };
        if ((!occupied.empty() && exclusive(job)) ||
            std::any_of(occupied.cbegin(),occupied.cend(),exclusive)) continue;
        const int maxServer = adaptive.effective(job.server,manualSlots(job.server));
        if (maxServer && counts.value(job.server) >= maxServer) continue;
        if (parked.contains(id)) {
          if (job.pause->individual) continue;
          parked.remove(id);
          pendingTransfers.removeOne(id);
          ++counts[job.server];
          redistribute();
          job.pause->set(false);
          traffic.pause(id,false,tickSecond());
          if (job.pause->ftp) queueNavigation = poolOpen;
          queueStatus(rowOf(id), "active");
          if (++activeCount >= limit) break;
          continue;
        }
        if (job.pause->pending()) continue;
        if (std::any_of(occupied.cbegin(), occupied.cend(), [&](const auto & other) {
              return job.conflicts(other);
            })) continue;
        // Bind preflight and connection creation to the original session. The
        // worker never consults the foreground tab after it receives its handle.
        const int visible = engine::activeSession();
        const int owner = engine::sessionIndex(job.session);
        const bool background = owner >= 0 && owner != visible;
        if (background) engine::switchSession(owner);
        const auto restoreSession = qScopeGuard([&] { if (background) engine::switchSession(visible); });
        const bool detached = (job.upload || job.download) && !job.move && !job.editor &&
                              owner >= 0 && engine::canDetachTransfer();
        if (!occupied.isEmpty() && !detached) continue;
        auto & attempt = records[id];
        if (!attempt.started) attempt.started = QDateTime::currentMSecsSinceEpoch();
        attempt.historyAttempts = attempt.retries + 1;
        if (!writeGuard::allow(job.upload,job.destination.toStdString()) ||
            ((job.move || (job.relay.move && job.download)) && !writeGuard::allow(job.download,job.source.toStdString()))) {
          finishJob(id,QString("failed: ")+writeGuard::denied);
          continue;
        }
        if (job.deferred) {
          if (!engine::remoteConnected() || engine::activeSessionId()!=job.session ||
              !offline::review(&window,job) || !offline::profile(job) || !offlineReady(job) ||
              engine::activeSessionId()!=job.session) {
            if (records.contains(id)) {
              job.pause->individual=true;job.pause->set(true);
              queueStatus(rowOf(id),FscText::tr("Offline · resume to review"));
            }
            continue;
          }
        }
        const auto rejection = preflight(job);
        if (job.cancelled->load() || !records.contains(id) || job.pause->pending()) continue;
        if (!rejection.isEmpty()) { completeAttempt(id, rejection); continue; }
        if (job.relay.move && job.download && QFileInfo::exists(job.relay.journal)) {
          queueCell(rowOf(id), 0, FscText::tr("Rechecking both servers"));
          const bool removed = moves.finish(job);
          finishJob(id, removed ? "done" : "partial: Copied, source not removed");
          continue;
        }
        int handle = 0;
        if (detached) {
          handle = availableHandles.take(job.session);
          if (!handle && job.pause->ftp && serialFtp.contains(job.session) && !occupied.empty()) continue;
          if (!handle && !(job.pause->ftp && serialFtp.contains(job.session))) {
            while (!availableHandles.isEmpty() && availableHandles.size() + occupied.size() >= limit) {
              auto oldest = availableHandles.begin();
              engine::closeParallelConnection(oldest.value());
              availableHandles.erase(oldest);
            }
            std::string error;
            handle = engine::openParallelConnection(&error);
            if (!handle && job.pause->ftp) {
              adaptive.overload(job.server,u8(error),slotClock.elapsed());
              serialFtp.insert(job.session);
              if (!occupied.isEmpty()) continue;
            }
            if (!handle && (!occupied.isEmpty() || (background && !companionSessions.contains(job.session)))) {
              completeAttempt(id, "failed: " + u8(error));
              continue;
            }
          }
        }
        if (!handle && background && !companionSessions.contains(job.session)) {
          finishJob(id, "failed: switch to the original tab and retry");
          continue;
        }
        bool prompted = false;
        confirming.insert(id);
        const auto decision = checkOverwrite(job, prompted,!background && occupied.isEmpty());
        confirming.remove(id);
        if (!decision.isEmpty() || job.cancelled->load() || !records.contains(id) || job.pause->pending()) {
          if (handle) availableHandles.insert(job.session, handle);
          if (!decision.isEmpty() && records.contains(id) && !job.cancelled->load()) completeAttempt(id, decision);
          continue;
        }
        if ((!job.appendExpected.isEmpty() || job.ftpOffset>0) && handle) {
          availableHandles.insert(job.session,handle);
          handle=0;
        }
        transferSpace::Need budget;
        auto backup=std::make_shared<versions::Backup>(job.upload);
        QMap<QString,transfer::Metadata> targets;
        bool scanned=true;
        if (job.folder) {
          destinationNames::Plan tree{job.settings,job.download,job.upload};
          tree.settings.namePolicy=0;
          tree.cancelled=[&] {return job.cancelled->load();};
          scanned=tree.scan(job.source,QFileInfo(job.destination).path());
          if (!scanned) budget.complete=false;
          if (history.enabled()) {
            if (!job.report) job.report=std::make_shared<transfer::FileReport>();
            records[id].report=job.report;
            job.report->incomplete=!scanned;
            for (const auto &item:tree.rows) {
              if (item.folder && !item.skipped) continue;
              auto &entry=job.report->entries[item.source];
              entry.target=item.target;
              entry.from=item.from;
              entry.stamp=item.modified;
              if (item.skipped) entry.outcome="Skipped";
              else if (!entry.attempts) entry.outcome="Pending";
            }
          }
          if (backup->enabled()) {
            if (tree.rows.isEmpty() || tree.rows.first().target!=job.destination ||
                !tree.rows.first().to.sameAs(job.approvedTarget)) scanned=false;
            for (const auto &entry:tree.rows) if (!entry.folder && !entry.skipped &&
                (entry.parent<0 || tree.rows.at(entry.parent).exists))
              targets.insert(entry.target,entry.to);
          }
          auto items=tree.required(tree.rows);
          budget.bytes=items.bytes;
          budget.complete=budget.complete && items.complete;
        } else {
          budget.add(job.size,qMax(job.ftpOffset,job.verifiedOffset),job.appendSize,job.upload,job.ftpOffset>0);
          if (job.settings.mode && (job.upload || job.download)) budget.complete=false;
        }
        const auto dir=QFileInfo(job.destination).path();
        const auto volume=qMakePair(job.upload?job.session:0,dir);
        if (prompted) freeSpace.remove(volume);
        auto capacity=freeSpace.contains(volume) && !budget.temporary ?
          transferSpace::Result{budget.bytes,freeSpace.value(volume),budget.complete,dir}:
          transferSpace::check(budget,dir,volume.first);
        if (job.batch && !checkedSpace.contains(job.batch) && capacity.available>=0 &&
            !job.relay.to && !job.editor && !job.promised) {
          checkedSpace.insert(job.batch);
          auto total=budget;
          QList<quint64> peers;
          for (auto peer:pendingTransfers) {
            if (peer==id) continue;
            const auto &other=records[peer];
            if (other.batch!=job.batch || other.folder || other.session!=job.session ||
                other.upload!=job.upload || other.cancelled->load() || other.pause->pending() ||
                QFileInfo(other.destination).path()!=dir) continue;
            std::string err;
            if (!other.included(other.source,false,other.size,other.modified,err)) continue;
            const auto &review=other.reviewed;
            total.add(other.size,review && review->action==transfer::Decision::Resume?review->shown.size:0,
                      review && review->action==transfer::Decision::Append?review->shown.size:0,other.upload);
            peers<<peer;
          }
          if (total.bytes>capacity.available && !peers.isEmpty()) {
            // Unresolved conflicts can still be skipped or resumed.
            for (auto peer:peers) {
              const auto &other=records[peer];
              if (other.reviewed || other.size<0) continue;
              std::string err;
              auto existing=transfer::inspectPath(other.destination,other.upload,err);
              if (!err.empty() || existing.exists || existing.partial) total.bytes-=other.size;
            }
            if (total.bytes>capacity.available) {
              capacity.bytes=total.bytes;
              for (auto peer:peers) if (pendingTransfers.contains(peer)) {
                rejectedSpace.insert(peer);
                finishJob(peer,"failed: "+capacity.text());
              }
            }
          }
        }
        const auto scratch=budget.temporary?transferSpace::check({budget.temporary},QDir::tempPath(),0):capacity;
        if (capacity.shortfall() || scratch.shortfall()) {
          if (handle) availableHandles.insert(job.session,handle);
          completeAttempt(id,"failed: "+(capacity.shortfall()?capacity:scratch).text());
          continue;
        }
        if (capacity.available<0 || !capacity.complete || scratch.available<0)
          window.statusBar()->showMessage((scratch.available<0?scratch:capacity).text(),10000);
        freeSpace.insert(volume,capacity.available<0?-1:capacity.available-capacity.bytes);
        if (backup->enabled() && !job.promised && !(job.relay.to && job.download)) {
          QString problem=job.destination;
          if (!job.folder) targets.insert(job.destination,job.approvedTarget);
          const bool safe=job.editor?backup->take(job.destination,job.editorExpected):
            scanned && backup->capture(targets,job.destination,job.source,job.download,job.folder,budget.bytes,problem,job.editorExpected);
          freeSpace.remove(volume);
          if (!safe || job.cancelled->load()) {
            if (handle) availableHandles.insert(job.session,handle);
            finishJob(id,"failed: backup could not be verified, destination kept: "+problem);
            continue;
          }
          backups.insert(id,backup);
        }
        if (job.relay.move && job.upload) {
          job.relay.destination = job.destination;
          job.relay.journal = moves.receipt(job.relay);
          records[id].relay = job.relay;
          if (!moves.prepare(job)) {
            if (handle) availableHandles.insert(job.session, handle);
            finishJob(id, "failed: could not record move for verification");
            continue;
          }
        }
        if (job.restored) {
          if (job.upload || job.download) job.settings.resume = 2;
          if (job.move) job.move = false;
        }
        if (job.startAt) {
          if (!transfer::timed::forget(records[id])) {
            if (handle) availableHandles.insert(job.session,handle);
            finishJob(id,"failed: schedule storage");
            continue;
          }
          queueCell(rowOf(id),0,job.operation);
          job.startAt=0;
        }
        if (job.deferred) {
          records[id].modified=job.modified;records[id].size=job.size;
          records[id].sourceHash=job.sourceHash;
        }
        occupied.append(job);
        jobs.push_back(job);
        handles.append(handle);
        ++counts[job.server];
        ++activeCount;
        if (prompted && handle) scheduleAgain = true;
        if (prompted || !handle || activeCount >= limit) break;
      }
      if (jobs.empty()) {
        if (running.isEmpty() && pendingTransfers != waiting) continue;
        break;
      }
      poolOpen = handles.first() != 0;
      queueNavigation = poolOpen || (!jobs.front().upload && !jobs.front().download);
      for (const auto & job : occupied)
        if (job.pause->ftp && job.pause->pending()) queueNavigation = false;
      btnCancel->setEnabled(true);
      for (const auto & job : jobs) {
        pendingTransfers.removeOne(job.id);
        running.insert(job.id);
        estimation.reset(job.id);
        estimation.sample(job.id,job.historyBytes->load(),trafficClock.elapsed());
        if (job.upload || job.download)
          traffic.start(job.id,job.session,job.upload,job.retries>0 || job.manualRetry,tickSecond());
        records[job.id].interrupted = true;
        queueStatus(rowOf(job.id), "active");
      }
      saveQueue();
      for (const auto & job : jobs) {
        const int handle = handles.takeFirst();
        // A non-detachable transfer has exclusive engine use until completion.
        // Never fall back to the foreground window's session.
        const int prior=(!handle && companionSessions.contains(job.session))?engine::activeSessionId():-1;
        if (prior>=0) engine::switchSession(engine::sessionIndex(job.session));
        if (job.pause->ftp) job.pause->pump=engine::ftpSocket(handle);
        std::thread([&, job, handle, prior] {
          const auto cancel = job.cancelled;
          auto checkpoint = [&, id = job.id, pause = job.pause, cancel] {
            pause->wait([&] {
              QMetaObject::invokeMethod(&window, [&, id, pause] {
                if (!running.contains(id) || !pause->pending()) return;
                traffic.pause(id,true,tickSecond());
                totals.pause(id);
                showTotals();
                queueCell(rowOf(id), 4, QString());
                queueCell(rowOf(id), 5, "unknown");
                parked.insert(id);
                redistribute();
                queueStatus(rowOf(id), "paused");
                if (poolOpen) dispatch();
              }, Qt::QueuedConnection);
            });
            return cancel->load();
          };
          const auto priorBytes = job.historyBytes->load();
          auto progress = [&, id = job.id, checkpoint](const engine::TransferProgress & tp) {
            job.historyBytes->store(priorBytes + tp.operationBytes);
            if (job.report && !tp.file.empty()) {
              auto &entries=job.report->entries;
              auto it=entries.find(QDir::cleanPath(QString::fromStdString(tp.file)));
              if (it!=entries.end() && it->outcome=="Failed") it->bytes=tp.transferred;
            }
            const int percent = tp.total > 0 ? int(tp.transferred * 100 / tp.total) : 0;
            const auto bytes = tp.transferred;
            const auto networkBytes=tp.operationBytes;
            const auto speed = tp.cps;
            const auto eta = speed > 0 ? (tp.total - tp.transferred) / speed : 0;
            QMetaObject::invokeMethod(&window, [&, id, percent, bytes, speed, eta, networkBytes] {
              traffic.update(id,networkBytes,tickSecond());
              const int row = rowOf(id);
              if (row < 0 || queueModel->item(row, 6)->text() != "active") return;
              totals.update(id, bytes, speed);
              showTotals();
              if (queueModel->item(row, 2)->text() != "unknown")
                queueCell(row, 3, QString::number(qBound(0, percent, 99)) + "%");
              queueCell(row, 4, fmtSpeed(speed));
              queueCell(row, 5, eta > 0 ? fmtEta(eta) : QString("unknown"));
            }, Qt::QueuedConnection);
            return checkpoint();
          };
          if (handle) engine::setProgressSinkVia(handle, progress); else engine::setProgressSink(progress);
          engine::setQueueWorker(true, job.rate.get());
          std::string editError;
          const auto status = !job.appendExpected.isEmpty() ? transfer::appendFile(job,checkpoint) : job.editor ?
              (editguard::upload(job.source,job.destination,job.editorExpected,editError,checkpoint) ?
                 QString("done") : QString("failed: ")+u8(editError)) : job.execute(handle, checkpoint);
          engine::setQueueWorker(false);
          if (handle) engine::setProgressSinkVia(handle, nullptr); else engine::setProgressSink(nullptr);
          QMetaObject::invokeMethod(&window, [&, id = job.id, session = job.session, status, handle, prior] {
            afterEngine(&window, [&, id, session, status, handle, prior] {
              if (prior>=0) engine::switchSession(engine::sessionIndex(prior));
              const bool copiedMove = records.value(id).restored && records.value(id).move && status == "done";
              completeAttempt(id, copiedMove ? QString("partial: copied, source retained") : status);
              if (handle) {
                if (status == "done") availableHandles.insert(session, handle);
                else engine::closeParallelConnection(handle);
              }
              dispatch();
            });
          }, Qt::QueuedConnection);
        }).detach();
      }
      return;
    }
    if (!running.isEmpty()) return;
    engine::closeParallelConnections();
    availableHandles.clear();
    poolOpen = false;
    btnCancel->setEnabled(false);
    draining = false;
    queueNavigation = false;
    gTransferRunning = false;
    scheduleCleanup();
    if (pendingActivation) return;
    auto refreshPanel = [](FilePanel * panel) {
      storage::reconcile(panel->history->analysis,panel->isRemote());
      const auto selected = panel->selectedItems();
      panel->refresh();
      if (!selected.isEmpty()) panel->selectNames(selected);
    };
    refreshPanel(left);
    if (right->isRemote() && engine::sessionLost()) {
      engine::acknowledgeLost();
      const int tab = tabBar->currentIndex();
      if (tab >= 0) {
        tabSessions[tab].lost = true;
        if (auto scan=tabSessions[tab].otherHistory->measurement) scan->cancel();
        tabBar->refreshIcon(tab);
        tabBar->setTabToolTip(tab, "Connection lost");
      }
    } else if (!right->isRemote() || !networkState.waiting()) refreshPanel(right);
    window.statusBar()->showMessage(pendingTransfers.empty() ? FscText::tr("Transfer queue finished") : FscText::tr("Transfers pending"));
  };

  networkState.onChange=[&]{
    const bool waiting=networkState.waiting();
    networkHint->setVisible(waiting);
    if (waiting) {
      if (attempt) attempt->cancelled=true;
      production::revoke();
    }
    for (int i=0;i<tabBar->count() && i<int(tabSessions.size());++i) {
      if (!tabSessions[i].sessionId) continue;
      auto label=FscText::tr("Waiting for network");
      if (waiting && tabBar->tabToolTip(i).isEmpty()) tabBar->setTabToolTip(i,label);
      if (!waiting && tabBar->tabToolTip(i)==label) tabBar->setTabToolTip(i,{});
    }
    bool ready=false;
    for (auto id:pendingTransfers) {
      const auto &job=records[id];
      if ((!job.upload && !job.download) || job.pause->pending() || job.pause->individual) continue;
      if (waiting || engine::credentialsLocked)
        queueStatus(rowOf(id),waiting?FscText::tr("Waiting for network"):FscText::tr("Unlock to continue"));
      else {
        queueStatus(rowOf(id),job.retryAt?job.retryLabel():FscText::tr("Waiting"));
        ready=true;
      }
    }
    if (ready && !queuePaused) QTimer::singleShot(0,&window,[&]{
      if (!networkState.waiting() && !engine::credentialsLocked && !queuePaused && !savingExit) dispatch();
    });
  };
  networkState.start(!uiScripted());
  auto dueTransfers=[&] {
    if (queuePaused || scheduling || savingExit || QApplication::activeModalWidget() || engine::credentialsLocked) return;
    for (auto id:pendingTransfers) {
      const auto job=records.value(id);
      if (job.deferred && !job.pause->pending() && !job.retryAt) {
        if (offlineReady(job)) {dispatch();return;}
        queueStatus(rowOf(id),offlineStatus(job));continue;
      }
      if (job.startAt && job.startAt<=startClock() && !job.pause->pending()) {
        dispatch();
        return;
      }
    }
  };
  auto *startTimer=new QTimer(&window);
  QObject::connect(startTimer,&QTimer::timeout,&window,dueTransfers);
  startTimer->start(1000);
  auto * higher = new QAction(FscText::tr("Move up"), queueView);
  higher->setObjectName("queue.higher");
  auto * lower = new QAction(FscText::tr("Move down"), queueView);
  lower->setObjectName("queue.lower");
  auto * high = new QAction(FscText::tr("High"), queueView);
  high->setObjectName("queue.high");
  auto * normal = new QAction(FscText::tr("Normal"), queueView);
  normal->setObjectName("queue.normal");
  auto * low = new QAction(FscText::tr("Low"), queueView);
  low->setObjectName("queue.low");
  auto * pauseSelected = new QAction(FscText::tr("Pause"), queueView);
  pauseSelected->setObjectName("queue.pauseSelected");
  auto * resumeSelected = new QAction(FscText::tr("Resume"), queueView);
  resumeSelected->setObjectName("queue.resumeSelected");
  auto * pauseAll = new QAction(FscText::tr("Pause all"), queueView);
  pauseAll->setObjectName("queue.pauseAll");
  auto * resumeAll = new QAction(FscText::tr("Resume all"), queueView);
  resumeAll->setObjectName("queue.resumeAll");
  auto * cancelSelected = new QAction(FscText::tr("Cancel"), queueView);
  cancelSelected->setObjectName("queue.cancelSelected");
  auto * removeSelected = new QAction(FscText::tr("Remove"), queueView);
  removeSelected->setObjectName("queue.removeSelected");
  auto *timeSelected=new QAction(FscText::tr("Start at or after…"),queueView);
  timeSelected->setObjectName("queue.timeSelected");
  auto *verifySelected=new QAction(FscText::tr("Verify again without copying"),queueView);
  verifySelected->setObjectName("queue.verifySelected");
  auto * retrySelected = new QAction(FscText::tr("Retry"), queueView);
  retrySelected->setObjectName("queue.retrySelected");
  auto * retryFailed = new QAction(FscText::tr("Retry all failed"), queueView);
  retryFailed->setObjectName("queue.retryFailed");
  const QList<QList<QAction*>> selectionGroups{
    {pauseSelected,resumeSelected,retrySelected,verifySelected,timeSelected}, {higher,lower,high,normal,low},
    {cancelSelected,removeSelected}};
  auto * controls = new QHBoxLayout;
  for (auto * action : {pauseSelected, resumeSelected, cancelSelected, removeSelected, retrySelected, retryFailed, pauseAll, resumeAll}) {
    auto * tool = new QToolButton;
    tool->setDefaultAction(action);
    controls->addWidget(tool);
  }
  auto * orderMenu = new QMenu(queueView);
  orderMenu->addActions({high, normal, low});
  auto * priorityButton = new QToolButton;
  priorityButton->setText(FscText::tr("Priority"));
  priorityButton->setMenu(orderMenu);
  priorityButton->setPopupMode(QToolButton::InstantPopup);
  controls->addWidget(priorityButton);
  for (auto * a : {higher, lower}) {
    auto * button = new QToolButton;
    button->setDefaultAction(a);
    controls->addWidget(button);
  }
  controls->addStretch();
  queueLay->insertLayout(1, controls);
  auto statusOf = [&](quint64 id) {
    const int row = rowOf(id);
    return row < 0 ? QString() : queueModel->item(row, 6)->text();
  };
  auto selectedIds = [&] {
    QList<quint64> ids;
    for (auto index : queueView->selectionModel()->selectedRows())
      ids.append(queueModel->item(index.row(), 0)->data().toULongLong());
    return ids;
  };
  queueView->selectedWaiting = [&] {
    const auto ids = selectedIds();
    QList<quint64> result;
    for (auto id : pendingTransfers) if (ids.contains(id)) result << id;
    return result;
  };
  queueView->priority = [&](quint64 id) {
    return pendingTransfers.contains(id) ? priorities.at(records[id].priority) : QString();
  };
  auto stepOrder = [&](int step, bool apply) {
    auto order = pendingTransfers;
    const auto ids = queueView->selectedWaiting();
    bool changed = false;
    for (int i = step < 0 ? 1 : int(order.size()) - 2; i >= 0 && i < order.size() && i + step >= 0 &&
          i + step < order.size(); i -= step) {
      if (ids.contains(order[i]) && !ids.contains(order[i + step]) &&
          records[order[i]].priority == records[order[i + step]].priority) {
        changed = true;
        order.swapItemsAt(i, i + step);
      }
    }
    if (apply) pendingTransfers = order;
    return changed;
  };
  auto canRetry = [](const QString & status) {
    return status.startsWith("failed") || status == "cancelled";
  };
  auto canCancel = [](const QString & status) { return status==FscText::tr("Offline · resume to review") || status==FscText::tr("Offline · scheduled") ||
    status==FscText::tr("Offline · connect matching profile") || status==FscText::tr("Offline · profile changed") ||
    status==FscText::tr("Waiting for network") || status==FscText::tr("Unlock to continue") ||
    status==FscText::tr("Waiting") || status.startsWith("Restored") || status.startsWith("Retry ") || status == "active" || status == "waiting" || status == "pause requested" || status == "paused"; };
  auto refreshActions = [&] {
    bool pause = false, resume = false;
    bool cancel = false, remove = false, retry = false, failed = false, completed = false;
    for (const auto id : selectedIds()) {
      const auto status = statusOf(id);
      cancel |= canCancel(status);
      remove |= !running.contains(id) && status != "cancelling";
      if (canCancel(status) && records.contains(id)) {
        pause |= !records.value(id).pause->individual;
        resume |= records.value(id).pause->individual;
      }
      retry |= canRetry(status) && !records.value(id).promised && !records.value(id).relay.to;
    }
    for (auto it = jobRows.cbegin(); it != jobRows.cend(); ++it) {
      const auto status = statusOf(it.key());
      failed |= status.startsWith("failed") && !records.value(it.key()).promised && !records.value(it.key()).relay.to;
      completed |= !canCancel(status) && status != "cancelling";
      if (failed && completed) break;
    }
    const auto selected = queueView->selectedWaiting();
    priorityButton->setEnabled(!selected.isEmpty());
    int level = 0;
    for (auto * a : {high, normal, low}) {
      a->setEnabled(std::any_of(selected.begin(), selected.end(), [&](auto id) { return records[id].priority != level; }));
      ++level;
    }
    higher->setEnabled(!selected.isEmpty() && stepOrder(-1, false));
    lower->setEnabled(!selected.isEmpty() && stepOrder(1, false));
    pauseSelected->setEnabled(pause);
    resumeSelected->setEnabled(resume && !queuePaused);
#ifdef Q_OS_MACOS
    menuFailed=false;
    for (auto i=jobRows.cbegin();i!=jobRows.cend();++i) {
      const auto state=statusOf(i.key());
      if (state.startsWith("failed") || state.startsWith("partial")) { menuFailed=true; break; }
    }
    menuBarStatus.update(totals,queuePaused,menuFailed);
    refreshDock();
#endif
    pauseAll->setEnabled(!queuePaused);
    resumeAll->setEnabled(queuePaused);
    cancelSelected->setEnabled(cancel);
    removeSelected->setEnabled(remove);
    const auto chosen=selectedIds();
    timeSelected->setEnabled(chosen.size()==1 && pendingTransfers.contains(chosen.first()) &&
      !running.contains(chosen.first()) && !queueUnavailable && !records.value(chosen.first()).interrupted &&
      !records.value(chosen.first()).editor && !records.value(chosen.first()).deferred &&
      !records.value(chosen.first()).promised && !records.value(chosen.first()).relay.to);
    verifySelected->setEnabled(!gTransferRunning.load() && chosen.size()==1 &&
      !records.value(chosen.first()).verification.isEmpty() && !running.contains(chosen.first()));
    retrySelected->setEnabled(retry);
    retryFailed->setEnabled(failed);
    btnClear->setEnabled(completed);
  };
  QObject::connect(queueView->selectionModel(), &QItemSelectionModel::selectionChanged, &window, refreshActions);
  QObject::connect(queueModel, &QStandardItemModel::rowsRemoved, &window, refreshActions);
  QObject::connect(queueModel, &QStandardItemModel::dataChanged, &window,
                   [&](const QModelIndex & index) { if (index.column() == 6) refreshActions(); });
  refreshActions();
  auto reorder = [&](QList<quint64> ids, int level, quint64 target, bool after) {
    if (ids.isEmpty() || (target && (!pendingTransfers.contains(target) || ids.contains(target)))) return;
    for (auto id : ids) if (!pendingTransfers.contains(id)) return;
    for (auto id : ids) {
      pendingTransfers.removeOne(id);
      records[id].priority = level;
    }
    int at = target ? pendingTransfers.indexOf(target) + int(after) : pendingTransfers.size();
    for (auto id : ids) pendingTransfers.insert(at++, id);
    sortPending();
    refreshActions();
  };
  queueView->reorder = [&](QList<quint64> ids, quint64 target, bool after) {
    if (pendingTransfers.contains(target)) reorder(ids, records[target].priority, target, after);
  };
  for (auto * a : {high, normal, low})
    QObject::connect(a, &QAction::triggered, &window, [&, a] {
      reorder(queueView->selectedWaiting(), a == high ? 0 : a == normal ? 1 : 2, 0, false);
    });
  for (auto * a : {higher, lower})
    QObject::connect(a, &QAction::triggered, &window, [&, a] {
      if (stepOrder(a == higher ? -1 : 1, true)) displayOrder();
      refreshActions();
    });
  auto setPause = [&](bool all, bool stop) {
    if (all) schedulePaused=queuePaused=stop;
    const auto ids = all ? jobRows.keys() : selectedIds();
    for (auto id : ids) {
      if (!canCancel(statusOf(id))) continue;
      auto job = records.value(id);
      auto pause = job.pause;
      if (!stop && !job.deferred && job.restored && !job.startAt && !running.contains(id) && (!all || !pause->individual) && (job.download || job.upload)) {
        const int i = tabBar->currentIndex();
        if (i < 0 || i >= int(tabSessions.size()) || !engine::remoteConnected()) {
          queueStatus(rowOf(id), "Restored · connect and resume");
          pause->individual = true;
          continue;
        }
        const auto tab = tabSessions[i];
        if (job.site.isEmpty() || workspace::profileName(job.site).isEmpty() || job.site != tab.siteId ||
            job.endpoint != transfer::endpointId(tab.endpoint)) {
          QMessageBox box(QMessageBox::Question, "Assign connection",
              "Use " + u8(tab.endpoint.user) + "@" + u8(tab.endpoint.host) + ":" +
              QString::number(tab.endpoint.port) + " for this transfer?\n" + job.source + "\n" + job.destination,
              QMessageBox::Yes | QMessageBox::No, &window);
          box.setTextFormat(Qt::PlainText);
          box.setDefaultButton(QMessageBox::No);
          if (box.exec() != QMessageBox::Yes) { pause->individual = true; continue; }
        }
        if (!records.contains(id)) continue;
        auto & bound = records[id];
        bound.session = engine::activeSessionId();
        bound.site = tab.siteId;
        bound.endpoint = transfer::endpointId(tab.endpoint);
        bound.server = transfer::serverKey(tab.endpoint);
        bound.sftp = tab.endpoint.protocol == engine::Protocol::Sftp;
        bound.pause->ftp = tab.endpoint.protocol == engine::Protocol::Ftp;
        queueCell(rowOf(id), 9, tab.standardTitle);
      }
      if (!all) pause->individual = stop;
      const bool requested = queuePaused || pause->individual;
      if (parked.contains(id) && poolOpen) {
        pendingTransfers.removeOne(id);
        if (!requested) pendingTransfers.append(id);
        queueStatus(rowOf(id), requested ? "paused" : "waiting");
        continue;
      }
      if (pause->pending() == requested) continue;
      if (!requested) { parked.remove(id); traffic.pause(id,false,tickSecond()); }
      pause->set(requested);
      if (job.startAt && !requested) {
        queueStatus(rowOf(id),"waiting");
        continue;
      }
      // Each FTP worker parks its own socket pump while paused.
      if (running.contains(id) && pause->ftp) queueNavigation = poolOpen && !requested;
      queueStatus(rowOf(id), running.contains(id) ? (requested ? "pause requested" : "active")
                                                 : (requested ? "paused" : records[id].retryAt ? records[id].retryLabel() : QString("waiting")));
    }
    if (!parked.isEmpty()) sortPending();
    saveQueue();
    refreshActions();
    if (!queuePaused && !stop) dispatch();
    scheduleCleanup();
  };
  QObject::connect(pauseSelected, &QAction::triggered, &window, [&] { setPause(false, true); });
  QObject::connect(resumeSelected, &QAction::triggered, &window, [&] { setPause(false, false); });
  QObject::connect(pauseAll, &QAction::triggered, &window, [&] { setPause(true, true); });
  QObject::connect(resumeAll, &QAction::triggered, &window, [&] { setPause(true, false); });
  auto cancelJobs = [&](const QList<quint64> & ids) {
    for (const auto id : ids) {
      if (!running.contains(id) && !pendingTransfers.contains(id)) continue;
      records[id].cancelled->store(true);
      records[id].pause->set(false);
      if (!running.contains(id)) finishJob(id, "cancelled");
      else queueStatus(rowOf(id), "cancelling");
    }
    saveQueue();
  };
  QObject::connect(cancelSelected, &QAction::triggered, &window, [&] { cancelJobs(selectedIds()); });
  QObject::connect(removeSelected, &QAction::triggered, &window, [&] {
    for (const auto id : selectedIds()) {
      if (running.contains(id) || statusOf(id) == "cancelling") continue;
      const int row = rowOf(id);
      if (row < 0) continue;
      records[id].cancelled->store(true);
      pendingTransfers.removeOne(id);
      reportResult(id, "cancelled");
      if (records[id].startAt) transfer::timed::forget(records[id]);
      records.remove(id);
      jobRows.remove(id);
      estimation.reset(id);
      totals.remove(id);
      queueModel->removeRow(row);
    }
    saveQueue();
    showTotals();
    scheduleCleanup();
    if (quitAfterQueue) checkQuit.start(0);
  });
  auto retry = [&](bool allFailed) {
    auto ids = allFailed ? jobRows.keys() : selectedIds();
    // Stable priority sorting must start in visible order, even for Retry all.
    std::sort(ids.begin(), ids.end(), [&](quint64 a, quint64 b) { return rowOf(a) < rowOf(b); });
    const auto retryBatch = nextJob + 1;
    for (const auto old : ids) {
      if (records.value(old).promised || records.value(old).relay.to) continue;
      const auto status = statusOf(old);
      if (!(allFailed ? status.startsWith("failed") : canRetry(status))) continue;
      const int row = rowOf(old);
      auto job = records.take(old);
      job.retries = 0;
      job.retryAt = job.firstFailure = 0;
      job.rules = std::make_shared<transfer::ConflictRules>();
      job.batch = retryBatch;
      job.conflictNumber = 0;
      job.manualRetry = true;
      job.started = 0;
      job.report.reset();
      job.historyAttempts = 0;
      job.historyBytes = std::make_shared<std::atomic<qint64>>(0);
      job.id = ++nextJob;  // never accept late samples from the previous attempt
      job.cancelled = std::make_shared<std::atomic<bool>>(false);
      const bool ftp = job.pause->ftp;
      job.pause = std::make_shared<transfer::Pause>();
      job.pause->ftp = ftp;
      job.pause->set(queuePaused);
      records.insert(job.id, job);
      noticesByJob.add(retryBatch, job.id);
      jobRows.insert(job.id, jobRows.take(old));
      queueModel->item(row, 0)->setData(QVariant::fromValue(job.id));
      queueModel->item(row, 6)->setToolTip({});
      queueCell(row, 3, job.size < 0 ? "unknown" : "0%");
      totals.add(job.id, job.size);
      queueStatus(row, queuePaused ? "paused" : "waiting");
      // Retries can span different sessions and directions. Dispatch independently.
      pendingTransfers.append(job.id);
    }
    sortPending();
    refreshActions();
    showTotals();
    if (!queuePaused) dispatch();
  };
  QObject::connect(timeSelected,&QAction::triggered,&window,[&] {
    auto ids=selectedIds();
    if (ids.size()!=1 || queueUnavailable) return;
    const auto id=ids.first();
    if (!pendingTransfers.contains(id) || running.contains(id)) return;
    const auto job=records.value(id);
    if (job.promised || job.editor || job.relay.to || job.interrupted) return;
    qint64 when=0;
    bool service=false;
    const auto action=transfer::timed::edit(&window,job,startClock(),when,service);
    if (action==transfer::timed::Cancel || !pendingTransfers.contains(id) || running.contains(id)) return;
    auto &target=records[id];
    bool ok=true;
    if (action==transfer::timed::Set) {
      ok=(!service || scheduleAgent::configure(true)) && transfer::timed::arm(target,when,service);
    } else {
      ok=transfer::timed::forget(target);
      target.pasted=target.confirm=true;
      if (action==transfer::timed::Now && !queuePaused) {
        target.pause->individual=false;
        target.pause->set(false);
      }
    }
    if (!ok || !persistQueue(false)) {
      target.pause->individual=true;
      target.pause->set(true);
      queueStatus(rowOf(id),"paused");
      QMessageBox::warning(&window,timeSelected->text(),FscText::tr("Could not save the start time."));
      return;
    }
    queueCell(rowOf(id),0,target.startAt?target.operation+" · "+transfer::timed::label(target):target.operation);
    queueStatus(rowOf(id),target.pause->pending()?"paused":"waiting");
    updateEstimate();
    if (!queuePaused) dispatch();
  });
  QObject::connect(verifySelected,&QAction::triggered,&window,[&] {
    const auto ids=selectedIds();
    if (busy() || ids.size()!=1) return;
    const auto id=ids.first();
    auto copy=records.value(id);
    if (copy.verification.isEmpty()) return;
    gTransferRunning=true;
    const auto release=qScopeGuard([&]{gTransferRunning=false; refreshActions();});
    copy.cancelled=std::make_shared<std::atomic<bool>>(false);
    const bool ok=transfer::verifyCopy(&window,copy);
    copy.operation=FscText::tr("Verify file contents");
    copy.verification=ok?FscText::tr("SHA-256 verified"):FscText::tr("Verification incomplete or mismatched");
    copy.started=QDateTime::currentMSecsSinceEpoch();
    copy.historyBytes=std::make_shared<std::atomic<qint64>>(0);
    copy.historyAttempts=1;
    const auto row=rowOf(id);
    if (row<0) return;
    history.finish(copy,queueModel->item(row,9)->text(),ok?"done":"failed: verification");
    records[id].verification=copy.verification;
    queueCell(row,0,records.value(id).operation+" · "+copy.verification);
    if (!copy.move && !copy.relay.move)
      queueStatus(row,ok?QString("done"):"partial: "+copy.verification);
    window.statusBar()->showMessage(copy.verification);
  });
  QObject::connect(retrySelected, &QAction::triggered, &window, [&] { retry(false); });
  QObject::connect(retryFailed, &QAction::triggered, &window, [&] { retry(true); });
  QObject::connect(queueView, &QTableView::customContextMenuRequested, &window, [=](QPoint point) {
    const auto index = queueView->indexAt(point);
    if (!index.isValid()) return;
    if (!queueView->selectionModel()->isSelected(index)) queueView->selectRow(index.row());
    auto * menu = new QMenu(queueView);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    menu->addAction(FscText::tr("Copy paths"), copyPaths, &QPushButton::click);
    for (const auto &group:selectionGroups) {
      bool first=true;
      for (auto *action:group) if (action->isEnabled()) {
        if (first) menu->addSeparator();
        first=false;
        menu->addAction(action);
      }
    }
    menu->popup(queueView->viewport()->mapToGlobal(point));
  });
  auto transferSite = [&]() -> QString {
    const int i = tabBar->currentIndex();
    return i >= 0 && i < int(tabSessions.size()) && tabSessions[i].session >= 0 ? tabSessions[i].siteId : QString();
  };
  auto bookmarkScope = [&](FilePanel * pane) -> QString {
    const auto id = transferSite();
    if (workspace::profileName(id).isEmpty()) return {};
    return QString::fromLatin1(id.toUtf8().toHex()) + (pane->isRemote() ? "/remote" : "/local");
  };
  auto recentScope=[&](FilePanel *pane) -> QString {
    if (!pane->isRemote()) return "local";
    const int index=tabBar->currentIndex();
    if (index<0 || index>=int(tabSessions.size())) return {};
    const auto &tab=tabSessions[index];
    if (tab.lost || !tab.sessionId || tab.sessionId!=engine::activeSessionId()) return {};
    return endpointKey(tab.endpoint,tab.siteId);
  };
  auto openedFile=[&](QString name){
    auto scope=recentScope(active);
    auto path=QDir(active->path()).filePath(name);
    return [scope,path]{recentTargets::add(scope,path,true);};
  };
  left->onDirectoryChange=[&](QString path){recentTargets::add(recentScope(left),path,false);};
  auto * toggleBookmarks = new QAction(FscText::tr("Bookmark bars"),&window);
  toggleBookmarks->setObjectName("toggleBookmarks");
  toggleBookmarks->setCheckable(true);
  toggleBookmarks->setChecked(QSettings().value("panel/showBookmarks",false).toBool());
  for (auto * pane : {left,right}) {
    auto * bar = new BookmarkBar(pane);
    static_cast<QVBoxLayout *>(pane->layout())->insertWidget(2,bar);
    bar->visit = [&,pane](QString path,QString scope) {
      if (scope!=bookmarkScope(pane)) return;
      pane->onActivated();
      pane->navigate(path);
    };
  }
  updateBookmarks = [&] {
    for (auto * pane : {left,right}) {
      auto * bar = static_cast<BookmarkBar *>(pane->findChild<QWidget *>("bookmarkBar"));
      bar->setVisible(toggleBookmarks->isChecked());
      if (!toggleBookmarks->isChecked()) continue;
      auto scope=bookmarkScope(pane);
      auto paths=bookmarkList();
      if (!scope.isEmpty()) paths+=bookmarkList(scope);
      bar->populate(scope,paths);
    }
  };
  QObject::connect(toggleBookmarks,&QAction::toggled,&window,[&](bool visible) {
    QSettings().setValue("panel/showBookmarks",visible);
    updateBookmarks();
  });
  auto submit = [&](const QStringList & paths, const QString & directory, bool download, bool upload,
                    bool move, bool editor = false, int session = 0,
                    const engine::TransferSettings * overrideSettings = nullptr,
                    std::function<QString(QString)> deliver = {},
                    const QMap<QString, engine::DirEntry> * copied = nullptr, const QString & finderTarget = {},
                    const transfer::ServerCopy * relay = nullptr, int boundTab = -1, bool forceConfirm=false, std::shared_ptr<QTemporaryDir> sharedFiles={}, const TabInfo *origin=nullptr, QWidget *sourceWindow=nullptr, const destinationNames::Plan *review=nullptr) {
    if (paths.isEmpty()) return;
    const auto settings = overrideSettings ? *overrideSettings :
      profileTransfers(!editor && (upload || download) ? transferSite() : QString());
    if ((download || upload) && !editor) session = origin ? origin->sessionId : boundTab >= 0 ? tabSessions[boundTab].sessionId : visibleSession();
    QMap<QString,QString> renamed;
    const bool percent=settings.namePolicy && settings.nameReplacement>=2 && !editor && !relay && !deliver && !move;
    if (!percent && !settings.targetName.empty() &&
        !destinationNames::resolve(paths,directory,u8(settings.targetName),!upload && !download,renamed)) {
      appMessage(&window,FscText::tr("Target name"),FscText::tr("Choose valid, distinct destination names that do not replace a source."));
      return;
    }
    QStringList sources=paths;
    QMap<QString,destinationNames::Item> mapped;
    if (review) {
      if (!review->approved || review->roots!=paths || review->base!=directory || busy() ||
          review->upload!=upload || review->download!=download ||
          ((download || upload) && (review->session!=session || engine::activeSessionId()!=session))) return;
      QList<destinationNames::Item> items;
      sources.clear();
      for (const auto &entry:review->rows) if (!entry.skipped) {
        items.append(entry);
        if (!entry.folder) {sources<<entry.source;mapped.insert(entry.source,entry);}
      }
      if (!transferSpace::fits(&window,review->required(items),directory,upload?session:0)) return;
      if (!review->createFolders(items)) {
        appMessage(&window,FscText::tr("Transfer preview"),FscText::tr("Destination changed. Review the transfer again."));
        return;
      }
    } else if (settings.namePolicy && !editor && !relay && !deliver && !move) {
      if (busy() || ((download || upload) && engine::activeSessionId()!=session)) return;
      destinationNames::Plan plan{settings,download,upload};
      plan.reserve(paths,directory);
      QList<destinationNames::Item> items;
      const auto failure=[&] {
        appMessage(&window,FscText::tr("Review destination names"),
          FscText::tr("Cannot safely map the selected paths. Check folders, links and name lengths."));
      };
      for (const auto &path:paths)
        if (!plan.scan(path,directory)) { failure(); return; }
      if (!plan.review(sourceWindow?sourceWindow:&window,items)) return;
      if (busy() || ((download || upload) && engine::activeSessionId()!=session) ||
          !transferSpace::fits(&window,plan.required(items),directory,upload?session:0) ||
          !plan.createFolders(items)) { failure(); return; }
      sources.clear();
      for (const auto &entry:items) if (!entry.folder) {
        sources<<entry.source;
        mapped.insert(entry.source,entry);
      }
    }
    Jobs jobs;
    const auto bundle=OperationHistory::group();
    quint64 undoGroup=0;
    for (const auto & path : sources) {
      const QFileInfo file(path);
      auto name = renamed.value(path,file.fileName());
      if (name.isEmpty() || name == "." || name == "..") continue;
      if ((download || upload) && !editor && !relay && !renamed.contains(path)) {
        if (settings.fileNameCase == 1) name = name.toUpper();
        if (settings.fileNameCase == 2) name = name.toLower();
      }
      const auto dest = mapped.contains(path)?mapped.value(path).target:u8(engine::joinPath(s8(directory), s8(name)));
      const QString op = editor ? "Edit-upload" : move ? "Move" : download ? "Download" : upload ? "Upload" : "Copy";
      const quint64 id = ++nextJob;
      if (move && !download && !upload && !relay && FileUndo::sameDevice(path,dest)) {
        if (!undoGroup) undoGroup=fileUndo.begin(FscText::tr("Move"),"local",FscText::tr("Local"),0);
        undoMoves.insert(id,undoGroup);
      }
      operationGroups.insert(id,bundle);
      jobs.push_back({id, session, path, dest, op, download, upload, move, editor, forceConfirm || gConfirmOverwrite, settings});
      bool folder = false;
      qint64 size = -1;
      if (!renamed.isEmpty()) {
        auto &job=jobs.back();
        job.settings.targetName.clear();
        job.settings.fileNameCase=0;
        if (!mapped.contains(path) && name!=file.fileName()) job.settings.targetName=name.toStdString();
        job.confirm=true;
      }
      jobs.back().pasted = copied != nullptr;
      if (download && copied) {
        const auto e = copied->value(path);
        folder = e.isDir;
        if (!folder) {
          size = e.size;
          jobs.back().modified = e.mtimeSecs;
        }
      } else if (download) {
        for (const auto & e : right->entries()) if (u8(e.name) == file.fileName()) {
          folder = e.isDir;
          if (!folder) size = e.size;
          if (!folder && !e.isLink) jobs.back().modified = e.mtimeSecs;
          break;
        }
      } else {
        folder = file.isDir();
        if (!folder && file.exists()) size = file.size();
        if (file.isFile() && !file.isSymLink()) jobs.back().modified = file.lastModified().toMSecsSinceEpoch();
      }
      if (mapped.contains(path)) {
        auto &job=jobs.back();
        const auto entry=mapped.value(path);
        if (review) {
          job.reviewed=std::make_shared<transfer::ReviewedConflict>(transfer::ReviewedConflict{
            entry.from,entry.to,entry.shown,entry.action,entry.target});
          if (move) job.settings.namePolicy=0;
        }
        const auto leaf=QFileInfo(dest).fileName();
        job.settings.fileNameCase=0;
        job.confirm=true;
        job.settings.targetName.clear();
        if (leaf!=file.fileName()) job.settings.targetName=leaf.toStdString();
        size=entry.size;
        if (download) job.modified=entry.modified?entry.modified+25569LL*86400LL:0;
      }
      if (relay) {
        auto & job = jobs.back();
        job.relay = *relay;
        job.relay.source = path;
        const auto mode = relay->settings.fileNameCase;
        job.relay.destination = QDir(directory).filePath(mode == 1 ? name.toUpper() : mode == 2 ? name.toLower() : name);
        if (relay->move) {
          job.relay.journal = moves.receipt(job.relay);
          job.confirm = true;
        }
        job.operation = relay->move ? "1/3 Download" : "1/2 Download";
        job.staging = std::make_shared<QTemporaryDir>(QDir::tempPath() + "/freescp-relay-XXXXXX");
        job.destination = job.staging->isValid() ? job.staging->filePath(name) : QString();
        job.settings = engine::TransferSettings();
        job.settings.speedLimitKB = settings.speedLimitKB;
        job.settings.mode = 0;
        job.settings.resume = 2;
      }
      if (sharedFiles) {
        jobs.back().staging=sharedFiles;
        jobs.back().promised=true; // never persist or replay a private, short-lived input
      }
      if (deliver) {
        jobs.back().promised = true;
        jobs.back().deliveryTarget = finderTarget;
        deliveries.insert(id, deliver);
      }
      jobs.back().batch = jobs.front().id;
      jobs.back().rules = jobs.front().rules;
      jobs.back().size = size;
      jobs.back().folder = folder;
      const int current = boundTab >= 0 ? boundTab : tabBar->currentIndex();
      const auto *source = origin ? origin :
          (current>=0 && current<int(tabSessions.size()) ? &tabSessions[current] : nullptr);
      if (!upload && !download && source) jobs.back().localTab = source->identity;
      if ((upload || download) && source) {
        jobs.back().site=source->siteId;
        jobs.back().endpoint=transfer::endpointId(source->endpoint);
        jobs.back().server=transfer::serverKey(source->endpoint);
        jobs.back().sftp=source->endpoint.protocol==engine::Protocol::Sftp;
        jobs.back().pause->ftp=source->endpoint.protocol==engine::Protocol::Ftp;
      }
      jobs.back().pause->set(queuePaused);
      records.insert(id, jobs.back());
      const int row = queueAdd(jobs.back(), size, folder);
      if (origin && session) {
        auto *cell=queueModel->item(row,9);
        cell->setIcon(tabColor::profileIcon(workspace::profileName(origin->siteId)));
        cell->setText(FscText::tr("%1 · Session %2").arg(origin->standardTitle).arg(session));
        cell->setToolTip(Qt::convertFromPlainText(cell->text()));
      } else if (boundTab >= 0 && !relay) {
        auto * connection = queueModel->item(row, 9);
        connection->setIcon(tabColor::profileIcon(workspace::profileName(tabSessions[boundTab].siteId)));
        connection->setText(FscText::tr("%1 · Session %2").arg(tabBar->tabText(boundTab)).arg(session));
        connection->setToolTip(Qt::convertFromPlainText(connection->text()));
      }
      queueModel->item(row, 0)->setData(QVariant::fromValue(id));
      jobRows.insert(id, queueModel->index(row, 0));
      queueStatus(row, queuePaused ? "paused" : "waiting");
    }
    if (jobs.empty()) return;
    showTotals();
    queueDock->show();
    for (const auto & job : jobs) {
      noticesByJob.add(jobs.front().id, job.id);
      pendingTransfers.append(job.id);
    }
    sortPending();
    refreshActions();
    if (!queuePaused) dispatch();
  };
  history.retryFiles=[&](QList<transfer::Job> requests) {
    if (queueUnavailable || busy()) return 0;
    QStringList paths;
    for (const auto &job:requests) paths<<job.source+" → "+job.destination;
    QMessageBox confirm(QMessageBox::Question,FscText::tr("Retry transfers"),
      FscText::tr("Check the original connection and paths. Moves remove the source after success."),
      QMessageBox::Yes|QMessageBox::Cancel,&window);
    confirm.setObjectName("confirmReportRetry");
    confirm.setInformativeText(paths.first());
    confirm.setDetailedText(paths.join("\n"));
    confirm.setTextFormat(Qt::PlainText);
    confirm.setDefaultButton(QMessageBox::Cancel);
    if (confirm.exec()!=QMessageBox::Yes || busy()) return 0;
    quint64 batch=0;
    int queued=0;
    for (auto job:requests) {
      if (job.download || job.upload) {
        const auto index=tabBar->currentIndex();
        if (index<0 || index>=int(tabSessions.size()) || !engine::remoteConnected()) continue;
        const auto &tab=tabSessions[index];
        if (job.endpoint.isEmpty() || job.endpoint!=transfer::endpointId(tab.endpoint) ||
            job.site!=tab.siteId || !visibleSession() || visibleSession()!=engine::activeSessionId()) continue;
        job.session=visibleSession();
        job.server=transfer::serverKey(tab.endpoint);
        job.sftp=tab.endpoint.protocol==engine::Protocol::Sftp;
        job.pause->ftp=tab.endpoint.protocol==engine::Protocol::Ftp;
      }
      if (std::any_of(records.cbegin(),records.cend(),[&](const auto &other) {
          return (pendingTransfers.contains(other.id) || running.contains(other.id)) &&
              (job.conflicts(other) || (other.reportOrigin==job.reportOrigin && other.source==job.source));
        })) continue;
      if (!preflight(job).isEmpty()) continue;
      job.id=++nextJob;
      if (!batch) batch=job.id;
      job.batch=batch;
      job.pause->set(queuePaused);
      records.insert(job.id,job);
      pendingTransfers.append(job.id);
      noticesByJob.add(batch,job.id);
      const auto row=queueAdd(job,job.size,false);
      queueModel->item(row,0)->setData(QVariant::fromValue(job.id));
      jobRows.insert(job.id,queueModel->index(row,0));
      queueStatus(row,queuePaused?"paused":"waiting");
      ++queued;
    }
    if (queued) {
      queueDock->show();
      sortPending();
      saveQueue();
      refreshActions();
      if (!queuePaused) dispatch();
    }
    return queued;
  };
  auto queueOffline=[&](transfer::Job job) {
    if (queueUnavailable || !job.deferred || !offline::profile(job)) return false;
    job.id=++nextJob;
    if (queuePaused) {job.pause->set(true);job.scheduledHold=true;}
    records.insert(job.id,job);pendingTransfers.append(job.id);
    const int r=queueAdd(job,job.size,false);
    queueModel->item(r,0)->setData(QVariant::fromValue(job.id));
    jobRows.insert(job.id,queueModel->index(r,0));
    queueStatus(r,offlineStatus(job));
    if (job.startAt) queueCell(r,0,job.operation+" · "+transfer::timed::label(job));
    if (!persistQueue(true)) {
      transfer::timed::forget(job);pendingTransfers.removeOne(job.id);
      records.remove(job.id);jobRows.remove(job.id);totals.remove(job.id);queueModel->removeRow(r);
      return false;
    }
    noticesByJob.add(job.id,job.id);
    showTotals();queueDock->show();refreshActions();
    return true;
  };
  auto startTransfer = [&](FilePanel * from, FilePanel * to, const QStringList & files, bool move,
                           const engine::TransferSettings * selected = nullptr) {
    if (from->isRemote() && to->isRemote()) return;
    QStringList paths;
    for (const auto & file : files) paths << u8(engine::joinPath(s8(from->path()), s8(file)));
    submit(paths, to->path(), from->isRemote(), to->isRemote(), move, false, 0, selected);
  };
  left->onDropFiles = [&](FilePanel * src, const QStringList & f) { startTransfer(src, left, f, false); };
  right->onDropFiles = [&](FilePanel * src, const QStringList & f) { startTransfer(src, right, f, false); };
  auto importFiles = [&](FilePanel * dest, const QStringList & paths) {
    submit(paths, dest->path(), false, dest->isRemote(), false);
  };
  left->onDropExternal = importFiles; right->onDropExternal = importFiles;
#ifdef Q_OS_MACOS
  auto finderDelivery = [&]() -> finder::Receive {
    const auto session = visibleSession();
    const auto source = right->path();
    auto settings = profileTransfers(transferSite());
    settings.fileNameCase = 0; // Finder has already chosen the destination names.
    QPointer<QWidget> guard(&window);
    return [&, guard, session, source, settings](QString name, QString dest, finder::Result result) {
        if (!guard || session != visibleSession() || source != right->path() ||
            !QDir::isAbsolutePath(dest) || name.isEmpty() || name == "." || name == ".." || name.contains('/')) {
          result(false);
          return;
        }
        // Stage beside the target. Publish the complete item atomically, without replacing a raced destination.
        auto stage = std::make_shared<QTemporaryDir>(QFileInfo(dest).path() + "/.freescp-XXXXXX");
        if (!stage->isValid()) { result(false); return; }
        submit({u8(engine::joinPath(s8(source), s8(name)))}, stage->path(), true, false, false, false, 0, &settings,
          [stage, name, dest, result](QString status) {
            if (status == "done" && renamex_np(QFile::encodeName(stage->filePath(name)),
                                               QFile::encodeName(dest), RENAME_EXCL) != 0)
              status = "failed: " + FscText::tr("Finder destination unavailable");
            result(status == "done");
            return status;
          }, nullptr, dest);
      };
  };
  for (auto *pane:{left,right}) pane->onLocalDrag = [pane](const QStringList &names,std::function<void()> ended) {
    QSet<QString> folders;
    for (const auto &entry:pane->entries()) if (entry.isDir) folders.insert(u8(entry.name));
    return finder::drag(pane,names,folders,{},std::move(ended),pane->path());
  };
  right->onPromiseDrag = [&](const QStringList & names, std::function<void()> ended) {
    QSet<QString> folders;
    for (const auto & entry : right->entries()) if (entry.isDir) folders.insert(u8(entry.name));
    return finder::drag(right, names, folders, finderDelivery(), std::move(ended));
  };
#endif

  // A remote directory that cannot be opened is an error the user sees (WinSCP does the same),
  // not an empty panel.
  auto listError = [&](const QString & msg) {
    window.statusBar()->showMessage(FscText::tr("Error listing directory"));
    log("Error listing directory: " + msg);
    // not from inside the panel's own navigation: it would overwrite the listing we come back with
    if (engine::sessionLost() && !reconnecting) { QTimer::singleShot(0, &window, [&, msg]{ afterEngine(&window, [&, msg]{ offerReconnect(msg); }); }); return; }
    appMessage(&window, FscText::tr("Error"), msg);
  };
  left->onListError = listError; right->onListError = listError;

  // Edit-and-watch: a remote file opened in an (external) editor is downloaded to temp and watched;
  // saving re-uploads it automatically — the classic WinSCP "edit remote in your editor" magic.
  auto * watcher = new QFileSystemWatcher(&window);
  auto * watchRemoteDir = new QHash<QString, QString>;   // localTempPath -> remote dir
  auto * watchSession = new QHash<QString, int>;         // localTempPath -> the session (tab) it came from
  auto reupload = [&, watcher, watchRemoteDir, watchSession](const QString & localPath) {
    auto it = watchRemoteDir->find(localPath);
    if (it == watchRemoteDir->end()) return;
    // the same path may exist on the server of another tab: never upload there
    if (watchSession->value(localPath) != visibleSession())
    {
      window.statusBar()->showMessage(FscText::tr("Not uploaded: ") + QFileInfo(localPath).fileName() + " belongs to another session. Switch to its tab and save again.");
      if (QFileInfo::exists(localPath) && !watcher->files().contains(localPath)) watcher->addPath(localPath);
      return;
    }
    const auto current=editguard::version(localPath,false);
    if (current.size()==64 && current!=watchedVersion.value(localPath))
      submit({localPath}, it.value(), false, true, false, true, watchSession->value(localPath));   // shows in the transfer queue
    if (QFileInfo::exists(localPath) && !watcher->files().contains(localPath)) watcher->addPath(localPath);  // editors that save-by-rename drop the watch
  };
  QObject::connect(watcher, &QFileSystemWatcher::fileChanged, &window, [&window, reupload](const QString & p) { afterEngine(&window, [reupload, p] { reupload(p); }); });

  // Host-key verification: show the engine's message (fingerprint) + Yes/No instead of auto-accepting.
  // Questions of a login: above all the server's identity (an SSH host key that is not cached or
  // has changed, an untrusted TLS certificate), with WinSCP's buttons. Nothing is trusted unasked.
  engine::setQueryCallback([&](const engine::ServerQuery & q) -> int {
    return askServerQuery(&window, q);
  });

  // Authentication prompts the stored credentials could not answer: a missing or rejected password,
  // a key passphrase, keyboard-interactive / two-factor challenges, proxy credentials.
  engine::setPromptCallback([&](const engine::PromptRequest & rq, std::vector<std::string> & answers) -> bool {
    return showAuthPrompt(&window, rq, answers);
  });

  // While the engine works on this thread (connecting, listing a directory, ...) it calls this
  // about every 100 ms: the windows repaint instead of freezing. Input is held back - except while
  // the Connecting window is up: it is application-modal, so only it (its Cancel) and the prompts
  // opened on top of it take input. Nothing that runs here may call the engine (see afterEngine).
  engine::setGuiPump([] {
    QCoreApplication::processEvents(gConnectWindow != nullptr ? QEventLoop::AllEvents : QEventLoop::ExcludeUserInputEvents);
  });

  //--- session tabs -------------------------------------------------------
  static int curTab = -1;        // previously-active tab (for save-on-switch)
  QObject::connect(tabBar, &QTabBar::tabMoved, [&](int from, int to) {
    const auto session = tabSessions.at(from);
    tabSessions.erase(tabSessions.begin() + from);
    tabSessions.insert(tabSessions.begin() + to, session);
    // Qt moves the tab data itself before emitting currentChanged.
    if (curTab == from) curTab = to;
    else if (from < curTab && curTab <= to) --curTab;
    else if (to <= curTab && curTab < from) ++curTab;
  });
  auto saveRemotePaths = [&] {
    const auto data = tabBar->tabData(curTab).toStringList();
    tabBar->setTabData(curTab, QStringList{ right->path(), left->path(), data.value(2), data.value(3) });
  };
  auto addSessionTab = [&](const QString & label, const engine::ConnectOptions & o) {
    tabSwitching = true;
    int i = tabBar->addTab(label);
    QString symbol;
    const auto color = tabColor::saved(u8(o.siteId), symbol);
    tabSessions.push_back({engine::activeSession(), label, u8(o.siteId), color, symbol,
                           {o.host, o.user, o.port, o.protocol, o.tls, o.ftpExplicitTls}, engine::activeSessionId()});
    tabSessions.back().localHistory=left->history;
    tabSessions.back().otherHistory=right->history;
    tabBar->refreshIcon(i);
    const auto profile = directorySync::Profile::remote(o, protocolName(o.protocol));
    tabBar->setTabData(i, QStringList{ right->path(), left->path(), profile.key, profile.endpoint });
    tabBar->setCurrentIndex(i);
    curTab = i;
    tabRow->setVisible(true);
    tabSwitching = false;
    updateProduction();
  };
  // Switch panels to reflect tab i (assumes engine session i is/should be active).
  auto activateTab = [&](int i) {
    if (i<0 || i>=int(tabSessions.size())) return;
    left->useHistory(tabSessions[i].localHistory);
    right->useHistory(tabSessions[i].otherHistory);
    QStringList st = tabBar->tabData(i).toStringList();
    const int session = (i >= 0 && i < (int)tabSessions.size()) ? tabSessions[i].session : -1;
    if (session < 0)
    {
      auto usableLocalDir = [](const QString & path) {
        const QFileInfo info(path);
        return info.isDir() && info.isReadable();
      };
      QString localPath = st.value(0), otherLocalPath = st.value(1);
      if (!usableLocalDir(localPath)) localPath = u8(engine::homeDir());
      if (!usableLocalDir(otherLocalPath)) otherLocalPath = u8(engine::homeDir());
      left->setLocal(); right->setLocal();
      left->navigate(localPath);
      right->navigate(otherLocalPath);
      tabBar->setTabData(i, QStringList{ localPath, otherLocalPath });
      curTab = i;
      readSessionStatus(); refreshPanelRoles();
      return;
    }
    stopInactive(tabSessions[i].sessionId);
    if (tabSessions[i].directoryChanged) tabBar->setTabToolTip(i,{});
    tabSessions[i].directoryChanged=false;
    tabBar->update();
    engine::switchSession(session);
    right->setRemote(tabSessions[i].standardTitle,endpointKey(tabSessions[i].endpoint,tabSessions[i].siteId));
    if (engine::sessionLost())
    {
      // lost while in the background (marked by the upkeep timer): Reconnect first, back into the
      // tab's own directory - listing it now would only fail
      if (st.size() >= 2 && !st[1].isEmpty()) left->navigate(st[1]);
      curTab = i;
      tabSessions[i].retry.dismissed=true;
      readSessionStatus(); refreshPanelRoles();
      const QString dir = st.value(0);
      const int id=tabSessions[i].sessionId;
      QTimer::singleShot(0, &window, [&, dir, id] { afterEngine(&window, [&, dir, id] {
        const int current=tabBar->currentIndex();
        if (current>=0 && tabSessions.at(current).sessionId==id && engine::activeSessionId()==id)
          offerReconnect(QString(), dir);
      }); });
      return;
    }
    if (st.size() >= 1 && !st[0].isEmpty()) right->navigate(st[0]);
    if (st.size() >= 2 && !st[1].isEmpty()) left->navigate(st[1]);
    curTab = i;
    readSessionStatus(); refreshPanelRoles();
  };
  QObject::connect(tabBar, &QTabBar::currentChanged, [&](int i) {
    if (tabSwitching || i < 0 || i == curTab) return;
    // Only isolated workers can release the foreground connection.
    if (gTransferRunning.load() && !queueNavigation && curTab >= 0 && curTab < tabBar->count() && i != curTab)
    {
      tabSwitching = true; tabBar->setCurrentIndex(curTab); tabSwitching = false;
      window.statusBar()->showMessage(FscText::tr("Transfer in progress\xE2\x80\xA6 the tab can be changed when it has finished"));
      return;
    }
    if (curTab >= 0 && curTab < tabBar->count())                         // save outgoing tab's paths
    {
      if (tabSessions[curTab].session < 0)
        tabBar->setTabData(curTab, QStringList{ left->path(), right->path() }); // [left, right]
      else
      {
        saveRemotePaths();
      }
    }
    tabSwitching = true; activateTab(i); tabSwitching = false;
  });
  struct ClosedTab {
    bool local;
    QString siteId, title, color, leftPath, rightPath;
    Endpoint endpoint;
  };
  std::vector<ClosedTab> closedTabs;
  auto * reopen = new QAction(FscText::tr("Reopen Closed Tab"), &window);
  reopen->setObjectName("reopenTab");
  reopen->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T));
  shortcuts::bind("reopen",FscText::tr("Reopen tab"),reopen);
  reopen->setEnabled(false);
  window.addAction(reopen);
  auto openJobs = [&] {
    auto ids = running.values();
    for (auto id : pendingTransfers) if (!running.contains(id)) ids.append(id);
    return ids;
  };
  // A primary transfer can hold the engine lock, and a paused FTP worker
  // can hold the socket pump. Never wait on either from the UI thread.
  auto settleTabs = [&] {
    if (draining && !queueNavigation) return; // worker completion or resume schedules cleanup
    if (scheduling || engine::insideEngine() || (gTransferRunning.load() && !draining)) {
      closeTimer.start(150);
      return;
    }
    QSet<int> retired = backgroundSessions;
    for (auto id : openJobs()) {
      const auto & job = records[id];
      retired.remove(job.session);
      retired.remove(job.relay.from);
      retired.remove(job.relay.to);
    }
    for (int id : retired) {
      backgroundSessions.remove(id);
      companionSessions.remove(id);
      serialFtp.remove(id);
      while (availableHandles.contains(id)) engine::closeParallelConnection(availableHandles.take(id));
      const int index = engine::sessionIndex(id);
      if (index < 0) continue;
      engine::closeSession(index);
      for (auto & tab : tabSessions) if (tab.session > index) --tab.session;
    }
    if (pendingActivation) {
      pendingActivation = false;
      right->setEnabled(true);
      if (curTab >= 0) activateTab(curTab);
      else {
        right->setLocal();
        right->navigate(u8(engine::homeDir()));
        readSessionStatus();
        refreshPanelRoles();
      }
    }
  };
  QObject::connect(&closeTimer, &QTimer::timeout, &window, settleTabs);
  auto closeTabs = [&](QList<int> targets) {
    if (targets.isEmpty() || (!draining && busy()) || scheduling || tabSwitching) return;
    QSet<int> sessions;
    QSet<quint64> localTabs;
    for (int i : targets) {
      if (i < 0 || i >= tabBar->count()) return;
      if (tabSessions[i].pinned &&
          QMessageBox::question(&window, FscText::tr("Close Pinned Tab"), FscText::tr("Close the pinned tab “") + tabBar->tabText(i) + "”?",
                                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
        return;
      if (tabSessions[i].sessionId) sessions.insert(tabSessions[i].sessionId);
      localTabs.insert(tabSessions[i].identity);
    }
    QList<quint64> affected;
    for (auto id : openJobs()) {
      const auto job = records.value(id);
      if (sessions.contains(job.session) || sessions.contains(job.relay.from) || sessions.contains(job.relay.to) || localTabs.contains(job.localTab)) affected.append(id);
    }
    if (!affected.isEmpty()) {
      QMessageBox box(QMessageBox::Question, FscText::tr("Close Tabs"),
          FscText::tr("Open transfers in the selected tabs: %1").arg(affected.size()), QMessageBox::NoButton, &window);
      auto * keep = box.addButton(FscText::tr("Keep tabs open"), QMessageBox::RejectRole);
      auto * run = box.addButton(FscText::tr("Continue in background"), QMessageBox::AcceptRole);
      auto * stop = box.addButton(FscText::tr("Cancel transfers and close"), QMessageBox::DestructiveRole);
      box.setDefaultButton(keep);
      box.setEscapeButton(keep);
      box.exec();
      if (box.clickedButton() == stop) cancelJobs(affected);
      else if (box.clickedButton() != run) return;
    }
    QScopedValueRollback<bool> guard(tabSwitching, true);
    for (int id : sessions) stopInactive(id);
    backgroundSessions.unite(sessions);
    const auto historyStart = closedTabs.size();
    const int activeTab = curTab;
    std::sort(targets.begin(), targets.end(), std::greater<int>());
    for (int i : targets) {
      const QStringList oldPaths = tabBar->tabData(i).toStringList();
      const bool localTab = tabSessions[i].session < 0;
      const QString oldLocal = (i == curTab && !pendingActivation) ? left->path() : (localTab ? oldPaths.value(0) : oldPaths.value(1));
      const auto & tab = tabSessions[i];
      const auto oldRight = i == curTab && !pendingActivation ? right->path() : oldPaths.value(localTab ? 1 : 0);
      closedTabs.push_back({localTab, tab.siteId, tabBar->tabText(i), tab.color, oldLocal, oldRight, tab.endpoint});
      reopen->setEnabled(true);
      for (auto history:{tab.localHistory,tab.otherHistory}) if (history && history->measurement) {
        history->measurement->cancel();
        history->measurement.reset();
      }
      if (!localTab) rememberTab(i);
      if (terminals) terminals->detach(tabSessions[i].sessionId);
      tabBar->removeTab(i);
      tabSessions.erase(tabSessions.begin() + i);
      if (curTab == i) { curTab = -1; pendingActivation = true; }
      else if (i < curTab) --curTab;
    }
    // Preserve the active tab as the first one to reopen after a bulk close.
    const auto position = targets.indexOf(activeTab);
    if (position >= 0) {
      auto entry = closedTabs.begin() + historyStart + position;
      std::rotate(entry, entry + 1, closedTabs.end());
    }
    if (!tabBar->count()) {
      tabRow->hide();
      actDisconnect->setEnabled(false);
      window.setWindowTitle(FscText::tr("FreeSCP"));
    } else {
      if (curTab < 0) curTab = qMin(targets.last(), tabBar->count() - 1);
      tabBar->setCurrentIndex(curTab);
    }
    if (pendingActivation && draining && !queueNavigation) right->setEnabled(false);
    settleTabs();
  };
  auto closeTab = [&](int i) { closeTabs({i}); };
  QObject::connect(tabBar, &QTabBar::tabCloseRequested, [&](int i) { closeTab(i); });

  auto addLocalTab = [&] {
    if (!queueNavigation && busy()) return;
    const QString home = u8(engine::homeDir());
    const QString newLeftPath = left->isRemote() ? home : left->path();
    const QString newRightPath = right->isRemote() ? home : right->path();
    if (curTab >= 0 && curTab < tabBar->count())
    {
      if (tabSessions[curTab].session < 0) tabBar->setTabData(curTab, QStringList{ left->path(), right->path() });
      else
      {
        saveRemotePaths();
      }
    }
    tabSwitching = true;
    const int i = tabBar->addTab(FscText::tr("Local"));
    tabSessions.push_back({-1, "Local", {}, {}, {}, {}});
    left->useHistory(tabSessions.back().localHistory);
    right->useHistory(tabSessions.back().otherHistory);
    tabBar->setTabData(i, QStringList{ newLeftPath, newRightPath }); // [left, right]
    tabBar->setCurrentIndex(i);
    curTab = i;
    tabRow->setVisible(true);
    left->setLocal(); right->setLocal();
    left->navigate(newLeftPath);
    right->navigate(newRightPath);
    updateBookmarks();
    tabSwitching = false;
  };
  //--- operations ---------------------------------------------------------
  // After a successful connect (interactive or scripted): show the session in the remote panel.
  bool restoringSession=false;
  std::function<void(const engine::ConnectOptions &)> refreshOpenedStorage;
  auto sessionOpened = [&](const engine::ConnectOptions & o, const engine::ConnectResult & r,bool explicitPair=false) {
    left->useHistory(std::make_shared<FilePanel::Navigation>());
    right->useHistory(std::make_shared<FilePanel::Navigation>());
    const auto last=explicitPair ? QStringList{} : siteFoldersForOpen(o);
    if (!o.siteId.empty()) {
      auto id=u8(o.siteId)+"@"+transfer::endpointId(Endpoint{o.host,o.user,o.port,o.protocol,o.tls,o.ftpExplicitTls});
      left->history->origin=right->history->origin=id;
      right->history->preferBlocks=o.protocol==engine::Protocol::Scp;
      if (o.refreshStorageOnOpen && o.storageAgeHours>0) {
        right->history->storageHistory.enabledTarget=id;
        right->history->fixedStorageRoot=u8(o.storageRoot);
      }
    }
    right->setRemote(QString("%1@%2").arg(u8(o.user), u8(o.host)),
        endpointKey({o.host,o.user,o.port,o.protocol,o.tls,o.ftpExplicitTls},u8(o.siteId)));
    remoteHome = u8(r.currentDir);
    if (!restoringSession) recentSites::remember(u8(o.siteId));
    connOpts = o;
    connHost = u8(o.host); connUser = u8(o.user); connPort = o.port;
    connSsh = (o.protocol == engine::Protocol::Sftp || o.protocol == engine::Protocol::Scp);
    // Open the remembered directory directly. Publishing home first puts it in
    // the new tab's history and starts callbacks for the wrong directory.
    QString ignored;
    const auto remote=last.value(1),local=last.value(0);
    const auto configured=u8(o.remoteDir);
    auto openRemote=[&](const QString &path){return !path.isEmpty() && right->navigate(path,&ignored);};
    if (!openRemote(remote) && (configured==remote || !openRemote(configured)))
      right->navigate(remoteHome);
    auto openLocal=[&](const QString &path){return !path.isEmpty() && left->navigate(path,&ignored);};
    if (!openLocal(local) && !openLocal(u8(o.localDir))) {
      if (!local.isEmpty() || !o.localDir.empty() || !openLocal(left->path()))
        openLocal(u8(engine::homeDir()));
    }
    right->onActivated();
    actDisconnect->setEnabled(true);
#ifndef Q_OS_MACOS
    window.setWindowTitle(FscText::tr("%1@%2 \xE2\x80\x94 FreeSCP").arg(u8(o.user), u8(o.host)));
#endif
    QString route = routeSummary(o);
    log("Connected" + (route.isEmpty() ? QString() : " (" + route + ")") + ".");
    addSessionTab(QString("%1@%2").arg(u8(o.user), u8(o.host)), o);
    readSessionStatus(); refreshPanelRoles();
    if (refreshOpenedStorage) refreshOpenedStorage(o);
  };
  auto connectWith = [&](engine::ConnectOptions o,bool explicitPair=false) -> bool {
    window.statusBar()->showMessage(FscText::tr("Connecting\xE2\x80\xA6"));
    QString route = routeSummary(o);
    log(QString("Connecting to %1:%2%3 \xE2\x80\xA6").arg(u8(o.host)).arg(o.port).arg(route.isEmpty() ? QString() : " via " + route));
    QApplication::processEvents();
    // Remember where the current tab is before another session takes over the panels (it used to
    // come back at the directory it was opened in, not the one the user had navigated to).
    if (curTab >= 0 && curTab < tabBar->count()) {
      if (tabSessions[curTab].session < 0) tabBar->setTabData(curTab, QStringList{left->path(), right->path()});
      else saveRemotePaths();
    }
    engine::ConnectResult r = connectShowing(o, false);
    // A laptop waking up, a VPN/Wi-Fi route being installed, or a network interface changing
    // can make the first connect return ENETUNREACH/"No route to host" even though the host is
    // available a moment later. Do not make the user restart the login flow for that transient
    // condition; retry a few times, but leave authentication and other server errors untouched.
    auto transientNetworkError = [](const std::string & e) {
      const QString s = QString::fromUtf8(e.c_str()).toLower();
      return s.contains("no route to host") || s.contains("network is unreachable") ||
             s.contains("host is down") || s.contains("connection timed out");
    };
    for (int attempt = 1; !r.ok && !r.cancelled && !lanTimeout && attempt < 3 && transientNetworkError(r.error); ++attempt)
    {
      window.statusBar()->showMessage(FscText::tr("Network route not ready; retrying (%1/2)…").arg(attempt));
      QEventLoop wait;
      QTimer::singleShot(500, &wait, &QEventLoop::quit);
      wait.exec();
      r = connectShowing(o, false);
    }
    while (lanTimeout && !r.ok && !r.cancelled && !uiScripted()) {
      QMessageBox message(QMessageBox::Warning,FscText::tr("Login"),u8(r.error),
                          QMessageBox::Retry|QMessageBox::Cancel,&window);
      message.setTextFormat(Qt::PlainText);
      message.setDefaultButton(QMessageBox::Cancel);
      if (message.exec()!=QMessageBox::Retry || engine::credentialsLocked) r.cancelled=true;
      else r=connectShowing(o,false);
    }
    if (!r.ok && !r.cancelled && o.protocol==engine::Protocol::S3 && !uiScripted() &&
        (u8(r.error).contains("expired",Qt::CaseInsensitive) || u8(r.error).contains("token",Qt::CaseInsensitive))) {
      bool retry=false;
      const auto fresh=QInputDialog::getText(&window,FscText::tr("S3 session token"),
        FscText::tr("Enter a new session token for %1 or cancel.").arg(u8(o.host)),
        QLineEdit::Password,QString(),&retry);
      if (retry && !fresh.isEmpty()) {
        o.s3Token=s8(fresh);
        r=connectShowing(o,false);
      } else r.cancelled=true;
    }
    if (r.cancelled)
    {
      log("Connection cancelled.");
      window.statusBar()->showMessage(FscText::tr("Connection cancelled"));
      return false;
    }
    if (!r.ok)
    {
      log("FAILED: " + u8(r.error));
      logDock->show();
      appMessage(&window, FscText::tr("Login"), u8(r.error));
      window.statusBar()->showMessage(FscText::tr("Connection failed"));
      return false;
    }
    window.statusBar()->clearMessage();
    sessionOpened(o, r,explicitPair);
    return true;
  };
  QObject::connect(reopen, &QAction::triggered, &window, [&] {
    if (closedTabs.empty() || busy()) return;
    static bool restoring = false;
    if (restoring) return;
    QScopedValueRollback<bool> guard(restoring, true);
    const auto entry = closedTabs.back();
    if (entry.local) {
      addLocalTab();
      if (QFileInfo(entry.leftPath).isDir()) left->navigate(entry.leftPath);
      if (QFileInfo(entry.rightPath).isDir()) right->navigate(entry.rightPath);
      tabBar->setTabData(curTab, QStringList{left->path(), right->path()});
    } else {
      engine::ConnectOptions o;
      secrets::askAgain();
      const auto site = workspace::profileName(entry.siteId);
      if (site.isEmpty()) {
        const auto & e = entry.endpoint;
        o.host = e.host;
        o.user = e.user;
        o.port = e.port;
        o.protocol = e.protocol;
        o.tls = e.tls;
        o.ftpExplicitTls = e.explicitTls;
        const auto login = showLoginDialog(&window, &o, siteStatus());
        if (!login.ok || !login.sites.isEmpty() || login.o.host.empty()) return;
        o = login.o;
      } else {
        if (!loadSite(site,o)) return;
        o.forwardAgent=false;
      }
      o.localDir = s8(entry.leftPath);
      o.remoteDir = s8(entry.rightPath);
      if (!connectWith(o,true)) return;
    }
    setTabTitle(curTab, entry.title);
    tabSessions[curTab].color = entry.color;
    tabBar->refreshIcon(curTab);
    tabBar->update();
    closedTabs.pop_back();
    reopen->setEnabled(!closedTabs.empty());
  });
  auto describeTab = [&](int i) {
    const auto & tab = tabSessions.at(i);
    const auto paths = tabBar->tabData(i).toStringList();
    const bool local = tab.session < 0;
    const auto title = tabBar->tabText(i);
    return workspace::Tab{tab.siteId, title == tab.standardTitle ? QString() : title, tab.color,
                          i == curTab ? left->path() : paths.value(local ? 0 : 1),
                          i == curTab ? right->path() : paths.value(local ? 1 : 0),
                          local, tab.pinned, i == curTab};
  };
  std::function<int(workspace::Layout &)> addWindows;
  std::function<void(const workspace::Layout &,QProgressDialog *,bool)> restoreWindows;
  bool replacingLayout=false;
  workspace::Layout lastClosingLayout;
  int lastClosingSkipped=0;
  auto saveWorkspace = [&] {
    if (busy()) return;
    bool ok = false;
    const auto name = QInputDialog::getText(&window, "Save Workspace", "Workspace name:",
                                             QLineEdit::Normal, {}, &ok).trimmed();
    if (!ok) return;
    if (!workspace::validName(name)) {
      appMessage(&window, FscText::tr("Workspace"), FscText::tr("Enter a name without path separators."));
      return;
    }
    QSettings settings;
    const auto key = "workspaces/" + name;
    if (settings.contains(key) && QMessageBox::question(&window, FscText::tr("Replace Workspace"),
        FscText::tr("Replace the saved workspace?"), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes)
      return;

    // Collect all decisions before creating profiles. Cancelling any prompt is harmless.
    workspace::Layout layout;
    QMap<int, QString> create;
    for (int i = 0; i < tabBar->count(); ++i) {
      auto t = describeTab(i);
      if (!t.local && workspace::profileName(t.profile).isEmpty()) {
        QMessageBox box(QMessageBox::Question, "Unsaved Connection",
                        "Create a profile for “" + tabBar->tabText(i) + "” or skip this tab?",
                        QMessageBox::Cancel, &window);
        auto * add = box.addButton(FscText::tr("Create Profile"), QMessageBox::AcceptRole);
        auto * skip = box.addButton(FscText::tr("Skip Tab"), QMessageBox::ActionRole);
        box.setDefaultButton(QMessageBox::Cancel);
        box.exec();
        if (box.clickedButton() == skip) continue;
        if (box.clickedButton() != add) return;
        const auto profile = QInputDialog::getText(&window, "Create Profile", "New profile name:",
                                                    QLineEdit::Normal, {}, &ok).trimmed();
        if (!ok) return;
        if (!workspace::validName(profile) || savedSiteNames().contains(profile, Qt::CaseInsensitive) ||
            QStringList(create.values()).contains(profile, Qt::CaseInsensitive)) {
          appMessage(&window, FscText::tr("Workspace"), FscText::tr("Choose a new profile name without path separators."));
          return;
        }
        create.insert(i, profile);
        t.profile.clear();
      }
      layout.append(t);
    }
    auto skipped=addWindows(layout);
    if (skipped && QMessageBox::question(&window,FscText::tr("Workspace"),
        FscText::tr("Skip %1 unsaved connection(s) in additional windows?").arg(skipped),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    if (layout.isEmpty()) return;
    QStringList created;
    auto pending = create.cbegin();
    for (auto & t : layout) {
      if (t.local || !t.profile.isEmpty()) continue;
      engine::ConnectOptions o;
      if (!engine::connectedSession(tabSessions[pending.key()].session, &o) || !saveSite(pending.value(), o)) {
        for (const auto & n : created) deleteSite(n);
        appMessage(&window, FscText::tr("Workspace"), FscText::tr("Could not create the connection profile."));
        return;
      }
      created.append(pending.value());
      t.profile = settings.value("sites/" + pending.value() + "/siteId").toString();
      ++pending;
    }
    settings.setValue(key, workspace::encode(layout));
    settings.sync();
    if (settings.status() != QSettings::NoError) {
      appMessage(&window, FscText::tr("Workspace"), FscText::tr("Could not save the workspace."));
      return;
    }
    for (auto it = create.cbegin(); it != create.cend(); ++it)
      tabSessions[it.key()].siteId = settings.value("sites/" + it.value() + "/siteId").toString();
  };
  auto restoreFlat = [&](const workspace::Layout & layout, QProgressDialog * progress = nullptr) {
    QScopedValueRollback<bool> restoring(restoringSession,progress!=nullptr);
    QStringList issues;
    int activeIndex = -1;
    secrets::askAgain();
    int number = 0;
    for (const auto & t : layout) {
      if (progress) {
        progress->setValue(number);
        progress->setLabelText(FscText::tr("Restoring tab %1 of %2").arg(number + 1).arg(layout.size()));
        QApplication::processEvents();
        if (progress->wasCanceled()) break;
      }
      ++number;
      const auto name = workspace::profileName(t.profile);
      const auto prefix = QString("Tab %1 %2: ").arg(number).arg(t.title.isEmpty() ? name : t.title);
      if (t.local) {
        addLocalTab();
        if (QFileInfo(t.left).isDir()) left->navigate(t.left);
        if (QFileInfo(t.right).isDir()) right->navigate(t.right);
        tabBar->setTabData(curTab, QStringList{left->path(), right->path()});
      } else {
        engine::ConnectOptions o;
        if (name.isEmpty() || !loadSite(name, o)) {
          issues << prefix + "Profile missing or unavailable.";
          continue;
        }
        o.forwardAgent=false; // restored tabs do not inherit agent access
        o.localDir = s8(t.left);
        o.remoteDir = s8(t.right);
        if (!connectWith(o,true)) {
          issues << prefix + "Login failed or cancelled.";
          continue;
        }
      }
      if (left->path() != t.left) issues << prefix + "Unavailable directory: " + t.left;
      if (right->path() != t.right) issues << prefix + "Unavailable directory: " + t.right;
      if (!t.title.isEmpty()) setTabTitle(curTab, t.title);
      tabSessions[curTab].color = t.color;
      tabBar->refreshIcon(curTab);
      if (t.pinned) {
        if (activeIndex >= tabBar->pinnedCount()) ++activeIndex;
        tabBar->togglePin(curTab);
      }
      if (t.active) activeIndex = curTab;
    }
    if (progress) progress->hide();
    if (activeIndex >= 0) tabBar->setCurrentIndex(activeIndex);
    tabBar->update();
    if (!issues.isEmpty()) appMessage(&window, FscText::tr("Workspace"), issues.join('\n'));
  };
  auto restoreLayout = [&](const workspace::Layout &layout,QProgressDialog *progress=nullptr,bool recovery=false) {
    if (replacingLayout) return;
    QScopedValueRollback<bool> guard(replacingLayout,true);
    if (!layout.isEmpty() && layout.front().frame.number>=0)
      restoreWindows(layout,progress,recovery);
    else restoreFlat(layout,progress);
  };
  auto chooseWorkspace = [&](bool remove) {
    if (busy()) return;
    const auto names = workspace::names();
    if (names.isEmpty()) { appMessage(&window, FscText::tr("Workspace"), FscText::tr("No saved workspaces.")); return; }
    bool ok = false;
    const auto name = QInputDialog::getItem(&window, remove ? "Delete Workspace" : "Load Workspace",
                                             "Workspace:", names, 0, false, &ok);
    if (!ok) return;
    QSettings settings;
    const auto key = "workspaces/" + name;
    if (remove) {
      if (QMessageBox::question(&window, FscText::tr("Delete Workspace"), FscText::tr("Delete this workspace?"),
                                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Yes)
        settings.remove(key);
      return;
    }
    const auto layout = workspace::decode(settings.value(key).toByteArray());
    if (layout.isEmpty()) { appMessage(&window, FscText::tr("Workspace"), FscText::tr("Invalid workspace.")); return; }
    restoreLayout(layout);
  };
  std::function<void(QMenu*,QTabBar*,int)> windowTargets;
  tabBar->setContextMenuPolicy(Qt::CustomContextMenu);
  QObject::connect(tabBar, &QTabBar::customContextMenuRequested, &window, [&](QPoint pos) {
    const int index = tabBar->tabAt(pos);
    if (index < 0) return;
    auto * menu = new QMenu(tabBar);
    menu->setAttribute(Qt::WA_DeleteOnClose);
    if (windowTargets) windowTargets(menu,tabBar,index);
    tabColor::populate(menu->addMenu(FscText::tr("Tab Color")), tabSessions[index].color, false, [&, index](QString value) {
      tabSessions[index].color = value;
      tabBar->refreshIcon(index);
      tabBar->update();
    });
    menu->addAction(FscText::tr("Rename Tab…"), [&, index] {
      if (index >= tabBar->count()) return;
      bool accepted = false;
      const auto title = QInputDialog::getText(&window, FscText::tr("Rename Tab…"),
          FscText::tr("Tab %1. Leave empty to restore the default title.").arg(index+1), QLineEdit::Normal,
          tabBar->tabText(index), &accepted).trimmed();
      if (accepted) setTabTitle(index, title.isEmpty() ? tabSessions[index].standardTitle : title);
    });
    auto * duplicate = menu->addAction(FscText::tr("Duplicate Connection"), [&, index] {
      if (busy() || index >= tabBar->count()) return;
      engine::ConnectOptions options;
      if (!engine::connectedSession(tabSessions[index].session, &options)) return;
      const auto paths = tabBar->tabData(index).toStringList();
      options.forwardAgent=false;
      options.remoteDir = s8(index == curTab ? right->path() : paths.value(0));
      options.localDir = s8(index == curTab ? left->path() : paths.value(1));
      connectWith(options,true);
    });
    duplicate->setEnabled(!gTransferRunning.load() && engine::connectedSession(tabSessions[index].session));
    menu->addSeparator();
    auto * pin = menu->addAction(tabSessions[index].pinned ? FscText::tr("Unpin Tab") : FscText::tr("Pin Tab"),
                                [=] { tabBar->togglePin(index); });
    pin->setEnabled(!gTransferRunning.load());
    menu->addAction(reopen);
    menu->addSeparator();
    const auto closeTitle=FscText::tr("Close Tab");
    auto * one = menu->addAction(index==tabBar->currentIndex()
        ? shortcuts::contextLabel(closeTitle,"main-close-tab") : closeTitle, [&, index] { closeTab(index); });
    auto * others = menu->addAction(FscText::tr("Close Other Tabs"), [&, index] {
      QList<int> targets;
      for (int i = 0; i < tabBar->count(); ++i)
        if (i != index && !tabSessions[i].pinned) targets.append(i);
      closeTabs(targets);
    });
    auto * all = menu->addAction(FscText::tr("Close All Tabs"), [&] {
      QList<int> targets;
      for (int i = 0; i < tabBar->count(); ++i)
        if (!tabSessions[i].pinned) targets.append(i);
      closeTabs(targets);
    });
    const bool canClose = !scheduling && (draining || !gTransferRunning.load());
    one->setEnabled(canClose);
    const int closable = tabBar->count() - tabBar->pinnedCount();
    others->setEnabled(canClose && closable > (tabSessions[index].pinned ? 0 : 1));
    all->setEnabled(canClose && closable > 0);
    menu->popup(tabBar->mapToGlobal(pos));
  });

  auto connectSites = [&](const QStringList & names) {
    BatchLogin batch(&window);
    batch.run(names, [&](const auto & options, const auto & result) {
      if (curTab >= 0 && curTab < tabBar->count()) {
        if (tabSessions[curTab].session < 0) tabBar->setTabData(curTab, QStringList{left->path(), right->path()});
        else saveRemotePaths();
      }
      sessionOpened(options, result);
    }, [&](const QString & name, const QString & reason) {
      if (sessionLogs::writer().level()) {
        const auto label=syncLog::clean(name);
        logView->appendPlainText(label+" — "+(reason.startsWith("Cancel") ? FscText::tr("Cancelled"):FscText::tr("Failed")));
      }
      logDock->show();
      window.statusBar()->showMessage(name + " — " + reason);
    });
  };
  auto doConnect = [&] {
    if (busy()) return;
    LoginParams lp = showLoginDialog(&window, nullptr, siteStatus());
    if (!lp.ok) return;
    if (!lp.sites.isEmpty()) { connectSites(lp.sites); return; }
    if (lp.o.host.empty()) { appMessage(&window, FscText::tr("Login"), FscText::tr("Please enter a host name.")); return; }
    connectWith(lp.o);
  };
  newTabMenu->addAction(appIcon("login"), FscText::tr("Remote Tab…"), doConnect);
  newTabMenu->addAction(appIcon("folder"), FscText::tr("Local Tab"), addLocalTab);
  newTabBtn->setMenu(newTabMenu);
  newTabBtn->setPopupMode(QToolButton::InstantPopup);
  auto doDisconnect = [&] {
    if (tabBar->count() > 0) { closeTab(tabBar->currentIndex()); return; }
    if (busy() || !backgroundSessions.isEmpty()) return;
    engine::disconnectSftp();
    right->setLocal();
    right->navigate(u8(engine::homeDir()));
    actDisconnect->setEnabled(false);
    window.setWindowTitle(FscText::tr("FreeSCP"));
    window.statusBar()->showMessage(FscText::tr("Disconnected"));
    log("Disconnected.");
    readSessionStatus(); refreshPanelRoles();
  };

  // Open a system terminal with an ssh command to the current server (the "open in PuTTY" of Windows),
  // logging in the way the session did: same host, port, user, private key and jump host.
  QPointer<sshTerminal::Session> embedded;
  std::function<void(bool,QString)> openTerminal;
  openTerminal = [&](bool internal,QString root) {
    if (!engine::sessionWriteAllowed()) {
      appMessage(&window,FscText::tr("Production"),FscText::tr("Production: write access locked"));
      return;
    }
    if (engine::credentialsLocked) return;
    if (!internal && !connOpts.jumps.empty()) {
      appMessage(&window,FscText::tr("SSH terminal"),FscText::tr("Use the integrated terminal for SSH jump servers."));
      return;
    }
    if (internal && !sshTerminal::Route::supported(connOpts)) {
      appMessage(&window,FscText::tr("SSH terminal"),FscText::tr("The integrated terminal requires SOCKS4, SOCKS5 or HTTP CONNECT and /usr/bin/nc with Unix socket support. Check the proxy address and credentials."));
      return;
    }
    if (!engine::remoteConnected() || !connSsh)
    { window.statusBar()->showMessage(FscText::tr("Open Terminal needs an active SFTP/SCP session")); return; }
    auto sq = [](const QString & v) { return u8(terminallogic::shellQuote(s8(v))); };
    QStringList temps;          // converted .ppk keys, removed when the terminal's ssh ends
    // OpenSSH cannot read .ppk keys: convert them (asking for the passphrase if the session's is not known).
    auto keyFor = [&](const std::string & keyFile, const std::string & pass, const QString & what, QString & out) -> bool {
      out.clear();
      if (keyFile.empty()) return true;
      engine::TerminalKey k = engine::terminalKeyFile(keyFile, pass);
      if (k.wrongPassphrase)
      {
        bool ok = false;
        QString p = QInputDialog::getText(&window, "Open Terminal",
          FscText::tr("Passphrase for the %1 key \"%2\":").arg(what, u8(keyFile)), QLineEdit::Password, QString(), &ok);
        if (!ok) return false;
        k = engine::terminalKeyFile(keyFile, s8(p));
      }
      if (!k.error.empty()) { appMessage(&window, FscText::tr("Open Terminal"), u8(k.error)); return false; }
      out = u8(k.path);
      if (k.temporary) temps << out;
      return true;
    };
    QString key, tunnelKey;
    if (connOpts.useAgent && !connOpts.agentIdentity.empty()) {
      std::vector<engine::AgentKey> keys;
      engine::agentKeys(keys);
      const auto selected=std::find_if(keys.begin(),keys.end(),[&](const auto &k){
        return k.identity==connOpts.agentIdentity;
      });
      QTemporaryFile pub(QDir::tempPath()+"/freescp-agent-XXXXXX.pub");
      if (selected==keys.end() || !pub.open()) {
        appMessage(&window,FscText::tr("Open Terminal"),FscText::tr("The selected agent key is unavailable."));
        return;
      }
      const auto line=QByteArray::fromStdString(selected->type+" "+selected->identity+"\n");
      if (pub.write(line)!=line.size() || !pub.flush()) {
        appMessage(&window,FscText::tr("Open Terminal"),pub.errorString());
        return;
      }
      pub.setAutoRemove(false);
      temps << (key=pub.fileName());
    }
    if ((key.isEmpty() && !keyFor(connOpts.keyFile, connOpts.password, "session", key)) ||
        (connOpts.tunnel && !keyFor(connOpts.tunnelKeyFile, connOpts.tunnelPassword, "tunnel", tunnelKey)))
    { for (const QString & t : temps) QFile::remove(t); return; }
    terminallogic::SshTarget tg;
    tg.host = s8(connHost); tg.user = s8(connUser); tg.port = connPort; tg.key = s8(key);
    tg.tunnel = connOpts.tunnel; tg.tunnelHost = connOpts.tunnelHost; tg.tunnelUser = connOpts.tunnelUser;
    tg.tunnelPort = connOpts.tunnelPort; tg.tunnelKey = s8(tunnelKey);
    const QString sshCmd = u8(terminallogic::sshCommand(tg));
    if (sshCmd.isEmpty())   // a name that would be an ssh option or a shell command (the site may not be the user's own)
    {
      for (const QString & t : temps) QFile::remove(t);
      appMessage(&window, FscText::tr("Open Terminal"), "The host or user name of this session contains characters that "
                 "cannot be passed safely to ssh, so no terminal was opened.");
      return;
    }
    if (!engine::sessionWriteAllowed() || engine::credentialsLocked) {
      for (const auto &path:temps) QFile::remove(path);
      return;
    }
    if (internal) {
      embedded=new sshTerminal::Session;
      if (!embedded->start(tg,temps,connOpts.useAgent,root,&connOpts)) {
        delete embedded.data();
        appMessage(&window,FscText::tr("SSH terminal"),FscText::tr("Could not start SSH."));
        return;
      }
      if (!terminals || !terminals->pages->count()) {
        terminals=new sshTerminal::Tabs(&window);
        terminals->restart=[&](sshTerminal::Session *page) {
          if (page->source!=visibleSession() || engine::credentialsLocked) {
            appMessage(&window,FscText::tr("SSH terminal"),FscText::tr("Select the original file tab before reconnecting."));
            return;
          }
          const auto index=terminals->pages->indexOf(page);
          openTerminal(true,{});
          if (terminals && terminals->current()!=page && index>=0) terminals->remove(index);
        };
      }
      terminals->add(embedded,visibleSession(),tg,transferSite());
      embedded->navigate=[&,page=embedded] {
        if (page && !busy() && page->source==visibleSession() && right->isRemote() && !right->spaceSession &&
            !page->workingDirectory.isEmpty() && right->path()!=page->workingDirectory)
          right->navigate(page->workingDirectory);
      };
      return;
    }
    // A throwaway script: it removes itself and, once ssh ends (or the window closes), any converted key.
    QTemporaryFile script(QDir::tempPath() + "/freescp-ssh-XXXXXX.command");
    script.setAutoRemove(false);
    if (!script.open()) { for (const QString & t : temps) QFile::remove(t); appMessage(&window, FscText::tr("Open Terminal"), FscText::tr("Cannot create the terminal script.")); return; }
    QString body = "#!/bin/bash\nrm -f \"$0\"\n";
    if (!temps.isEmpty())
    {
      QStringList q; for (const QString & t : temps) q << sq(t);
      body += "trap 'rm -f " + q.join(' ').replace("'", "'\\''") + "' EXIT HUP INT TERM\n";
    }
    body += "clear\n" + sshCmd + "\n";
    script.write(body.toUtf8());
    script.close();
    QFile::setPermissions(script.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    if (qgetenv("QT_QPA_PLATFORM") == "offscreen")   // headless tests: leave the script to be checked and run
    { fprintf(stdout, "[terminal] %s\n", script.fileName().toUtf8().constData()); fflush(stdout); return; }
#ifdef Q_OS_MACOS
    // Opening the .command file runs it in exactly one new Terminal window (a "do script" sent to a
    // Terminal that was not running opened two: its default window and the ssh one).
    QProcess::startDetached("open", { "-a", "Terminal", script.fileName() });
#else
    // Linux: try the common terminal emulators.
    for (const QString & term : { QString("x-terminal-emulator"), QString("gnome-terminal"), QString("konsole"), QString("xterm") })
      if (QStandardPaths::findExecutable(term).size())
      { QProcess::startDetached(term, term == "gnome-terminal" ? QStringList{ "--", "bash", script.fileName() } : QStringList{ "-e", "bash", script.fileName() }); break; }
#endif
    log("Opened terminal: " + sshCmd);
    window.statusBar()->showMessage(FscText::tr("Opened terminal: ") + sshCmd);
  };

  auto cacheListing=[&](int owner,const QString &path,const std::vector<engine::DirEntry> &entries){
    if (!owner || !offlineList::enabled() || !secrets::unlocked()) return;
    deployment::Site site;
    for (const auto &tab:tabSessions) if (tab.sessionId==owner) {
      site.id=tab.siteId;site.endpoint=transfer::endpointId(tab.endpoint);break;
    }
    if (site.endpoint.isEmpty() && engine::activeSessionId()==owner) {
      site.id=u8(connOpts.siteId);site.endpoint=deployment::fingerprint(connOpts);
    }
    if (!site.id.isEmpty() && !offlineList::capture(site,path,entries))
      window.statusBar()->showMessage(FscText::tr("Listing not cached. Check storage and profile."),4000);
  };
  left->onListing=right->onListing=cacheListing;
  right->onDirectoryChange=[&](const QString &path) {
    recentTargets::add(recentScope(right),path,false);
    if (terminals && terminals->current() && right->isRemote() && !right->spaceSession)
      terminals->current()->followPath(visibleSession(),path);
  };
  auto terminalHere=[&] {
    if (right->isRemote() && !right->spaceSession && !right->path().isEmpty()) openTerminal(true,right->path());
  };
  auto doOpenTerminal=[&]{openTerminal(false,{});};
  auto integratedTerminal=[&]{openTerminal(true,{});};

  // Transfer settings (WinSCP's Transfer Settings dialog): they apply to every transfer and
  // synchronization from now on and are remembered.
  auto applyTransferSettings = [&](const engine::TransferSettings & x) {
    engine::setTransferSettings(x);
    saveTransferSettings(x);
    window.statusBar()->showMessage(FscText::tr("Transfer settings: ") + transferSummary(x));
  };
  auto editTransferSettings = [&](QWidget * parent) -> bool {
    engine::TransferSettings x = engine::transferSettings();
    if (!showTransferSettingsDialog(parent, x)) return false;
    applyTransferSettings(x);
    return true;
  };

  // WinSCP-style Copy/Move dialog: shows the count + an editable target directory. Returns the target
  // (empty = cancelled). If the user changes the target, the dest panel is navigated there first so
  // the transfer + the post-transfer refresh both target it.
  using Review=std::shared_ptr<destinationNames::Plan>;
  auto submitReview=[&](const Review &review,const QStringList &paths,const QString &dir,bool down,bool up,bool move,const engine::TransferSettings &options) {
    submit(paths,dir,down,up,move,false,0,&options,{},nullptr,{},nullptr,-1,false,{},nullptr,nullptr,review.get());
  };
  auto showCopyDialog = [&](const QString & op, FilePanel *src,FilePanel *dst,const QStringList &names,
                            const QString & defTarget, engine::TransferSettings & selected,bool move,bool fixed=false,Review *review=nullptr) -> QString {
    const int count=names.size();
    TransferChoice choice;
    choice.site = transferSite();
    QDialog d(&window); d.setWindowTitle(op);
    auto * lay = new QVBoxLayout(&d);
    lay->addWidget(new QLabel(FscText::tr("%1 %n item(s) to:", nullptr, count).arg(op)));
    if (explorer->isChecked()) {
      auto *dst=active==left ? right : left;
      auto *label=new QLabel(dst->isRemote() ? dst->label() : FscText::tr("Local computer"));
      label->setTextFormat(Qt::PlainText);
      label->setObjectName("destinationEndpoint");
      lay->addWidget(label);
    }
    auto * edit = new QLineEdit(defTarget); edit->setReadOnly(fixed); edit->setMinimumWidth(380); edit->selectAll();
    lay->addWidget(edit);
    auto *pattern=new QLineEdit(&d);
    pattern->setObjectName("targetPattern");
    pattern->setPlaceholderText(FscText::tr("Leave blank to keep the original names"));
    if (!fixed) {
      auto *label=new QLabel(FscText::tr("Target name or pattern (e.g. *.bak)"),&d);
      label->setBuddy(pattern);
      lay->addWidget(label);
      lay->addWidget(pattern);
    } else pattern->hide();
    choice.addControls(&d, lay);
    auto * bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    bb->addButton(handbook::button(&d,"transfer"),QDialogButtonBox::HelpRole);
    auto *preview=bb->addButton(FscText::tr("Transfer preview"),QDialogButtonBox::ActionRole);
    preview->setObjectName("previewTransfer");
    QObject::connect(preview,&QPushButton::clicked,&d,[&] {
      if (busy()) { QMessageBox::information(&d,op,FscText::tr("Wait for the current operation to finish.")); return; }
      auto dir=edit->text().trimmed();
      if (dir.isEmpty()) return;
      if (!dir.startsWith('/')) dir=QDir(dst->path()).filePath(dir);
      auto options=choice.settings;
      if (!fixed) options.targetName=pattern->text().toStdString();
      if (src->isRemote() && dst->isRemote()) options={};
      QStringList paths;
      for (const auto &name:names) paths<<QDir(src->path()).filePath(name);
      auto plan=std::make_shared<destinationNames::Plan>(destinationNames::Plan{options,src->isRemote(),dst->isRemote()});
      plan->ftp=connOpts.protocol==engine::Protocol::Ftp;
      plan->preview(&d,paths,u8(panellogic::normalizePath(s8(dir))),move);
      if (plan->approved && review) {
        *review=plan;
        d.accept();
      } else if (review) bb->button(QDialogButtonBox::Ok)->setEnabled(!plan->requiresDecision);
    });
    bb->button(QDialogButtonBox::Ok)->setText(op);
    lay->addWidget(bb);
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    edit->setFocus();
    if (!qEnvironmentVariableIsEmpty("WINSCP_COPY_TARGET")) edit->setText(qEnvironmentVariable("WINSCP_COPY_TARGET"));   // scripted runs
    if (execDialog(d, "copy") != QDialog::Accepted || edit->text().trimmed().isEmpty()) return {};
    if (choice.dirty && !saveTransferPresets(choice.presets)) {
      appMessage(&window, FscText::tr("Transfer preset"), FscText::tr("Could not save the transfer presets."));
      return {};
    }
    selected = choice.settings;
    if (!fixed) selected.targetName=pattern->text().toStdString();
    return edit->text();
  };
  // A directory as typed in a dialog -> the path the panel will show for it: relative to the panel's
  // directory if it does not start with "/", without repeated or trailing slashes.
  auto resolveTarget = [&](FilePanel * panel, const QString & typed) -> QString {
    QString t = typed.trimmed();
    if (t.isEmpty()) return panel->path();
    if (!t.startsWith('/')) t = panel->path() + (panel->path().endsWith('/') ? "" : "/") + t;
    return u8(panellogic::normalizePath(s8(t)));
  };
  auto doCopy = [&] {
    FilePanel * dst = (active == left) ? right : left;
    QStringList files = active->selectedItems();
    if (files.isEmpty()) { window.statusBar()->showMessage(FscText::tr("No files selected")); return; }
    if (active->isRemote() && dst->isRemote())
    { appMessage(&window, FscText::tr("Copy"), FscText::tr("Remote-to-remote copy is not supported yet.")); return; }
    engine::TransferSettings selected;
    Review review;
    QString target = showCopyDialog(FscText::tr("Copy"), active,dst,files,dst->path(),selected,false,false,&review);
    if (target.isEmpty()) return;
    target = resolveTarget(dst, target);
    if (review) {
      QStringList paths;
      for (const auto &name:files) paths<<QDir(active->path()).filePath(name);
      submitReview(review,paths,target,active->isRemote(),dst->isRemote(),false,selected);
      return;
    }
    if (explorer->isChecked() || (gTransferRunning.load() && dst->isRemote() && target!=dst->path())) {
      // An explicit destination must not navigate the hidden panel.
      QStringList paths;
      for (const auto &name : files) paths << u8(engine::joinPath(s8(active->path()),s8(name)));
      submit(paths,target,active->isRemote(),dst->isRemote(),false,false,0,&selected);
      return;
    }
    if (target != dst->path())
    {
      dst->navigate(target);
      // the typed directory could not be opened (the error was shown): do NOT transfer into
      // whatever directory the panel fell back to - local or remote
      if (dst->path() != target) { window.statusBar()->showMessage(FscText::tr("Copy cancelled: cannot open ") + target); return; }
    }
    startTransfer(active, dst, files, false, &selected);
  };
  auto doMove = [&] {
    FilePanel * dst = (active == left) ? right : left;
    QStringList files = active->selectedItems();
    if (files.isEmpty()) { window.statusBar()->showMessage(FscText::tr("No files selected")); return; }
    if (active->isRemote() && dst->isRemote())
    { appMessage(&window, FscText::tr("Move"), FscText::tr("Remote-to-remote move is not supported yet.")); return; }
    engine::TransferSettings selected;
    Review review;
    QString target = showCopyDialog(FscText::tr("Move"), active,dst,files,dst->path(),selected,true,false,&review);
    if (target.isEmpty()) return;
    target = resolveTarget(dst, target);
    if (review) {
      QStringList paths;
      for (const auto &name:files) paths<<QDir(active->path()).filePath(name);
      submitReview(review,paths,target,active->isRemote(),dst->isRemote(),true,selected);
      return;
    }
    if (explorer->isChecked() || (gTransferRunning.load() && dst->isRemote() && target!=dst->path())) {
      // An explicit destination must not navigate the hidden panel.
      QStringList paths;
      for (const auto &name : files) paths << u8(engine::joinPath(s8(active->path()),s8(name)));
      submit(paths,target,active->isRemote(),dst->isRemote(),true,false,0,&selected);
      return;
    }
    if (target != dst->path())
    {
      dst->navigate(target);
      // the typed directory could not be opened (the error was shown): do NOT transfer into
      // whatever directory the panel fell back to - local or remote
      if (dst->path() != target) { window.statusBar()->showMessage(FscText::tr("Move cancelled: cannot open ") + target); return; }
    }
    startTransfer(active, dst, files, true, &selected);
  };
  auto newEntry=[&](QString proposal,QString icon,std::function<QString(FilePanel*,QString)> create) {
    if (busy()) return;
    auto *pane=active;
    pane->editName(-1,proposal,proposal.size(),[&,pane,dir=pane->path(),session=visibleSession(),create](QString name) -> QString {
      if (busy() || active!=pane || dir!=pane->path() || session!=visibleSession())
        return FscText::tr("The operation failed.");
      for (const auto &entry:pane->unfilteredEntries())
        if (u8(entry.name)==name) return FscText::tr("\"%1\" already exists.").arg(name);
      return create(pane,name);
    },appIcon(icon));
  };
  auto doMkdir = [&] {
    if (busy()) return;
    auto mode=std::make_shared<QString>();
    newEntry(FscText::tr("New folder"),"newdir",[&,mode](FilePanel *pane,QString name) -> QString {
      std::string err,modeError;
      if (!mode->isEmpty() && !QRegularExpression("^(?:0)?[0-7]{3}$").match(*mode).hasMatch())
        return FscText::tr("Enter permissions such as 0750 or leave the field blank.");
      const bool ok=pane->isRemote()?engine::remoteMakeDir(s8(name),&err,s8(mode->right(3)),&modeError)
                                    :engine::localMakeDir(s8(pane->path()),s8(name),&err);
      logAction(pane,{},FscText::tr("Create directory"),{},QDir(pane->path()).filePath(name),ok);
      if (!ok) return FscText::tr("Error creating folder \"%1\".\n\n%2")
        .arg(name,err.empty()?FscText::tr("The operation failed."):u8(err));
      pane->refresh();
      pane->selectNames({name});
      window.statusBar()->showMessage(FscText::tr("Created ") + name);
      if (!mode->isEmpty()) {
        const auto actual=u8(engine::remoteFileOctal(s8(name)));
        if (!modeError.empty() || actual.right(3)!=mode->right(3)) {
          appMessage(&window,FscText::tr("Folder permissions"),
            FscText::tr("Folder “%1” was created. Requested permissions: %2. Reported permissions: %3.")
              .arg(name,*mode,actual.isEmpty()?FscText::tr("Unknown"):actual)+"\n"+u8(modeError));
        }
      }
      return {};
    });
    auto *field=active->draftField();
    if (!field || !active->isRemote() || !engine::remoteCapable(engine::Capability::ChangeMode)) return;
    auto *action=field->addAction(appIcon("properties"),QLineEdit::TrailingPosition);
    action->setObjectName("folderPermissions");
    action->setText(FscText::tr("Folder permissions"));
    QObject::connect(action,&QAction::triggered,field,[&,mode,field,action,pane=active]{
      QPointer<QLineEdit> guard(field);
      field->setProperty("editingPermissions",true);
      QInputDialog dialog(&window);
      dialog.setObjectName("folderMode");
      dialog.setWindowTitle(FscText::tr("Folder permissions"));
      dialog.setLabelText(FscText::tr("Octal permissions (e.g. 0750). Leave blank for server defaults."));
      dialog.setTextValue(*mode);
      const bool accepted=dialog.exec()==QDialog::Accepted;
      if (!guard || pane->draftField()!=field) return;
      field->setProperty("editingPermissions",false);
      if (accepted) {
        *mode=dialog.textValue().trimmed();
        action->setToolTip(FscText::tr("Folder permissions")+" "+*mode);
        field->setAccessibleDescription(action->toolTip());
      }
      field->setFocus();
    });
  };

  // Select files by mask (Ctrl+Num+) / unselect (Ctrl+Num-), as WinSCP's Select dialog.
  auto doSelectMask = [&](bool sel) {
    static QString lastMask = "*"; static bool applyToDirs = false;
    QString mask = lastMask; bool dirs = applyToDirs;
    if (!showSelectDialog(&window, sel, mask, dirs)) return;
    lastMask = mask; applyToDirs = dirs;
    if (!active->selectByMask(mask, sel, dirs)) appMessage(&window, sel ? "Select files" : "Unselect files", "The file mask is not valid.");
  };

  // Show only the files matching a mask in the active panel (empty mask = everything).
  auto doFilter = [&] {
    QString mask = active->filter();
    QString partial=active->partialName();
    if (!showFilterDialog(&window, mask,partial)) return;
    active->setPartialName(partial);
    QString err;
    if (!active->setFilter(mask, &err)) appMessage(&window, FscText::tr("Filter"), FscText::tr("The file mask is not valid:\n") + err);
    else window.statusBar()->showMessage(mask.isEmpty() ? FscText::tr("Filter removed") : FscText::tr("Filter: ") + mask);
  };

  // Open Directory (Ctrl+O): type a path or pick a bookmark / recent directory.
  auto doOpenDir = [&] {
    QString chosen;
    auto * pane = active;
    const auto scope = bookmarkScope(pane);
    if (showOpenDirectoryDialog(&window,pane->path(),pane->recentDirs(),chosen,scope,workspace::profileName(transferSite()))
        && bookmarkScope(pane)==scope) pane->navigate(chosen);
    updateBookmarks();
  };

  // Copy the selected entries' full path(s) to the clipboard (and, for remote, an sftp:// URL).
  auto doCopyPath = [&] {
    QStringList sel = active->selectedItems(); if (sel.isEmpty()) return;
    QStringList paths;
    for (const QString & f : sel) {
      QString full = active->path() + (active->path().endsWith('/') ? "" : "/") + f;
      if (active->isRemote() && connSsh && !connHost.isEmpty())
        paths << QString("sftp://%1@%2:%3%4").arg(connUser, connHost).arg(connPort).arg(full);
      else paths << full;
    }
    QApplication::clipboard()->setText(paths.join("\n"));
    window.statusBar()->showMessage(FscText::tr("Copied %n path(s) to clipboard", nullptr, int(paths.size())));
  };
  auto s3Folder=[&](FilePanel *panel,const QString &name) {
    if (!panel->isRemote() || connOpts.protocol!=engine::Protocol::S3) return false;
    auto *entry=panel->entryNamed(name);
    return entry && entry->isDir;
  };
  auto runPrefix=[&](FilePanel *panel,QString name,QString to,bool move) {
    gTransferRunning=true;
    auto reset=qScopeGuard([&]{gTransferRunning=false;panel->refresh();dispatch();});
    const auto title=FscText::tr("S3 folder");
    s3Prefix::Plan plan;
    const auto group=OperationHistory::group();
    plan.record=[&](QString action,QString source,QString destination,bool ok) {
      logAction(panel,group,action,source,destination,ok);
    };
    QProgressDialog progress(title,FscText::tr("Cancel"),0,0,&window);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(250);
    plan.cancelled=[&] {QCoreApplication::processEvents();return progress.wasCanceled();};
    const auto source=QDir(panel->path()).filePath(name);
    const bool ready=plan.prepare(source,to,move);
    progress.hide();
    if (!ready) {
      if (!progress.wasCanceled()) appMessage(&window,title,FscText::tr("Cannot inspect these S3 folders. Use separate prefixes in one bucket.")+"\n"+plan.error);
      return;
    }
    QStringList details;
    for (const auto &e:plan.rows) details<<(e.conflict?"⚠ ":"")+e.from+" → "+e.to;
    auto text=plan.path(plan.prefix)+" → "+plan.path(plan.target)+"\n"+
      FscText::tr("Objects: %1 · Bytes: %2 · Conflicts: %3 · Deletions: %4")
      .arg(plan.rows.size()).arg(plan.bytes).arg(plan.conflicts).arg(move?plan.rows.size():0)+"\n"+
      FscText::tr("Partial results are possible. Existing objects block the operation. Avoid concurrent changes.");
    QMessageBox preview(QMessageBox::Warning,title,text,QMessageBox::Cancel,&window);
    preview.setTextFormat(Qt::PlainText);
    preview.setDetailedText(details.join("\n"));
    if (!plan.conflicts) preview.addButton(QMessageBox::Ok);
    preview.setDefaultButton(QMessageBox::Cancel);
    if (preview.exec()!=QMessageBox::Ok) return;
    if (move && (plan.rows.size()>=deletionReview::countLimit() || plan.bytes>=qint64(deletionReview::sizeLimit())*1048576)) {
      QMessageBox confirm(QMessageBox::Warning,FscText::tr("Confirm deletion"),text,
                          QMessageBox::Yes|QMessageBox::Cancel,&window);
      confirm.setTextFormat(Qt::PlainText);
      confirm.setDefaultButton(QMessageBox::Cancel);
      if (confirm.exec()!=QMessageBox::Yes) return;
    }
    do {
      progress.reset();
      progress.show();
      if (plan.execute()) return;
      progress.hide();
      if (progress.wasCanceled()) return;
      QMessageBox retry(QMessageBox::Warning,title,FscText::tr("Incomplete S3 operation. Check the history before retrying open steps.")+"\n"+plan.error,
                        QMessageBox::Retry|QMessageBox::Cancel,&window);
      retry.setTextFormat(Qt::PlainText);
      retry.setDefaultButton(QMessageBox::Cancel);
      if (retry.exec()!=QMessageBox::Retry) return;
    } while (true);
  };
  static QString scriptedRename;   // WINSCP_UITEST "rename|<side>|<new name>": the name typed
  auto doRename = [&] {
    if (busy()) return;
    QStringList sel = active->selectedItems();
    if (sel.size()>1) {
      auto *pane=active;
      BatchRename dialog(&window,pane,sel);
      quint64 group=0;
      const auto bundle=OperationHistory::group();
      dialog.renamed=[&](QString from,QString to,bool ok) {
        if (!group && ok) group=beginUndo(pane,FscText::tr("Rename"));
        if (ok) fileUndo.add(group,QDir(pane->path()).filePath(from),QDir(pane->path()).filePath(to));
        logAction(pane,bundle,FscText::tr("Rename"),QDir(pane->path()).filePath(from),QDir(pane->path()).filePath(to),ok,group);
      };
      dialog.exec();
      return;
    }
    if (sel.size() != 1) { window.statusBar()->showMessage(FscText::tr("Select exactly one item to rename")); return; }
    auto *pane=active;
    const auto *entry=pane->entryNamed(sel.first());
    if (!entry || entry->isParent) return;
    const bool sequence=scriptedRename.isEmpty() && !entry->isDir;
    auto renameOne=[&,pane,sequence,dir=pane->path(),session=visibleSession(),owner=pane->history](QString from,QString nn) -> QString {
      if (busy() || pane!=active || pane->path()!=dir || visibleSession()!=session || owner!=pane->history || !pane->contains(from))
        return FscText::tr("The operation failed.");
      if (nn==from) return {};
      for (const auto &item:pane->unfilteredEntries())
        if (u8(item.name)==nn) return FscText::tr("\"%1\" already exists.").arg(nn);
      std::string err;
      if (s3Folder(pane,from)) {
        pane->returnRenameFocus();
        runPrefix(pane,from,QDir(pane->path()).filePath(nn),true);
        return {};
      }
      bool ok = pane->isRemote() ? engine::remoteRename(s8(from), s8(nn), &err)
                                   : engine::localRename(s8(pane->path()), s8(from), s8(nn), &err);
      auto group=ok?beginUndo(pane,FscText::tr("Rename")):0;
      logAction(pane,{},FscText::tr("Rename"),QDir(pane->path()).filePath(from),QDir(pane->path()).filePath(nn),ok,group);
      if (ok) fileUndo.add(group,QDir(pane->path()).filePath(from),QDir(pane->path()).filePath(nn));
      if (ok) fileMarks::relocate(pane->markScope(),QDir(pane->path()).filePath(from),QDir(pane->path()).filePath(nn));
      if (!ok) return FscText::tr("Rename failed — %1").arg(u8(err));
      if (!sequence) {
        pane->returnRenameFocus();
        pane->refresh();
        pane->selectNames({nn});
      }
      window.statusBar()->showMessage(FscText::tr("Renamed to %1").arg(nn));
      return {};
    };
    const auto name=sel.first();
    const int row=int(entry-pane->entries().data());
    if (sequence) {
      pane->editFileName(row,renameOne);
      return;
    }
    auto single=[name,renameOne](QString nn) { return renameOne(name,nn); };
    if (!scriptedRename.isEmpty()) {
      const auto proposed=scriptedRename;
      scriptedRename.clear();
      const auto error=single(proposed);
      if (!error.isEmpty()) window.statusBar()->showMessage(error);
      return;
    }
    pane->editName(row,name,name.size(),single);
  };
  for (auto *pane:{left,right}) pane->onRename=[&,pane] {
    pane->onActivated();
    doRename();
  };
  auto storageTarget = [&](FilePanel *pane) -> QString {
    if (!pane->isRemote()) return "local";
    const auto session=pane->spaceSession?pane->spaceSession:visibleSession();
    for (const auto &tab:tabSessions) if (tab.sessionId==session && tab.session>=0)
      return tab.siteId+"@"+transfer::endpointId(tab.endpoint);
    return {};
  };
  auto storageWarning=[&](const QString &message) {
    if (message.isEmpty()) return;
    auto *box=new QMessageBox(QMessageBox::Warning,FscText::tr("Storage thresholds"),message,QMessageBox::Ok,&window);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->setTextFormat(Qt::PlainText);
    box->show();
  };
  for (auto *pane:{left,right}) pane->spaceMeasured=[&,pane](const QString &path,qint64 bytes,qint64 capacity,QString basis) {
    const auto target=storageTarget(pane);
    const auto now=QDateTime::currentDateTime();
    storageWarning(storage::evaluate(target,path,storage::Metric::Free,bytes,now,bytes>=0));
    auto owner=pane->history;
    if (!owner->fixedStorageRoot.isEmpty() && owner->fixedStorageRoot!=path && !QSettings().value("storage/history",false).toBool()) return;
    if (!owner->storageHistory.saveSpace(target,path,basis,capacity,bytes,now))
      window.statusBar()->showMessage(FscText::tr("Could not update storage history."),6000);
  };
  std::function<void(FilePanel*,QString)> analyzeLogical;
  struct AnalysisJob {
    QString target,root;
    std::shared_ptr<storage::Progress> progress=std::make_shared<storage::Progress>();
    std::future<storage::Scan> task;
  };
  QList<std::shared_ptr<AnalysisJob>> analyses;
  enum class ScanMode { Browse, Refresh, Analyze, Sizes, Automatic, OnOpen, Details };
  auto analyzeStorage = [&](FilePanel *pane,QString root,ScanMode mode=ScanMode::Refresh,QStringList folders={}) {
    const bool browse=mode==ScanMode::Browse;
    const bool onOpen=mode==ScanMode::OnOpen;
    if (!onOpen && busy()) return;
    const bool remote=pane->isRemote();
    const auto owner=pane->history;
    auto &current=browse?owner->browse:owner->analysis;
    auto &measurement=browse?owner->browsing:owner->measurement;
    const bool sizes=browse || mode==ScanMode::Sizes;
    const bool reuse=sizes || mode==ScanMode::Analyze;
    const bool details=sizes || mode==ScanMode::Details;
    const bool automatic=onOpen || mode==ScanMode::Automatic;
    const bool partial=!details && !current.selection && !current.summaries && storage::under(current.root,root) && root!=current.root;
    const bool blocks=onOpen ? owner->preferBlocks : remote && !details && !partial && connOpts.protocol==engine::Protocol::Scp &&
                      engine::remoteCapable(engine::Capability::AnyCommand);
    const auto unit=blocks?FscText::tr("Disk usage"):FscText::tr("File size");
    const auto title=FscText::tr("Analyze storage usage");
    if (reuse && !measurement) {
      auto ready=[&](const QString &path){return current.reusable(path,blocks);};
      if (sizes ? std::all_of(folders.cbegin(),folders.cend(),ready) : ready(root)) {
        if (!sizes) {
          if (pane->path()!=root) pane->navigate(root);
          pane->displayUsage(true);
        }
        pane->updateUsage();
        window.statusBar()->showMessage(FscText::tr("Reused measurements")+" · "+unit+" · "+root,6000);
        return;
      }
    }
    const auto target=(remote ? pane->label() : FscText::tr("Local"))+" · "+root;
    auto confirm = [&](bool logical) {
      const auto prompt=logical ? FscText::tr("List all subfolders recursively? This may take a long time. Only logical file sizes will be counted.") :
                                  FscText::tr("Measure disk blocks recursively using the server shell?");
      return QMessageBox::question(&window,title,target+"\n"+prompt,QMessageBox::Yes|QMessageBox::Cancel,
                                   QMessageBox::Cancel)==QMessageBox::Yes;
    };
    const auto ref=storageTarget(pane);
    const auto session=remote?(pane->spaceSession?pane->spaceSession:visibleSession()):0;
    if (!sizes && !automatic && !confirm(!blocks)) return;
    if (owner!=pane->history || (remote && session!=(pane->spaceSession?pane->spaceSession:visibleSession()))) return;
    const auto probe=remote?engine::storageProbe(session):engine::StorageProbe{};
    if (remote && !probe) {
      window.statusBar()->showMessage(FscText::tr("Background connection unavailable.")+" · "+root,6000);
      return;
    }
    if (!browse && owner->browsing &&
        (storage::under(root,pane->path()) || storage::under(pane->path(),root))) owner->browsing->cancel();
    if (measurement) measurement->cancel();
    auto job=std::make_shared<AnalysisJob>();
    job->target=ref;
    job->root=root;
    const auto restored=(onOpen || browse) ? current : storage::Scan{};
    const auto progress=job->progress;
    measurement=progress;
    auto cache=reuse && !current.running && !current.blocks && !blocks ? current : storage::Scan{};
    if (reuse && !blocks) {
      const auto &other=browse?owner->analysis:owner->browse;
      if (!other.blocks && !other.running && !other.cancelled && !other.entries.isEmpty()) {
        if (cache.cancelled) cache={};
        for (auto it=other.entries.cbegin();it!=other.entries.cend();++it)
          if (storage::under(root,it.key()) && (!cache.entries.contains(it.key()) ||
              cache.entries.value(it.key()).measured<it->measured)) cache.entries.insert(it.key(),it.value());
      }
    }
    const auto previous=current.blocks==blocks ? current.entries : QMap<QString,storage::Node>{};
    if (!partial) {
      current={};
      current.root=root;
      current.blocks=current.summaries=blocks;
      current.retainPrevious(previous);
      current.selection=sizes;
      if (sizes && cache.root==root) current.entries=cache.entries;
      if (browse) {
        // Keep complete subtrees when changing directories. Bound retained
        // results to one session and discard older trees under memory pressure.
        if (previous.size()<=100000) current.entries=previous;
        current.root="/";
      }
    }
    current.running=true;
    current.measured=QDateTime::currentDateTime();
    current.entries[root].folder=true;
    current.entries[root].complete=false;
    const auto revision=current.revision;
    if (!automatic && pane->path()!=root) pane->navigate(root);
    if (onOpen && storage::under(root,pane->path())) pane->revealUsage();
    if (sizes || onOpen) pane->updateUsage();
    else pane->displayUsage(true);
    auto *strip=new QWidget(central);
    auto *row=new QHBoxLayout(strip);
    row->setContentsMargins(6,2,6,2);
    auto *label=new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    label->setToolTip(Qt::convertFromPlainText(target));
    row->addWidget(label,1);
    auto *count=new QLabel;
    row->addWidget(count);
    auto *cancel=new QPushButton(FscText::tr("Cancel"));
    cancel->setObjectName("cancelStorage");
    row->addWidget(cancel);
    centralLay->insertWidget(1,strip);
    QElapsedTimer elapsed;
    elapsed.start();
    count->setObjectName("storageProgress");
    label->setText(unit+" · "+target);
    QObject::connect(cancel,&QPushButton::clicked,strip,[progress,cancel] {
      cancel->setEnabled(false);
      progress->cancel();
    });
    analyses.append(job);
    job->task=std::async(std::launch::async,[=] {
      try { return storage::backgroundMeasure(root,remote,blocks,probe,*progress,folders,&cache); }
      catch (...) { storage::Scan failed; failed.root=root; failed.blocks=blocks;
        failed.entries[root].complete=false; return failed; }
    });
    auto *timer=new QTimer(strip);
    QObject::connect(timer,&QTimer::timeout,strip,[&,job,progress,strip,timer,pane,owner,count,
                    root,revision,blocks,partial,ref,previous,title,unit,automatic,remote,session,
                    elapsed,label,target,sizes,folders,onOpen,restored,browse] {
      auto &current=browse?owner->browse:owner->analysis;
      auto &measurement=browse?owner->browsing:owner->measurement;
      const bool ours=measurement==progress;
      if (browse && (pane->history!=owner || pane->path()!=root || storageTarget(pane)!=ref)) progress->cancel();
      const bool changed=current.revision!=revision;
      if ((!ours || changed || engine::credentialsLocked) && !progress->stop) progress->cancel();
      const bool visible=owner==pane->history;
      auto batch=progress->take();
      if (ours && !changed && !progress->stop && !batch.isEmpty()) {
        for (const auto &n:batch) current.peak=qMax(current.peak,n.total);
        current.entries.insert(batch);
        if (visible) pane->updateUsage();
      }
      const auto path=progress->path();
      const auto location=target+(path.isEmpty() || path==root ? QString() : " → "+path);
      label->setToolTip(Qt::convertFromPlainText(location));
      label->setText(unit+" · "+label->fontMetrics().elidedText(location,Qt::ElideMiddle,
                     qMax(40,label->width()-label->fontMetrics().horizontalAdvance(unit)-16)));
      const auto sec=elapsed.elapsed()/1000;
      auto stats=QString("%1:%2:%3").arg(sec/3600,2,10,QChar('0')).arg(sec/60%60,2,10,QChar('0')).arg(sec%60,2,10,QChar('0'));
      stats+=" · "+FscText::tr("Folders: %1").arg(progress->count.load());
      if (!blocks) stats+=" · "+FscText::tr("Files: %1").arg(progress->files.load());
      const auto bytes=progress->bytes.load();
      if (bytes>=0 && (!blocks || progress->count)) stats+=(blocks?" · ≥ ":" · ")+u8(engine::formatSize(bytes));
      count->setText(stats);
      if (job->task.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
      timer->stop();
      strip->hide();
      strip->deleteLater();
      analyses.removeOne(job);
      auto result=job->task.get();
      if (!ours) return;
      measurement.reset();
      current.running=false;
      if (browse && progress->stop) {
        current=changed ? storage::Scan{} : restored;
        if (visible) pane->updateUsage();
        return;
      }
      if (onOpen && !changed && (progress->stop || !storage::complete(result))) {
        // Discard provisional values as a unit. The last successful measurement
        // keeps both its original timestamp and its earlier-session markers.
        current=restored;
        if (visible) {
          pane->updateUsage();
          const auto status=progress->stop ? FscText::tr("Cancelled") : FscText::tr("Could not complete storage analysis");
          window.statusBar()->showMessage(status+" · "+root,8000);
        }
        return;
      }
      if (changed) {
        current.invalidate(root);
        if (visible) pane->updateUsage();
        return;
      }
      if (progress->stop) result.cancelled=true;
      if (result.cancelled) for (auto &n:result.entries) if (n.folder) { n.partialValue|=n.complete; n.complete=false; }
      if (sizes) {
        // Never present the selected subset as a complete measurement of its parent.
        bool ok=!result.cancelled;
        for (const auto &path:folders) {
          const auto n=result.entries.value(path);
          ok=ok && n.folder && n.complete && !n.stale;
          if (result.entries.contains(path)) current.erase(path);
        }
        result.retainPrevious(previous);
        current.entries.insert(result.entries);
        current.entries[root].complete=false;
        current.cancelled=result.cancelled;
        current.listings=result.listings;
        if (visible) {
          pane->updateUsage();
          window.statusBar()->showMessage((ok?FscText::tr("Measured"):FscText::tr("Incomplete"))+
              " · "+unit+" · "+root+" · "+count->text(),8000);
        }
        return;
      }
      const bool incomplete=result.cancelled || !result.entries.value(root).complete || result.entries.value(root).stale;
      result.origin=owner->origin;
      const bool unavailable=!result.entries.value(root).folder;
      if (incomplete) {
        result.retainPrevious(previous);
        result.entries[root].complete=false;
      }
      current.merge(result);
      if (visible) pane->updateUsage();
      if (blocks && !result.cancelled && unavailable && visible && !automatic &&
          (!remote || session==visibleSession())) {
        analyzeLogical(pane,root);
        return;
      }
      QSettings thresholds;
      thresholds.beginGroup("storage/thresholds");
      for (const auto &key:thresholds.allKeys()) {
        const auto rule=thresholds.value(key).toMap();
        if (!rule.value("enabled").toBool() || rule.value("target").toString()!=ref) continue;
        const auto metric=storage::Metric(rule.value("metric").toInt());
        const auto path=rule.value("path").toString();
        if (metric==storage::Metric::Free || !storage::under(root,path)) continue;
        const auto node=result.entries.value(path);
        const bool comparable=blocks==(metric==storage::Metric::Blocks);
        storageWarning(storage::evaluate(ref,path,metric,node.total,result.measured,
          comparable && node.folder && !result.cancelled && node.complete && !node.stale));
      }
      if (!partial && !incomplete && !owner->storageHistory.save(ref,current))
        window.statusBar()->showMessage(FscText::tr("Could not update storage history."),6000);
      else if (visible) window.statusBar()->showMessage((incomplete?FscText::tr("Incomplete"):FscText::tr("Measured"))+
          " · "+unit+" · "+root+" · "+current.measured.toString(Qt::ISODate));
    });
    timer->start(70);
  };
  // Folder browsing never replaces the configured analysis or its progress.
  auto browseKey=[&](FilePanel *pane) {
    const auto ref=storageTarget(pane);
    return ref.isEmpty()?QString():QString("storage/browse/")+
        QCryptographicHash::hash(ref.toUtf8(),QCryptographicHash::Sha256).toHex();
  };
  auto browseEnabled=[&](FilePanel *pane) {
    const auto key=browseKey(pane);
    return !key.isEmpty() && QSettings().value(key,false).toBool();
  };
  for (auto *pane:{left,right}) {
    auto *timer=new QTimer(pane);
    timer->setSingleShot(true);
    pane->onBrowse=[&,timer,pane] {
      timer->stop();
      if (pane->history->browsing) pane->history->browsing->cancel();
      if (browseEnabled(pane)) timer->start(450);
    };
    QObject::connect(timer,&QTimer::timeout,pane,[&,timer,pane] {
      const auto owner=pane->history;
      const auto root=pane->path();
      if (root.isEmpty() || root!=owner->lastListed || !browseEnabled(pane) ||
          engine::credentialsLocked || !pane->isVisible()) return;
      const auto target=storageTarget(pane);
      if (gTransferRunning.load() || engine::insideEngine() || owner->browsing || owner->measurement) {
        timer->start(500);
        return;
      }
      for (const auto &job:analyses)
        if (job->target==target && (storage::under(job->root,root) || storage::under(root,job->root))) {
          timer->start(500);
          return;
        }
      auto *view=pane->view();
      int first=qMax(0,view->rowAt(0)),last=view->rowAt(view->viewport()->height()-1);
      QStringList visible,remaining;
      const auto &rows=pane->entries();
      auto *other=pane==left?right:left;
      const bool shared=other->history!=owner && storageTarget(other)==target && other->path()==root;
      if (shared && other->history->browse.entries.contains(root) && !other->history->browsing &&
          owner->browse.root.isEmpty()) {
        owner->browse=other->history->browse;
        pane->updateUsage();
      }
      for (int i=0;i<int(rows.size());++i) {
        const auto &e=rows[i];
        if (!e.isDir || e.isLink || e.isParent) continue;
        const auto path=storage::child(root,u8(e.name));
        if (owner->analysis.reusable(path,false) || owner->browse.reusable(path,false)) continue;
        (i>=first && (last<0 || i<=last)?visible:remaining).append(path);
      }
      visible.append(remaining);
      if (!visible.isEmpty()) analyzeStorage(pane,root,ScanMode::Browse,visible);
    });
    pane->onBrowse();
  }
  auto setBrowse=[&](FilePanel *pane,bool on) {
    const auto key=browseKey(pane);
    if (key.isEmpty()) return;
    QSettings().setValue(key,on);
    for (auto *p:{left,right}) if (browseKey(p)==key) p->onBrowse();
  };
  std::function<QDateTime()> storageClock=[] { return QDateTime::currentDateTime(); };
  refreshOpenedStorage=[&](const engine::ConnectOptions &o) {
    if (!o.refreshStorageOnOpen || o.storageAgeHours<1 || o.siteId.empty() || !right->isRemote()) return;
    const auto owner=right->history;
    const auto &scan=owner->analysis;
    const auto ref=storageTarget(right);
    if (owner->measurement || ref.isEmpty() || ref!=owner->storageHistory.enabledTarget ||
        owner->lastListed!=right->path() || owner->lastListed.isEmpty()) return;
    const auto &fixed=owner->fixedStorageRoot;
    const auto start=fixed.isEmpty()?owner->lastListed:fixed;
    // restore() accepts only complete snapshots. Changes in the live listing
    // may have marked the saved root stale since then, without changing its age.
    const bool restored=scan.origin==ref && scan.blocks==owner->preferBlocks &&
        scan.entries.value(scan.root).historical && scan.measured.isValid() &&
        (fixed.isEmpty()?scan.entries.value(start).folder:scan.root==fixed);
    if (restored && scan.measured.msecsTo(storageClock())<=qint64(o.storageAgeHours)*3600000) return;
    const auto root=restored?scan.root:start;
    for (const auto &job:analyses)
      if (job->target==ref && job->root==root) return;
    analyzeStorage(right,root,ScanMode::OnOpen);
  };
  analyzeLogical=[&](FilePanel *pane,QString root) { analyzeStorage(pane,root,ScanMode::Details); };
  auto storageReport = [&](FilePanel *pane,auto report) {
    if (busy()) return;
    const auto owner=pane->history;
    const auto &scan=owner->analysis;
    if (scan.root.isEmpty() || scan.selection) { analyzeStorage(pane,pane->path(),ScanMode::Analyze); return; }
    if (scan.running) return;
    if (owner==pane->history && !scan.root.isEmpty()) report(&window,scan);
  };
  auto fileReport = [&](FilePanel *pane,auto report) {
    if (busy()) return;
    const auto owner=pane->history;
    const auto &scan=owner->analysis;
    if (scan.root.isEmpty() || scan.selection) { analyzeStorage(pane,pane->path(),ScanMode::Analyze); return; }
    if (scan.running) return;
    if (owner!=pane->history || scan.root.isEmpty()) return;
    if (scan.summaries) { analyzeLogical(pane,scan.root); return; }
    const auto choice=report(&window,scan);
    if (owner!=pane->history || choice.path.isEmpty()) return;
    if (choice.refresh) { analyzeStorage(pane,choice.path); return; }
    const auto name=QFileInfo(choice.path).fileName();
    pane->setFilter({});
    const auto restoreHidden=qScopeGuard([hidden=gShowHidden] { gShowHidden=hidden; });
    if (name.startsWith('.')) gShowHidden=true;
    if (pane->navigate(storage::parent(choice.path))) pane->selectNames({name});
  };
  auto selectedFolder = [](FilePanel * pane) {
    const auto names=pane->selectedItems();
    if (names.size()==1) {
      auto * e=pane->entryNamed(names.first());
      if (e && e->isDir && !e->isLink) return storage::child(pane->path(),names.first());
    }
    return pane->path();
  };
  auto serverTrash = [&] {
    const int i = tabBar->currentIndex();
    ServerTrash trash(transferSite(), i >= 0 && i < int(tabSessions.size()) ?
        transfer::endpointId(tabSessions[i].endpoint) : QString());
    trash.record=[&,site=actionSite(visibleSession())](QString id,QString from,QString to,bool ok){
      operations.add(id,site,to.isEmpty()?FscText::tr("Permanent deletion"):FscText::tr("Restore"),
                     from,to,ok?FscText::tr("Success"):FscText::tr("Failed"));
    };
    trash.history=[&,site=actionSite(visibleSession())](QString id,QString from,QString result){
      operations.add(id,site,FscText::tr("Server trash cleanup"),from,{},result);
    };
    return trash;
  };
  // Only work on the visible, already connected SFTP session.
  QHash<int,QDateTime> nextCleanup;
  auto *cleanupTimer=new QTimer(&window);
  QObject::connect(cleanupTimer,&QTimer::timeout,&window,[&]{
    if (gTransferRunning.load() || engine::insideEngine() || scheduling || reconnecting ||
        tabSwitching || QApplication::activeModalWidget() || !right->isRemote()) return;
    const auto session=visibleSession();
    const auto now=QDateTime::currentDateTimeUtc();
    if (!session || !productionSite().isEmpty() || nextCleanup.value(session)>now) return;
    auto trash=serverTrash();
    if (!trash.retentionDays() || maintenance::ownsTrash(transferSite(),
        transfer::endpointId(tabSessions[tabBar->currentIndex()].endpoint))) return;
    nextCleanup.insert(session,now.addSecs(3600));
    if (trash.cleanDue(now) && visibleSession()==session) {
      right->history->analysis={};
      right->refresh();
    }
  });
  cleanupTimer->start(60000);
  auto manageTrash = [&] {
    if (busy()) return;
    auto trash = serverTrash();
    if (!right->isRemote() || !trash.available()) {
      appMessage(&window,FscText::tr("Server trash"),FscText::tr("Connect using a saved SFTP profile with non-overwriting rename support."));
      return;
    }
    trash.manage(&window);
    right->history->analysis = {};
    right->refresh();
  };
#ifdef Q_OS_MACOS
  auto localTrash = [&](FilePanel *pane,const QStringList &items,const QString &bundle) {
    const QString root=pane->path();
    const auto title=FscText::tr("Move to Trash");
    if (gConfirmDelete && appMessage(&window,title,
        FscText::tr("Move selected items to the macOS Trash? (%1)").arg(items.size()),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    if (pane->isRemote() || pane->path()!=root) return;
    deletionReview::Targets targets;
    for (const auto &name:items) targets.append(deletionReview::Target{storage::child(root,name),0});
    if (!deletionReview::approve(&window,targets,title,[&] {
          return active==pane && !pane->isRemote() && pane->path()==root && pane->selectedItems()==items;
        })) return;
    QStringList errors;
    quint64 group=0;
    for (const auto &name:items) {
      const auto path=storage::child(root,name);
      QString destination,reason;
      extern bool moveToSystemTrash(const QString &,QString &,QString &);
      const bool allowed=writeGuard::allow(false,path.toStdString());
      if (!allowed) reason=FscText::tr("Write blocked by directory protection");
      const bool ok=allowed && moveToSystemTrash(path,destination,reason);
      if (ok) {
        if (!group) group=beginUndo(pane,title);
        fileUndo.add(group,path,destination);
        fileMarks::relocate(pane->markScope(),path);
        auto &scan=pane->history->analysis;
        if (storage::under(scan.root,path)) scan.erase(path);
      } else {
        errors<<name+" — "+(reason.isEmpty()?FscText::tr("Trash unavailable."):reason);
      }
      logAction(pane,bundle,title,path,destination,ok,group);
    }
    pane->history->analysis.aggregate();
    pane->refresh();
    window.statusBar()->showMessage(FscText::tr("Moved %1/%2 to trash").arg(items.size()-errors.size()).arg(items.size()));
    if (!errors.isEmpty()) appMessage(&window,title,errors.join("\n"));
  };
#endif
  auto deleteSelection = [&](bool permanentLocal) {
    if (permanentLocal && active->isRemote()) return;
    if (busy()) return;
    QStringList sel = active->selectedItems();
    if (sel.isEmpty()) { window.statusBar()->showMessage(FscText::tr("No files selected")); return; }
    auto trash = serverTrash();
    auto *original=active;
    const auto base=active->path();
    const int session=visibleSession();
    const bool remote=active->isRemote();
    auto review=[&](const QString &operation) {
      deletionReview::Targets targets;
      for (const auto &name:sel) targets.append(deletionReview::Target{storage::child(base,name),remote?session:0});
      return deletionReview::approve(&window,targets,operation,[&]{
        return active==original && session==visibleSession() && active->path()==base &&
               active->isRemote()==remote && active->selectedItems()==sel;
      });
    };
    const auto bundle=OperationHistory::group();
#ifdef Q_OS_MACOS
    if (!active->isRemote()) {
      if (!permanentLocal) return localTrash(active,sel,bundle);
      auto *pane=active;
      const auto root=pane->path();
      if (appMessage(&window,FscText::tr("Permanent deletion"),
          FscText::tr("Permanently delete selected items without using the Trash? (%1)").arg(sel.size()),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes ||
          pane!=active || pane->isRemote() || pane->path()!=root) return;
    }
#endif
    if (active->isRemote() && !trash.enabled()) {
      for (const auto &name : sel) {
        if (trash.protectedPath(QDir(active->path()).filePath(name))) {
          appMessage(&window,FscText::tr("Server trash"),FscText::tr("Use Server trash to manage these items."));
          return;
        }
      }
    }
    if (active->isRemote() && trash.enabled()) {
      if (!trash.available()) {
        appMessage(&window,FscText::tr("Server trash"),FscText::tr("Trash unavailable for this connection. Nothing was deleted."));
        return;
      }
      if (gConfirmDelete && appMessage(&window, FscText::tr("Server trash"),
          FscText::tr("Move %n item(s) to server trash?", nullptr, int(sel.size())),
          QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
      if (!review(FscText::tr("Move to server trash")+" · "+trash.path())) return;
      QStringList errors;
      quint64 group=0;
      for (const auto &name : sel) {
        const auto path = QDir(active->path()).filePath(name);
        QString receipt;
        auto result = trash.put(path,&receipt);
        if (result.isEmpty()) {
          if (!group) group=beginUndo(active,FscText::tr("Move to server trash"));
          fileUndo.add(group,path,QDir(trash.path()).filePath(receipt),receipt);
        }
        logAction(active,bundle,FscText::tr("Server trash"),path,QDir(trash.path()).filePath(receipt),result.isEmpty(),group);
        if (result.isEmpty()) fileMarks::relocate(active->markScope(),path);
        if (!result.isEmpty()) errors << name + " — " + result;
      }
      active->history->analysis = {};
      active->refresh();
      window.statusBar()->showMessage(FscText::tr("Moved %1/%2 to trash").arg(sel.size()-errors.size()).arg(sel.size()));
      if (!errors.isEmpty()) appMessage(&window,FscText::tr("Server trash"),errors.join("\n"));
      return;
    }
    if (!permanentLocal && gConfirmDelete && appMessage(&window, FscText::tr("Delete"), FscText::tr("Delete %n item(s)?", nullptr, int(sel.size())),
                                     QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
    if (!review(FscText::tr("Permanent deletion"))) return;
    engine::logLine("[ui] doDelete: " + std::to_string(sel.size()) + " item(s) remote=" + (active->isRemote() ? "1" : "0") + " in '" + s8(active->path()) + "'");
    int ok = 0; std::string err, lastErr;
    auto & scan=active->history->analysis;
    QStringList recheck;
    for (const QString & f : sel) {
      bool r = active->isRemote() ? engine::remoteDelete(s8(f), &err) : engine::localDelete(s8(active->path()), s8(f), &err);
      const auto target=storage::child(active->path(),f);
      logAction(active,bundle,FscText::tr("Permanent deletion"),target,{},r);
      if (r) fileMarks::relocate(active->markScope(),target);
      if (storage::under(scan.root,target)) {
        if (r) scan.erase(target);
        else if (scan.entries.value(target).folder) { scan.invalidate(target); recheck << target; }
        else scan.invalidate(target);
      }
      if (r) ++ok; else lastErr = err;
    }
    if (ok) fileUndo.exclude(FscText::tr("Permanent deletion cannot be reversed."));
    scan.aggregate();
    for (const auto & path : recheck) analyzeStorage(active,path,ScanMode::Automatic);
    engine::logLine("[ui] doDelete done: " + std::to_string(ok) + "/" + std::to_string(sel.size()) + (lastErr.empty() ? "" : (" lastErr=" + lastErr)));
    active->refresh();
    window.statusBar()->showMessage(FscText::tr("Deleted %1/%2 item(s)").arg(ok).arg(sel.size()));
    if (ok < sel.size()) appMessage(&window, FscText::tr("Delete"), FscText::tr("Some items could not be deleted:\n") + u8(lastErr));
  };
  auto doDelete = [&] { deleteSelection(false); };
#ifdef Q_OS_MACOS
  auto deletePermanently = [&] { deleteSelection(true); };
#endif
  // Properties (F9) of the selected entries: permissions, and on servers that allow it owner and group.
  auto doProps = [&] {
    if (busy()) return;
    FilePanel * panel = active;
    const QStringList sel = panel->selectedItems();
    if (sel.isEmpty()) { window.statusBar()->showMessage(FscText::tr("No files selected")); return; }
    PropsRequest rq;
    rq.names = sel; rq.location = panel->path(); rq.remote = panel->isRemote();
    rq.canChangeTime=!rq.remote || engine::remoteCapable(engine::Capability::ChangeTime);
    for (const auto & name : sel) {
      auto * item=panel->entryNamed(name);
      if (!item || item->isLink) { rq.canChangeTime=false; continue; }
      const auto wall=QDateTime::fromSecsSinceEpoch(panellogic::wallSecondsSince1970(item->mtimeSecs),QTimeZone::utc());
      const auto time=rq.remote ? QDateTime(wall.date(),wall.time()) :
          QFileInfo(QDir(rq.location).filePath(name)).lastModified().toLocalTime();
      if (!rq.initialTime.isValid()) rq.initialTime=time;
      else if (rq.initialTime.toSecsSinceEpoch()!=time.toSecsSinceEpoch()) rq.timeMixed=true;
      if (rq.remote && !item->mtimeHasSeconds) rq.minuteResolution=true;
    }
    qint64 bytes = 0; bool sizeKnown = true;
    for (const QString & n : sel)
    {
      const engine::DirEntry * x = panel->entryNamed(n);
      if (x != nullptr && x->isDir) { rq.anyDirectory = true; if (!panel->hasDirSize(n)) sizeKnown = false; }
      bytes += panel->sizeOf(n);
    }
    if (sizeKnown) rq.sizeText = u8(engine::formatSize(bytes)) + (sel.size() > 1 ? QString(" in %1 items").arg(sel.size()) : QString());
    else if (sel.size() > 1) rq.sizeText = QString("%1 items").arg(sel.size());
    const engine::DirEntry * e = panel->entryNamed(sel.first());
    if (e != nullptr && sel.size() == 1)
    {
      rq.linkTarget = u8(e->linkTarget);
      rq.modified = formatPanelTime(e->mtimeSecs, e->mtimeHasSeconds);
    }
    if (panel->isRemote())
    {
      using C = engine::Capability;
      rq.canChangeRights = engine::remoteCapable(C::ChangeMode);
      rq.canChangeOwner = engine::remoteCapable(C::ChangeOwner);
      rq.canChangeGroup = engine::remoteCapable(C::ChangeGroup);
      if (e != nullptr)
      {
        // owner / group as WinSCP shows them: the value the selection shares, and the known ones to choose from
        std::vector<std::string> names; for (const QString & n : sel) names.push_back(s8(n));
        const engine::OwnershipInfo own = engine::remoteOwnership(names);
        rq.owner = u8(own.owner); rq.group = u8(own.group);
        for (const std::string & x : own.owners) rq.owners << u8(x);
        for (const std::string & x : own.groups) rq.groups << u8(x);
        rq.rights = panellogic::octalFromRights(e->rights);
        if (rq.rights < 0) { const std::string oct = engine::remoteFileOctal(e->name); if (!oct.empty()) rq.rights = QString(u8(oct)).toInt(nullptr, 8); }
      }
    }
    else
    {
      LocalFileInfo li;
      if (localFileInfo(panel->path() + "/" + sel.first(), li)) { rq.rights = li.mode; rq.owner = li.owner; rq.group = li.group; }
      rq.canChangeRights = true;
    }
    rq.s3Object=rq.remote && connOpts.protocol==engine::Protocol::S3;
    const auto bundle=OperationHistory::group();
    const auto scope=panel->markScope();
    const auto path=QDir(rq.location).filePath(sel.first());
    rq.s3Report=[&](QString action,bool ok) {logAction(panel,bundle,action,path,path,ok);};
    rq.canAnnotate=sel.size()==1 && !scope.isEmpty();
    if (rq.canAnnotate) rq.note=fileMarks::notes(scope).value(path).toString();
    const PropsResult r = showPropertiesDialog(&window, rq);
    if (!r.accepted) return;
    if (r.batch || (r.anything() && (r.recursive || sel.size()>1))) {
      const auto session=rq.remote?visibleSession():0;
      const auto site=actionSite(session);
      batchProps::run(&window,rq,r,session,[&](QString path,QString result) {
        operations.add(bundle,site,FscText::tr("Properties"),path,{},result);
      });
      panel->refresh();
      panel->selectNames(sel);
      return;
    }
    if (rq.canAnnotate && rq.note!=r.note) {
      if (!fileMarks::saveNote(scope,path,r.note))
        appMessage(&window,FscText::tr("Local note"),FscText::tr("Could not save the local note."));
      for (auto *pane:{left,right}) if (pane->markScope()==scope) pane->refreshNotes();
    }
    if (!r.anything()) return;
    QStringList failures,successes;
    QMap<QString,QString> errors;
    for (const QString & n : sel)
    {
      if (panel->isRemote())
      {
        engine::RemoteProps p;
        p.setRights = r.rightsChanged; p.octal = s8(r.octal); p.addXToDirs = r.addXToDirs;
        p.setOwner = r.ownerChanged; p.owner = s8(r.owner);
        p.setGroup = r.groupChanged; p.group = s8(r.group);
        p.recursive = r.recursive;
        p.setTime = r.timeChanged;
        p.modified = r.modified.toSecsSinceEpoch();
        std::string err;
        if (!engine::remoteSetProperties(s8(n),p,&err)) errors[n]=u8(err);
      }
      else
      {
        const auto path=QDir(panel->path()).filePath(n);
        QString err;
        if (!writeGuard::allow(false,path.toStdString())) { errors[n]=writeGuard::denied; continue; }
        if (r.rightsChanged && !localChmod(path,r.octal.toInt(nullptr,8),&err)) errors[n]=err;
        if (r.timeChanged) {
          const timespec times[]={{0,UTIME_OMIT},{time_t(r.modified.toSecsSinceEpoch()),0}};
          if (::utimensat(AT_FDCWD,QFile::encodeName(path).constData(),times,AT_SYMLINK_NOFOLLOW)!=0)
            errors[n]=QString::fromLocal8Bit(strerror(errno));
        }
      }
    }
    panel->refresh();
    panel->selectNames(sel);
    for (const auto & n : sel) {
      const auto * item=panel->entryNamed(n);
      if (r.timeChanged && !errors.contains(n)) {
        const auto wall=QDateTime(r.modified.date(),r.modified.time(),QTimeZone::utc()).toSecsSinceEpoch();
        const auto difference=item ? qAbs(panellogic::wallSecondsSince1970(item->mtimeSecs)-wall) : 999;
        if (!item || difference>=(rq.remote && !item->mtimeHasSeconds ? 60 : 1))
          errors[n]=FscText::tr("Could not verify modification time");
      }
      logAction(panel,bundle,FscText::tr("Properties"),QDir(panel->path()).filePath(n),{},!errors.contains(n));
      if (errors.contains(n)) failures << n+" — "+errors[n];
      else successes << n;
    }
    window.statusBar()->showMessage(FscText::tr("Properties changed for %1 of %2 item(s)").arg(successes.size()).arg(sel.size()));
    if (!failures.isEmpty())
      appMessage(&window,FscText::tr("Properties"),FscText::tr("Failed")+"\n"+failures.join("\n")+
                 (successes.isEmpty()?QString():"\n\n"+FscText::tr("Changed")+"\n"+successes.join("\n")));
  };

  // New > Link (Ctrl+Alt+F6): a symbolic (or hard) link in the active panel's directory.
  auto createLink = [&](FilePanel * panel, const QString & name, const QString & target, bool symbolic) -> bool {
    QString error;
    bool ok;
    if (panel->isRemote()) { std::string err; ok = engine::remoteCreateLink(s8(name), s8(target), symbolic, &err); error = u8(err); }
    else ok = localCreateLink(panel->path() + "/" + name, target, symbolic, panel->path(), &error);
    panel->refresh();
    if (ok) { panel->selectNames(QStringList(name)); window.statusBar()->showMessage(FscText::tr("Created link ") + name); }
    else
    {
      window.statusBar()->showMessage(FscText::tr("Create link failed"));
      appMessage(&window, FscText::tr("Add Link"), FscText::tr("Error creating link \"%1\".\n\n%2").arg(name, error.trimmed().isEmpty() ? FscText::tr("The operation failed.") : error.trimmed()));
    }
    return ok;
  };
  auto editableLink = [](FilePanel * pane) {
    const auto names=pane->selectedItems();
    auto * file=names.size()==1 ? pane->entryNamed(names.first()) : nullptr;
    return file && file->isLink && (!pane->isRemote() || engine::canReplaceLink());
  };
  auto editLink = [&] {
    auto * pane=active;
    if (busy() || !editableLink(pane)) return;
    const auto owner=pane->history;
    const auto name=pane->selectedItems().first();
    const auto folder=pane->path();
    const auto path=QDir(folder).filePath(name);
    const bool remote=pane->isRemote();
    const auto title=FscText::tr("Edit link target");
    auto read=[remote](const QString & file) {
      if (remote) return u8(engine::remoteLinkText(s8(file)));
      QByteArray bytes(65536,0);
      const auto n=::readlink(QFile::encodeName(file),bytes.data(),bytes.size());
      if (n<=0 || n>=bytes.size()) return QString();
      bytes.truncate(n);
      const auto decoded=QFile::decodeName(bytes);
      return QFile::encodeName(decoded)==bytes ? decoded : QString();
    };
    const auto old=read(path);
    if (old.isEmpty()) { appMessage(&window,title,FscText::tr("Cannot read the current link target.")); return; }
    bool accepted=false;
    const auto target=QInputDialog::getText(&window,title,name,QLineEdit::Normal,old,&accepted);
    if (!accepted || target==old) return;
    if (target.isEmpty() || target.contains(QChar::Null) || target.contains('\r') || target.contains('\n') ||
        owner!=pane->history || pane->path()!=folder) {
      appMessage(&window,title,FscText::tr("Invalid target or changed session."));
      return;
    }
    const auto resolved=QDir::cleanPath(QDir(folder).absoluteFilePath(target));
    bool exists=!remote && QFileInfo::exists(resolved);
    if (remote) {
      std::string error;
      auto info=transfer::inspectPath(resolved,true,error);
      exists=error.empty() && info.exists && !info.link;
    }
    if ((!exists || resolved==path) && appMessage(&window,title,
         FscText::tr("Cannot verify target %1. Keep this target anyway?").arg(target),
         QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    const auto tmp=QDir(folder).filePath(".freescp-link-"+QUuid::createUuid().toString(QUuid::WithoutBraces));
    bool ok=false;
    if (owner==pane->history && pane->path()==folder && read(path)==old) {
      if (remote) ok=engine::replaceRemoteLink(s8(path),s8(tmp),s8(old),s8(target));
      else if (writeGuard::allow(false,tmp.toStdString()) && ::symlink(QFile::encodeName(target),QFile::encodeName(tmp))==0) {
        ok=writeGuard::allow(false,path.toStdString()) && read(tmp)==target && read(path)==old && ::rename(QFile::encodeName(tmp),QFile::encodeName(path))==0;
        if (!ok && read(tmp)==target) ::unlink(QFile::encodeName(tmp));
      }
    }
    pane->refresh();
    pane->selectNames({name});
    if (!ok) appMessage(&window,title,FscText::tr("Link changed or atomic replacement unavailable. Check the refreshed listing."));
  };
  auto doNewLink = [&] {
    if (busy()) return;
    FilePanel * panel = active;
    using C = engine::Capability;
    const bool canSym = !panel->isRemote() || engine::remoteCapable(C::SymbolicLink);
    const bool canHard = !panel->isRemote() || engine::remoteCapable(C::HardLink);
    if (!canSym && !canHard) { appMessage(&window, FscText::tr("Add Link"), FscText::tr("The server does not support links.")); return; }
    const auto sel=panel->selectedItems();
    const auto *item=sel.size()==1?panel->entryNamed(sel.first()):nullptr;
    const auto initial=item && !item->isParent && (canSym || (!item->isDir && !item->isLink))?sel.first():QString();
    newEntry(FscText::tr("New link"),"link",[&,initial,canSym,canHard](FilePanel *pane,QString name) -> QString {
      auto valid=[&,pane,dir=pane->path(),session=visibleSession(),owner=pane->history] {
        return !busy() && pane==active && pane->path()==dir && visibleSession()==session && pane->history==owner;
      };
      pane->pickLink(name,initial,canSym,canHard,valid,[&,pane,name](QString target,bool symbolic) {
        createLink(pane,name,target,symbolic);
      });
      return {};
    });
  };

  // Duplicate (Shift+F5) / Move To (Shift+F6): copy or move within the same side - on the server for
  // a remote panel (nothing is downloaded), on this machine for a local one.
  auto copyOrMoveWithin = [&](FilePanel * panel, bool move, const QStringList & names, const QString & targetDir, const QString & newName) -> bool {
    int ok = 0; QString lastErr;
    quint64 group=0;
    const auto bundle=OperationHistory::group();
    const QString tdir = resolveTarget(panel, targetDir);      // "archive" = a directory below this one, never "/"
    for (const QString & n : names)
    {
      const int before=ok;
      const QString nn = (names.size() == 1 && !newName.isEmpty()) ? newName : n;
      std::string checkError;
      const bool reversible=move && (panel->isRemote()?
         (engine::exclusiveRenameSupported() && fileUndo.enabled(visibleSession()) &&
          !transfer::inspectPath(QDir(tdir).filePath(nn),true,checkError).exists && checkError.empty()):
         FileUndo::sameDevice(QDir(panel->path()).filePath(n),QDir(tdir).filePath(nn)));
      if (panel->isRemote())
      {
        std::string err;
        versions::Backup backup(true);
        if (!backup.take(QDir(tdir).filePath(nn))) { lastErr=FscText::tr("Unable to back up destination."); continue; }
        const bool r = move ? engine::remoteMoveTo(s8(n), s8(tdir), s8(nn), &err) : engine::remoteDuplicate(s8(n), s8(tdir), s8(nn), &err);
        if (r) { ++ok; backup.finish(); } else lastErr = u8(err);
      }
      else
      {
        QString err;
        if (localCopyOrMove(panel->path() + "/" + n, tdir + (tdir.endsWith('/') ? "" : "/") + nn, move, &err)) ++ok; else lastErr = err;
      }
      auto &scan=panel->history->analysis;
      const auto from=storage::child(panel->path(),n);
      const auto target=storage::child(tdir,nn);
      if (move && ok>before && !reversible && !group)
        fileUndo.exclude(FscText::tr("Only verified moves to an unused path on the same filesystem are reversible."));
      if (reversible && ok>before) {
        if (!group) group=beginUndo(panel,FscText::tr("Move"));
        fileUndo.add(group,from,target);
      }
      logAction(panel,bundle,move?FscText::tr("Move"):FscText::tr("Copy"),from,target,ok>before,group);
      if (move && ok>before) fileMarks::relocate(panel->markScope(),from,target);
      if (move && from!=target) scan.change(from,true,ok>before);
      scan.change(target,false,ok>before);
    }
    storage::reconcile(panel->history->analysis,panel->isRemote());
    left->refresh(); right->refresh();
    const QString verb = move ? "Moved" : "Duplicated";
    window.statusBar()->showMessage(FscText::tr("%1 %2 of %3 item(s)").arg(verb).arg(ok).arg(names.size()));
    if (ok < names.size())
      appMessage(&window, move ? "Move" : "Duplicate",
                 QString("%1 of %2 item(s) could not be %3.\n\n%4").arg(names.size() - ok).arg(names.size()).arg(move ? "moved" : "duplicated", lastErr.trimmed()));
    return ok == names.size();
  };
  for (auto *dst:{left,right}) dst->dropAt=[&,dst](FilePanel *src,QStringList names,
                                                     QString dest,bool move,FilePanel::DropCheck valid) {
    if (busy()) return;
    const auto session=visibleSession();
    engine::TransferSettings settings;
    Review review;
    auto target=showCopyDialog(move?FscText::tr("Move"):FscText::tr("Copy"),src,dst,names,dest,settings,move,true,&review);
    if (target!=dest || session!=visibleSession() || busy() || !valid()) return;
    if (src==dst && src->isRemote()) {
      if (names.size()==1 && s3Folder(src,names.first())) {
        runPrefix(src,names.first(),QDir(dest).filePath(names.first()),move);
        return;
      }
      if (!move) {
        // Copy-data handles files only. Use the same guarded tree copy as Duplicate
        // for folders, including mixed selections, without changing the panel CWD.
        QStringList files;
        const bool direct=engine::remoteCapable(engine::Capability::RemoteCopy);
        const auto from=src->path();
        for (const auto &name:names) {
          const auto *entry=src->entryNamed(name);
          if (!entry || from!=src->path() || visibleSession()!=session) return;
          if (!entry->isDir && direct) { files<<name; continue; }
          const auto source=QDir(from).filePath(name);
          const auto result=duplicateTree(&window,source,dest,name,true,!entry->isDir);
          logAction(src,{},FscText::tr("Copy"),source,QDir(dest).filePath(name),result.isEmpty());
          if (!result.isEmpty()) {
            src->refresh();
            appMessage(&window,FscText::tr("Duplicate"),result);
            return;
          }
        }
        if (files.isEmpty()) { src->refresh(); return; }
        if (visibleSession()!=session || !valid()) return;
        names=files;
      }
      if (!engine::remoteCapable(move?engine::Capability::RemoteMove:engine::Capability::RemoteCopy)) {
        appMessage(&window,FscText::tr("Error"),FscText::tr("Operation not supported by the server."));
        return;
      }
      copyOrMoveWithin(src,move,names,dest,{});
      return;
    }
    QStringList paths;
    for (const auto &name:names) paths<<QDir(src->path()).filePath(name);
    submitReview(review,paths,dest,src->isRemote(),dst->isRemote(),move,settings);
  };
  auto doCopyOrMoveWithin = [&](bool move) {
    if (busy()) return;
    FilePanel * panel = active;
    const QStringList sel = panel->selectedItems();
    if (sel.isEmpty()) { window.statusBar()->showMessage(FscText::tr("No files selected")); return; }
    if (sel.size()==1 && s3Folder(panel,sel.first())) {
      QString directory=panel->path(),name=move?sel.first():FscText::tr("%1 copy").arg(sel.first());
      const auto session=visibleSession();
      if (showRemoteCopyDialog(&window,move,sel,directory,name) && session==visibleSession() && !busy())
        runPrefix(panel,sel.first(),QDir(resolveTarget(panel,directory)).filePath(name),move);
      return;
    }
    if (!move) {
      for (const auto & name : sel) {
        const auto * entry = panel->entryNamed(name);
        if (!entry || entry->isLink) {
          appMessage(&window, FscText::tr("Duplicate"), FscText::tr("Invalid source or symbolic link."));
          return;
        }
        if (!entry->isDir) continue;
        if (sel.size() != 1) {
          appMessage(&window, FscText::tr("Duplicate"), FscText::tr("Select one folder to duplicate."));
          return;
        }
        const auto source = QDir(panel->path()).filePath(name);
        QString directory = panel->path(), proposed = FscText::tr("%1 copy").arg(name);
        const auto session = visibleSession();
        if (!showRemoteCopyDialog(&window, false, {source}, directory, proposed) ||
            session != visibleSession() || busy()) return;
        const auto result = duplicateTree(&window, source, resolveTarget(panel, directory), proposed, panel->isRemote());
        logAction(panel,{},FscText::tr("Copy"),source,QDir(resolveTarget(panel,directory)).filePath(proposed),result.isEmpty());
        panel->refresh();
        if (!result.isEmpty()) appMessage(&window, FscText::tr("Incomplete duplicate"), result);
        else window.statusBar()->showMessage(FscText::tr("Duplicated %1").arg(source));
        return;
      }
    }
    if (!move && panel->isRemote() && sel.size()==1 && curTab>=0 && curTab<int(tabSessions.size()) &&
        tabSessions[curTab].endpoint.protocol==engine::Protocol::Ftp &&
        !engine::remoteCapable(engine::Capability::RemoteCopy)) {
      const auto session=visibleSession();
      const auto source=QDir(panel->path()).filePath(sel.first());
      QString directory=panel->path(),proposed=FscText::tr("%1 copy").arg(sel.first());
      if (!showRemoteCopyDialog(&window,false,{source},directory,proposed) ||
          session!=visibleSession() || session!=engine::activeSessionId() || busy()) return;
      gTransferRunning=true;
      const auto result=duplicateTree(&window,source,resolveTarget(panel,directory),proposed,true,true);
      logAction(panel,{},FscText::tr("Copy"),source,QDir(resolveTarget(panel,directory)).filePath(proposed),result.isEmpty());
      gTransferRunning=false;
      panel->refresh();
      dispatch();
      if (!result.isEmpty()) appMessage(&window,FscText::tr("Incomplete duplicate"),result);
      else window.statusBar()->showMessage(FscText::tr("Duplicated %1").arg(source));
      return;
    }
    if (panel->isRemote() && !engine::remoteCapable(move ? engine::Capability::RemoteMove : engine::Capability::RemoteCopy))
    { appMessage(&window, move ? "Move" : "Duplicate", move ? "The server does not support moving files." : "The server does not support duplicating files."); return; }
    QString targetDir = panel->path(), newName = sel.size() == 1 ? sel.first() : QString();
    if (!showRemoteCopyDialog(&window, move, sel, targetDir, newName)) return;
    copyOrMoveWithin(panel, move, sel, targetDir, newName);
  };

  std::function<void(QString)> dashboardDetails;
  QPointer<serverResources::Dashboard> dashboard;
  auto dashboardTarget=[&] {
    const auto index=tabBar->currentIndex();
    if (engine::credentialsLocked || index<0 || index>=int(tabSessions.size())) return serverResources::Target{};
    const auto &tab=tabSessions[index];
    if (tab.session<0 || tab.lost || !tab.sessionId) return serverResources::Target{};
    const auto &e=tab.endpoint;
    return serverResources::Target{tab.sessionId,tab.siteId,u8(e.user)+"@"+u8(e.host)+":"+QString::number(e.port)};
  };
  QMap<int,QPointer<serverAlerts::Monitor>> monitors;
  auto openAlerts=[&] {
    const auto target=dashboardTarget();
    if (!target.id) {
      window.statusBar()->showMessage(FscText::tr("Background connection unavailable."),6000);
      return;
    }
    const auto &tab=tabSessions[tabBar->currentIndex()];
    auto &monitor=monitors[target.id];
    if (!monitor) {
      auto host=u8(tab.endpoint.host);
      if (!QRegularExpression("^[a-zA-Z0-9._:-]+$").match(host).hasMatch()) host=FscText::tr("Server");
      monitor=new serverAlerts::Monitor(&window,target.id,tab.siteId+"@"+transfer::endpointId(tab.endpoint),
        host+":"+QString::number(tab.endpoint.port),[&,id=target.id]{
          return !engine::credentialsLocked && std::any_of(tabSessions.begin(),tabSessions.end(),
              [id](const auto &t){return t.sessionId==id && t.session>=0 && !t.lost;});
        });
      monitor->setAttribute(Qt::WA_DeleteOnClose);
    }
    monitor->show();
    monitor->raise();
  };
  auto openDashboard=[&] {
    if (!dashboard) {
      dashboard=new serverResources::Dashboard(&window,dashboardTarget);
      dashboard->details=dashboardDetails;
      QObject::connect(tabBar,&QTabBar::currentChanged,dashboard,[&]{if (dashboard) dashboard->sync();});
    }
    dashboard->show();
    dashboard->sync();
    dashboard->raise();
  };

  auto deploymentProfiles=[&] {
    if (busy() || engine::credentialsLocked) return;
    deployment::Editor dialog(&window,left->path(),transferSite(),right->isRemote()?right->path():"/");
    if (dialog.exec()!=QDialog::Accepted) return;
    const auto p=dialog.chosen;
    const auto ref=p.resolve();
    auto ready=[&] {
      const auto i=tabBar->currentIndex();
      return i>=0 && i<int(tabSessions.size()) && tabSessions[i].siteId==p.site && !tabSessions[i].lost &&
        visibleSession()==tabSessions[i].sessionId && visibleSession()==engine::activeSessionId() &&
        engine::remoteConnected() && transfer::endpointId(tabSessions[i].endpoint)==p.endpoint;
    };
    if (!p.valid() || ref.id.isEmpty() || busy() || engine::credentialsLocked) return;
    if (!ready()) {
      engine::ConnectOptions options;
      if (!loadSite(ref.name,options) || u8(options.siteId)!=ref.id || deployment::fingerprint(options)!=p.endpoint) return;
      options.remoteDir.clear();
      options.localDir.clear();
      if (!connectWith(options)) return;
    }
    if (!ready() || !p.valid() || !right->isRemote()) return;
    if (dialog.review) {
      deployment::Preview preview(&window,p,visibleSession());
      preview.exec();
      if (ready()) right->refresh();
    } else if (right->navigate(p.path)) left->navigate(p.root);
  };

  auto uploadGit=[&] {
    const auto session=dashboardTarget();
    const auto folder=right->path();
    const auto source=left->path();
    auto allowed=[&] {
      return !busy() && !engine::credentialsLocked && session.id && session.id==visibleSession() &&
        session.id==engine::activeSessionId() && engine::remoteConnected() &&
        right->isRemote() && !left->isRemote() && right->path()==folder && left->path()==source &&
        engine::sessionWriteAllowed();
    };
    const auto title=FscText::tr("Upload Git changes");
    const auto blocked=FscText::tr("Action blocked. Check the session and write access.");
    if (!allowed()) {appMessage(&window,title,blocked);return;}
    localGit::Transfer dialog(&window,source,session.address+" · "+folder);
    if (dialog.exec()!=QDialog::Accepted || dialog.plan.paths.empty()) return;
    if (!allowed()) {appMessage(&window,title,blocked);return;}
    for (const auto &entry:dialog.plan.entries)
      if (!writeGuard::allow(true,s8(QDir(folder).filePath(entry.path)))) {appMessage(&window,title,blocked);return;}
    auto settings=profileTransfers(transferSite());
    settings.mode=0;
    settings.resume=2;
    settings.fileNameCase=0;
    settings.namePolicy=0;
    settings.newerOnly=false;
    settings.targetName.clear();
    submit(dialog.plan.paths,folder,false,true,false,false,0,&settings,{},nullptr,{},nullptr,-1,true,dialog.plan.stage);
  };
  auto openMounts=[&] {
    serverResources::Mounts dialog(&window,dashboardTarget,[&]{return right->path();},[&](QString path){
      QString error;
      return right->isRemote() && right->navigate(path,&error);
    });
    dialog.exec();
  };
  auto openCron=[&] {
    serverResources::Cron dialog(&window,dashboardTarget());
    dialog.exec();
  };
  QPointer<serverResources::Services> services;
  auto openServices=[&] {
    if (!services) services=new serverResources::Services(&window,dashboardTarget);
    services->show();
    services->raise();
  };
  QPointer<serverResources::Containers> containers;
  auto openContainers=[&] {
    if (!containers) containers=new serverResources::Containers(&window,dashboardTarget);
    containers->show();
    containers->raise();
  };
  QPointer<serverResources::Processes> processes;
  auto openProcesses=[&] {
    if (!processes) processes=new serverResources::Processes(&window,dashboardTarget);
    processes->show();
    processes->raise();
  };
  dashboardDetails=[&](QString key) {
    if (key=="services") openServices();
    if (key=="processes") openProcesses();
    if (key=="containers") openContainers();
    if (key=="cron") openCron();
    if (key=="mounts") openMounts();
  };
  auto serverSources=[&] {
    QList<serverResources::Source> sources;
    for (int i=0;i<int(tabSessions.size());++i) {
      const auto &tab=tabSessions[i];
      if (!tab.sessionId) continue;
      const auto &e=tab.endpoint;
      sources.append({tab.sessionId,tabBar->tabText(i),u8(e.user)+"@"+u8(e.host)+":"+QString::number(e.port),
                      tab.session>=0 && !tab.lost,tab.siteId+"@"+transfer::endpointId(e)});
    }
    return sources;
  };
  QPointer<serverResources::StorageComparison> storageComparison;
  auto openStorageComparison=[&] {
    if (!storageComparison) storageComparison=new serverResources::StorageComparison(&window,serverSources,[&](int id,QString path){
      if (engine::credentialsLocked || busy()) return false;
      for (int i=0;i<int(tabSessions.size());++i) {
        const auto &tab=tabSessions[i];
        if (tab.sessionId!=id || tab.lost || tab.session<0) continue;
        tabBar->setCurrentIndex(i);
        QString error;
        return visibleSession()==id && right->isRemote() && right->navigate(path,&error);
      }
      return false;
    });
    storageComparison->show();
    storageComparison->raise();
  };
  QPointer<serverSearch::Dialog> serverFinder;
  std::function<void(int)> showSearchLine;
  auto openServerSearch=[&] {
    if (serverFinder) {serverFinder->raise();return;}
    QList<serverSearch::Target> sources;
    for (auto source:serverSources()) {
      if (!source.online || !engine::storageProbe(source.id)) continue;
      for (const auto &tab:tabSessions) if (tab.sessionId==source.id) {
        const auto path=tab.otherHistory->lastListed;
        sources.append({source.id,source.label+" · "+source.address+" #"+QString::number(source.id),
                        path.isEmpty()?QStringLiteral("/"):path});
      }
    }
    if (sources.isEmpty()) {
      window.statusBar()->showMessage(FscText::tr("Background connection unavailable."),6000);
      return;
    }
    serverFinder=new serverSearch::Dialog(&window,sources,[&](int id,QString path,int line) {
      if (engine::credentialsLocked || busy()) return false;
      for (int i=0;i<int(tabSessions.size());++i) {
        const auto &tab=tabSessions[i];
        if (tab.sessionId!=id || tab.lost || tab.session<0) continue;
        tabBar->setCurrentIndex(i);
        const auto name=QFileInfo(path).fileName();
        QString error;
        if (visibleSession()!=id || !right->isRemote() || !right->navigate(QFileInfo(path).path(),&error) ||
            id!=visibleSession()) return false;
        right->selectNames({name});
        if (!right->selectedItems().contains(name)) return false;
        right->view()->setFocus();
        right->onActivated();
        window.raise();
        if (line>0) showSearchLine(line);
        return true;
      }
      return false;
    });
    serverFinder->setAttribute(Qt::WA_DeleteOnClose);
    serverFinder->show();
  };
  QPointer<serverResources::Comparison> comparison;
  auto openComparison=[&] {
    if (!comparison) {
      comparison=new serverResources::Comparison(&window,serverSources,[&](int id){
        if (engine::credentialsLocked || busy()) return;
        for (int i=0;i<int(tabSessions.size());++i)
          if (tabSessions[i].sessionId==id && !tabSessions[i].lost && tabSessions[i].session>=0) {
            tabBar->setCurrentIndex(i);
            if (visibleSession()==id) openDashboard();
            return;
          }
      });
    }
    comparison->show();
    comparison->raise();
  };

  // Server and Protocol Information (the session's protocol, encryption, capabilities, free space).
  auto doSessionInfo = [&] {
    if (!engine::remoteConnected()) { appMessage(&window, FscText::tr("Server and Protocol Information"), FscText::tr("Connect a remote session first.")); return; }
    if (busy()) return;
    FilePanel * rp = right->isRemote() ? right : left;
    showSessionInfoDialog(&window, engine::sessionInformation(), rp->path(),
      [&](const QString & path, engine::SpaceInfo & si, QString * error) -> bool {
        std::string err; const bool ok = engine::remoteSpaceAvailable(s8(path), si, &err);
        if (!ok && error) *error = u8(err);
        return ok;
      },visibleSession(),connHost+":"+QString::number(connPort));
  };

  // The file to hand to another application: a remote file is downloaded to its own temporary
  // directory and watched - every save uploads it again. "" when the download failed (reported).
  auto fileForOutside = [&](const QString & f, const QString & what,bool text=false) -> QString {
    if (!active->isRemote()) return QDir(active->path()).filePath(f);
    const auto directory=active->path();
    const int session=engine::activeSessionId();
    static int openSeq = 0;      // one directory per opened file: same-named files of two directories stay apart
    QString tmp = privateTempDir(QString("open/%1").arg(++openSeq));
    std::string err;
    window.statusBar()->showMessage(FscText::tr("Opening ") + f + "\xE2\x80\xA6");
    QApplication::processEvents();
    if (tmp.isEmpty() || session!=engine::activeSessionId() || !active->isRemote() || active->path()!=directory) return {};
    if (!engine::downloadFromRemote(engine::joinPath(s8(directory), s8(f)), s8(tmp), &err, true))
    { appMessage(&window, what, "Could not download: " + u8(err)); return QString(); }
    const QString localPath = tmp + "/" + f;
    // watch the temp copy: any save (this app's editor or an external one) re-uploads it
    if (text) {
      watchedRemoteVersion[localPath]=editguard::version(localPath,false);
      if (watchedRemoteVersion[localPath].size()!=64 || !convertEditorText(localPath,false,watchedCRLF[localPath])) {
        appMessage(&window,what,FscText::tr("Cannot convert this file. Open it in binary mode."));
        return {};
      }
    }
    watchedVersion[localPath]=editguard::version(localPath,false);
    if (watchedVersion[localPath].size()!=64) return {};
    (*watchRemoteDir)[localPath] = directory;
    (*watchSession)[localPath] = session;
    if (!watcher->files().contains(localPath)) watcher->addPath(localPath);
    return localPath;
  };
  std::function<bool(QString)> systemOpen=[](QString path) { return !uiScripted() && QDesktopServices::openUrl(QUrl::fromLocalFile(path)); };
  std::function<QString(QString)> alternativeApp=[&](QString missing) {
    if (appMessage(&window,FscText::tr("Application unavailable"),
        FscText::tr("Cannot open with %1. Choose another application?").arg(missing),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return QString();
    return QFileDialog::getOpenFileName(&window,FscText::tr("Choose application"));
  };
  auto followLog=[&] {
    if (busy() || !active->isRemote() || engine::credentialsLocked) return;
    const auto files=active->selectedFiles();
    if (files.size()!=1) {window.statusBar()->showMessage(FscText::tr("Select one file to preview"));return;}
    const auto *entry=active->entryNamed(files.first());
    if (!entry || entry->isLink || entry->isDir) return;
    liveLog::Viewer viewer(&window,active->spaceSession?active->spaceSession:visibleSession(),
                           QDir(active->path()).filePath(files.first()));
    viewer.exec();
  };
  auto *previewDock=new PreviewDock(&window,[&]{return active;},visibleSession,tabBar);
  for (auto *pane : {left,right}) {
    const auto activate=pane->onActivated;
    pane->onActivated=[&,activate,pane] {
      const bool changed=active!=pane;
      activate();
      if (changed) previewDock->schedule();
    };
    auto refresh=[&,pane]{if (pane==active) previewDock->schedule();};
    QObject::connect(pane->view()->selectionModel(),&QItemSelectionModel::selectionChanged,previewDock,refresh);
    QObject::connect(pane->view()->model(),&QAbstractItemModel::modelReset,previewDock,refresh);
  }
  auto doPreview = [&] {
    if (busy()) return;
    auto *pane = active;
    const auto selection = pane->selectedFiles();
    if (selection.size()!=1) {
      window.statusBar()->showMessage(FscText::tr("Select one file to preview"));
      return;
    }
    const auto name = selection.first();
    const auto dir = pane->path();
    const auto *entry = pane->entryNamed(name);
    if (!entry || entry->isLink || entry->isDir) return;
    if (entry->size>64*1024*1024) {
      appMessage(&window,FscText::tr("Preview"),FscText::tr("Preview size limit is 64 MiB."));
      return;
    }
    const int index = tabBar->currentIndex();
    const int session = visibleSession();
    auto current = [&] {
      return tabBar->currentIndex()==index && visibleSession()==session && pane==active &&
             pane->path()==dir && pane->selectedFiles()==selection;
    };
    PreviewSource source;
    QString failure;
    if (!source.load(&window,QDir(dir).filePath(name),pane->isRemote(),current,failure)) {
      if (current() && !failure.isEmpty()) appMessage(&window,FscText::tr("Preview"),failure);
      return;
    }
    if (!current()) return;
    PreviewDialog dialog(&window);
    if (!dialog.load(source.path)) {
      appMessage(&window,FscText::tr("Preview"),FscText::tr("Unsupported, damaged or oversized file."));
      return;
    }
    if (current()) dialog.exec();
  };
#ifdef __APPLE__
  QuickLook quickLook;
  std::unique_ptr<PreviewSource> quickSource;
  QTimer quickChange;
  quickChange.setSingleShot(true);
  QList<QAction*> quickEscapes;
  bool quickActive = false, quickLoading = false;
  int quickIndex=0;
  quint64 quickGeneration=0;
  QStringList quickNames;
  auto quickSelection=[](FilePanel *pane) {
    const auto selected=pane->selectedFiles();
    const QSet<QString> wanted(selected.cbegin(),selected.cend());
    QStringList ordered;
    for (const auto &entry:pane->entries()) if (wanted.contains(u8(entry.name))) ordered<<u8(entry.name);
    return ordered;
  };
  auto endQuick = [&] {
    quickActive = false;
    ++quickGeneration;
    quickNames.clear();
    quickIndex=0;
    for (auto *action : quickEscapes) action->setEnabled(false);
    quickChange.stop();
    quickLook.close();
    quickSource.reset();
  };
  auto showQuick = [&] {
    if (quickLoading) return;
    if (!quickActive || busy()) { endQuick(); return; }
    auto *pane = active;
    auto names=quickSelection(pane);
    if (names.isEmpty()) {endQuick();return;}
    if (names!=quickNames) {quickNames=names;quickIndex=0;}
    const auto name=names.at(quickIndex);
    const auto token=++quickGeneration;
    const bool multi=names.size()>1;
    const auto title=multi?QString("%1 / %2 · %3").arg(quickIndex+1).arg(names.size()).arg(name):name;
    const auto dir = pane->path();
    const auto id = visibleSession();
    const int index = tabBar->currentIndex();
    const auto *entry=pane->entryNamed(name);
    const bool readable=entry && !entry->isLink && !entry->isDir;
    if (!readable && !multi) {endQuick();return;}
    auto current = [&] {
      return quickActive && token==quickGeneration && pane==active && index==tabBar->currentIndex() &&
             id==visibleSession() && dir==pane->path();
    };
    quickLoading = true;
    auto source = std::make_unique<PreviewSource>();
    QString error;
    const auto path=QDir(dir).filePath(name);
    const bool ready=readable && (pane->isRemote() || QFileInfo(path).isReadable()) &&
        source->load(&window,path,pane->isRemote(),current,error);
    quickLoading = false;
    if (!current()) {
      if (quickActive) quickChange.start(120);
      return;
    }
    pane->view()->setFocus(Qt::OtherFocusReason);
    if (multi && !ready && (!error.isEmpty() || !readable || !pane->isRemote())) {
      quickSource.reset();
      if (!quickLook.show({},endQuick,title+" · "+(error.isEmpty()?FscText::tr("Preview unavailable"):error))) endQuick();
      return;
    }
    if (!ready || !quickLook.show(source->path,endQuick,title)) {
      endQuick();
      if (ready) doPreview();
      else if (!error.isEmpty()) appMessage(&window,FscText::tr("Preview"),error);
      return;
    }
    quickSource = std::move(source);
    for (auto *action : quickEscapes) action->setEnabled(true);
  };
  QObject::connect(&quickChange,&QTimer::timeout,&quickChange,showQuick);
  struct QuickKeys final:QObject {
    std::function<bool(QObject*,QKeyEvent*)> handle;
    bool eventFilter(QObject *obj,QEvent *event) override {
      return event->type()==QEvent::KeyPress && handle(obj,static_cast<QKeyEvent*>(event));
    }
  } quickKeys;
  quickKeys.handle=[&](QObject *obj,QKeyEvent *event) {
    if (!quickActive || event->modifiers()!=Qt::NoModifier ||
        (obj!=active->view() && !(quickLoading && qobject_cast<QProgressDialog*>(QApplication::activeModalWidget()))))
      return false;
    const int key=event->key();
    if (key==Qt::Key_Escape || key==Qt::Key_Space) {endQuick();return true;}
    if (quickNames.size()<2 || (key!=Qt::Key_Left && key!=Qt::Key_Right)) return false;
    const int next=quickIndex+(key==Qt::Key_Right?1:-1);
    if (next>=0 && next<quickNames.size()) {
      quickIndex=next;
      ++quickGeneration;
      quickChange.start(80);
    }
    return true;
  };
  qApp->installEventFilter(&quickKeys);
  for (auto *pane : {left,right}) {
    auto *view = pane->view();
    auto *space = new QAction(view);
    space->setShortcut(QKeySequence(Qt::Key_Space));
    space->setShortcutContext(Qt::WidgetShortcut);
    space->setAutoRepeat(false);
    shortcuts::bind("quickLook",FscText::tr("Quick Look"),space,shortcuts::Panel);
    view->addAction(space);
    QObject::connect(space,&QAction::triggered,&quickChange,[&,pane] {
      if (quickActive) endQuick();
      else if (pane==active) { quickActive=true; showQuick(); }
    });
    auto *escape = new QAction(view);
    escape->setEnabled(false);
    quickEscapes.append(escape);
    escape->setShortcut(QKeySequence(Qt::Key_Escape));
    escape->setShortcutContext(Qt::WidgetShortcut);
    view->addAction(escape);
    QObject::connect(escape,&QAction::triggered,&quickChange,endQuick);
    QObject::connect(view->selectionModel(),&QItemSelectionModel::selectionChanged,&quickChange,[&,pane] {
      if (!quickActive || pane!=active) return;
      ++quickGeneration;
      quickLook.close();
      quickSource.reset();
      quickChange.start(120);
    });
  }
  QObject::connect(tabBar,&QTabBar::currentChanged,&quickChange,endQuick);
  QObject::connect(qApp,&QApplication::focusChanged,&quickChange,[&](QWidget*, QWidget *now) {
    if (quickActive && !quickLoading && now && now!=active->view() && !QApplication::activeModalWidget()) endQuick();
  });
#endif
  auto doOpen = [&] {
    if (busy()) return;
    QStringList sel = active->selectedFiles();
    if (sel.size() != 1) { window.statusBar()->showMessage(FscText::tr("Select one file to open")); return; }
    QString f = sel.first();
    auto remember=openedFile(f);
    const QString localPath = fileForOutside(f, "Open");
    if (localPath.isEmpty()) return;
    const auto program=openRules::program(f);
    if (program.isEmpty()) {
      if (!systemOpen(localPath)) return;
    } else if (!openRules::launch(program,localPath)) {
      const auto alternative=alternativeApp(program);
      if (alternative.isEmpty()) return;
      if (!openRules::launch(alternative,localPath)) {
        appMessage(&window,FscText::tr("Open"),FscText::tr("Could not start the selected application."));
        return;
      }
    }
    remember();
    window.statusBar()->showMessage(active->isRemote() ? ("Opened " + f + " (auto-uploads on save)") : ("Opened " + f));
  };
  // F4 with an external editor or the associated application (Preferences > Editors).
  auto editOutside = [&](const QString & f, const exteditor::Editor & e) {
    auto remember=openedFile(f);
    const QString localPath = fileForOutside(f, "Edit",e.kind==exteditor::External && e.text);
    if (localPath.isEmpty()) return;
    const QString how = active->isRemote() ? " (uploaded again on every save)" : QString();
    if (e.kind == exteditor::Associated)
    {
      if (uiScripted()) { fprintf(stderr, "[exteditor] associated %s\n", localPath.toUtf8().constData()); fflush(stderr); }
      else if (systemOpen(localPath)) remember();
      else { appMessage(&window,FscText::tr("Edit"),FscText::tr("The operation failed.")); return; }
      window.statusBar()->showMessage(FscText::tr("Opened ") + f + how);
      return;
    }
#ifdef __APPLE__
    const bool mac = true;
#else
    const bool mac = false;
#endif
    std::string program, err; std::vector<std::string> args;
    if (e.separate && !exteditor::bundle(e.command,mac)) {
      appMessage(&window,FscText::tr("Edit"),FscText::tr("New instances require a macOS application bundle. For other editors, use their startup arguments."));
      return;
    }
    if (!exteditor::launch(e, s8(localPath), mac, program, args, &err)) { appMessage(&window, FscText::tr("Edit"), u8(err)); return; }
    QStringList qargs; for (const std::string & a : args) qargs << u8(a);
    if (uiScripted()) { fprintf(stderr, "[exteditor] external %s [%s]\n", program.c_str(), qargs.join("|").toUtf8().constData()); fflush(stderr); }
    if (!QProcess::startDetached(u8(program), qargs))
    {
      appMessage(&window, FscText::tr("Edit"), FscText::tr("The editor could not be started:\n\n") + u8(e.command) + "\n\nCheck it in Preferences > Editors.");
      return;
    }
    remember();
    log("Editing " + f + " in " + u8(e.command) + how);
    window.statusBar()->showMessage(FscText::tr("Opened ") + f + " in the external editor" + how);
  };
  // Internal editor (F4): download a remote file to temp, edit it in the built-in text editor; Save
  // writes it back (and uploads it for a remote file). The file's encoding and line endings are kept.
  std::function<FilePanel*(int)> movedEditorPanel;
  static QList<QPointer<EditorWindow>> editors;      // open editor windows (the scripted checks address the last one)
  auto *editorTabs=new EditorTabs(&window);
  editorTabs->selected=[](EditorWindow *ed){drafts::Session::last=ed;};
  auto editFile = [&](bool forceInternal,std::optional<drafts::Record> recovery={},QString created={},int line=0) {
    if (busy()) return;
    bool fromDraft=recovery && recovery->when.isValid();
    QStringList sel = !created.isEmpty()?QStringList{created}:recovery?QStringList{QFileInfo(recovery->path).fileName()}:active->selectedFiles();
    if (sel.size() != 1) { window.statusBar()->showMessage(FscText::tr("Select one file to edit")); return; }
    QString f = sel.first();
    auto remember=openedFile(f);
    // Preferences > Editors: the first editor whose mask matches (none: the internal one)
    if (const exteditor::Editor * e = exteditor::forFile(gEditors, s8(f)); !forceInternal && e != nullptr && e->kind != exteditor::Internal)
    { editOutside(f, *e); return; }
    bool remote = recovery?recovery->remote:active->isRemote();
    QString remoteDir = recovery?QFileInfo(recovery->path).path():active->path();
    auto path=QDir(remoteDir).filePath(f);
    QStringList identity;
    QString origin=remoteDir;
    if (remote) {
      if (!recovery && (curTab<0 || !tabSessions.at(curTab).sessionId)) return;
      auto site=recovery?recovery->site:tabSessions[curTab].siteId;
      auto endpoint=recovery?recovery->endpoint:transfer::endpointId(tabSessions[curTab].endpoint);
      auto id=site.isEmpty()?(recovery?recovery->id:QString::number(tabSessions[curTab].sessionId)):site;
      identity=QStringList{"remote",id,endpoint,path};
      origin=workspace::profileName(site);
      if (origin.isEmpty()) origin=recovery?recovery->profile:tabBar->tabText(curTab)+" · "+FscText::tr("Session %1").arg(tabSessions[curTab].sessionId);
      origin+=" · "+remoteDir;
    } else identity=QStringList{"local",QDir::cleanPath(path)};
    if (fromDraft) {
      // Never replace another open, independently edited draft.
      if (auto *existing=editorTabs->find(identity)) {
        auto *session=drafts::Session::find(existing);
        if (!session || session->data.id!=recovery->id) identity<<recovery->id;
      }
    }
    if (auto *open=editorTabs->find(identity)) {
      editorTabs->activate(open);
      if (line>0) open->goToLine(line);
      return;
    }
    QString localPath;
    if (remote)
    {
      // one directory per editor: two files of the same name from different directories must not share a copy
      static int editSeq = 0;
      QString tmp = privateTempDir(QString("edit/%1").arg(++editSeq));
      std::string err;
      if (!fromDraft && !engine::downloadFromRemote(engine::joinPath(s8(remoteDir), s8(f)), s8(tmp), &err, true))
      { appMessage(&window, FscText::tr("Edit"), FscText::tr("Could not download: ") + u8(err)); return; }
      localPath = tmp + "/" + f;
    }
    else localPath = QDir(remoteDir).filePath(f);

    QFile file(localPath);
    if (!fromDraft && !file.open(QIODevice::ReadOnly)) { appMessage(&window, FscText::tr("Edit"), FscText::tr("Cannot open the file:\n") + file.errorString()); return; }
    if (!fromDraft && file.size() > 64 * 1024 * 1024) { appMessage(&window, FscText::tr("Edit"), FscText::tr("The file is too large for the internal editor (over 64 MB). Open it with F3 instead.")); return; }
    const QByteArray bytes = fromDraft?QByteArray():file.readAll(); file.close();

    QString refusal;
    auto * ed = EditorWindow::create(&window, f + (remote ? "  \xE2\x80\x94  " + remoteDir + " (remote)" : "  \xE2\x80\x94  " + remoteDir), bytes, &refusal);
    if (ed == nullptr) { appMessage(&window, FscText::tr("Edit"), f + "\n\n" + refusal); return; }
    drafts::Record draft;
    if (recovery) draft=*recovery;
    else {
      draft.remote=remote;
      draft.path=remote ? QDir(remoteDir).filePath(f) : localPath;
      draft.profile=FscText::tr("Local");
      if (remote) {
        auto &tab=tabSessions.at(tabBar->currentIndex());
        draft.site=tab.siteId;
        draft.endpoint=transfer::endpointId(tab.endpoint);
        draft.profile=workspace::profileName(draft.site);
        if (draft.profile.isEmpty()) draft.profile=QString::fromStdString(connOpts.host);
      }
    }
    const int bound = remote && !recovery ? engine::activeSessionId() : 0;
    auto selectTarget=[bound,site=draft.site,endpoint=draft.endpoint,&tabSessions,tabBar,&movedEditorPanel]{
      if (bound && movedEditorPanel(bound)) return;
      for (int i=0;i<int(tabSessions.size());++i) {
        const auto &t=tabSessions[i];
        if (!t.sessionId || (bound?t.sessionId!=bound:site.isEmpty()) ||
            t.siteId!=site || transfer::endpointId(t.endpoint)!=endpoint) continue;
        tabBar->setCurrentIndex(i);
        return;
      }
    };
    auto sameSession = [&movedEditorPanel,bound,site=draft.site,endpoint=draft.endpoint,&window,&tabSessions,tabBar](const QString &what) -> bool {
      if (bound && movedEditorPanel(bound) && engine::activeSessionId()==bound) return true;
      int index=tabBar->currentIndex();
      if (index>=0 && index<int(tabSessions.size())) {
        const auto &tab=tabSessions[index];
        if (tab.sessionId && tab.sessionId==engine::activeSessionId() && (!bound || tab.sessionId==bound) &&
            tab.siteId==site && transfer::endpointId(tab.endpoint)==endpoint) return true;
      }
      appMessage(&window,what,FscText::tr("Switch to the matching server profile first."));
      return false;
    };
    auto baseline=std::make_shared<QByteArray>(fromDraft?draft.baseline:editguard::digest(bytes));
    auto *session=new drafts::Session(ed,draft,baseline);
    if (fromDraft) {
      if (!session->acquire()) {ed->deleteLater();return;}
      ed->recoverText(draft.text,draft.kind);
      session->data.text.clear();
    }
    history::attach(ed,draft,fromDraft?std::nullopt:std::optional<QByteArray>(bytes));
    ed->onLoaded=[baseline,ed](const QByteArray &value){ *baseline=editguard::digest(value);ed->onSaved(value); };
    ed->onSave = [=, &window, &left, &right, &movedEditorPanel](const QByteArray & out) -> bool {
      if (gTransferRunning.load()) { appMessage(&window, FscText::tr("Save"), FscText::tr("A transfer is running. Save again when it has finished.")); return false; }
      if (remote) selectTarget();
      QPointer<FilePanel> moved=bound?movedEditorPanel(bound):nullptr;
      const int previous=moved?engine::activeSessionId():-1;
      auto restore=qScopeGuard([previous]{if(previous>=0) engine::switchSession(engine::sessionIndex(previous));});
      if (moved) engine::switchSession(engine::sessionIndex(bound));
      if (remote && !sameSession("Save")) return false;
      const auto target=remote ? QDir(remoteDir).filePath(f) : localPath;
      if (!writeGuard::allow(remote,target.toStdString())) {
        appMessage(&window,FscText::tr("Save"),FscText::tr("Write blocked by directory protection"));
        return false;
      }
      const int sessionId=remote?engine::activeSessionId():0;
      QByteArray expected;
      const auto action=editguard::decide(ed,target,sessionId,*baseline,expected);
      if (action==editguard::Action::Copy) editguard::preserve(ed,target,&out);
      if (action==editguard::Action::Reload) ed->reloadConfirmed();
      if (action!=editguard::Action::Write || (remote && !sameSession("Save"))) return false;
      versions::Backup backup(remote);
      if (!backup.take(target,expected)) {
        appMessage(ed,FscText::tr("Save"),FscText::tr("Backup could not be verified. The destination was kept."));
        return false;
      }
      // a local file is replaced in one step (a full disk must not leave half a file); the copy of a
      // remote file is ours alone
      QSaveFile o(localPath);
      o.setDirectWriteFallback(!backup.enabled());
      if (!o.open(QIODevice::WriteOnly) || o.write(out) != out.size() ||
          (!remote && backup.enabled() && editguard::version(target,false)!=expected) || !o.commit())
      { appMessage(&window, FscText::tr("Save"), FscText::tr("Cannot write the file:\n") + o.errorString()); return false; }
      if (!remote)
      {
        *baseline=editguard::digest(out);
        backup.finish();
        window.statusBar()->showMessage(FscText::tr("Saved ") + f);
        for (FilePanel * p : { left, right }) if (!p->isRemote()) p->refresh();
        return true;
      }
      // Upload now and report the result: the editor only marks the text as saved when it is on the server.
      window.statusBar()->showMessage(FscText::tr("Uploading ") + f + "\xE2\x80\xA6");
      QApplication::setOverrideCursor(Qt::BusyCursor);
      std::string err;
      const bool ok = editguard::upload(localPath,target,expected,err);
      QApplication::restoreOverrideCursor();
      if (!ok)
      {
        if (drafts::enabled() || session->data.when.isValid()) {
          QFile::remove(localPath);
          if (ed->draftFailed) ed->draftFailed();
        } else editguard::preserve(ed,target,&out);
        window.statusBar()->showMessage(FscText::tr("Upload failed: ") + f);
        appMessage(&window, FscText::tr("Save"), FscText::tr("The file was not uploaded:\n\n%1").arg(u8(err).trimmed()));
        if (!moved && engine::sessionLost()) offerReconnect(u8(err));
        return false;
      }
      *baseline=editguard::digest(out);
      backup.finish();
      window.statusBar()->showMessage(FscText::tr("Uploaded ") + f);
      if (moved) moved->refresh(); else if (right->isRemote()) right->refresh();
      return true;
    };
    ed->onReload = [=, &right, &left, &movedEditorPanel](QByteArray & out, QString * error) -> bool {
      if (remote)
      {
        if (gTransferRunning.load()) { if (error) *error = "A transfer is running; try again when it has finished."; return false; }
        selectTarget();
        QPointer<FilePanel> moved=bound?movedEditorPanel(bound):nullptr;
        const int previous=moved?engine::activeSessionId():-1;
        auto restore=qScopeGuard([previous]{if(previous>=0) engine::switchSession(engine::sessionIndex(previous));});
        if (moved) engine::switchSession(engine::sessionIndex(bound));
        if (!sameSession(FscText::tr("Reload"))) { if (error) *error = "This file belongs to another session. Switch to its tab first."; return false; }
        std::string err;
        // the session may be showing another directory by now: list the file's own directory first...
        engine::listRemoteDir(s8(remoteDir), &err);
        const bool ok = err.empty() && engine::downloadFromRemote(engine::joinPath(s8(remoteDir), s8(f)), s8(QFileInfo(localPath).absolutePath()), &err, true);
        // ...and give the session back to the panel: every panel operation works on the directory
        // the session lists (a Delete in the panel must never act on the editor's directory)
        if (moved) moved->refresh(); else if (right->isRemote()) right->refresh();
        if (!ok) { if (error) *error = u8(err); return false; }
      }
      QFile in(localPath);
      if (!in.open(QIODevice::ReadOnly)) { if (error) *error = in.errorString(); return false; }
      out = in.readAll();
      return true;
    };
    if (!recovery) remember();
    editors.append(ed);
    editorTabs->append(ed,identity,path,origin);
    if (line>0) ed->goToLine(line);
  };
  showSearchLine=[&](int line){editFile(true,{},{},line);};
  auto configureSearch=[&](documentSearch::Review &dialog) {
    dialog.jump=[&,id=visibleSession()](const documentSearch::Source &source,int offset){
      auto *ed=source.editor.data();
      if (source.open) {
        if (!ed || !editorTabs->contains(ed)) return;
      } else {
        auto *pane=source.remote?right:left;
        if (busy() || (source.remote && (!id || id!=visibleSession() || engine::activeSessionId()!=id)) ||
            !pane->navigate(QFileInfo(source.path).path())) return;
        pane->onActivated();pane->selectNames({QFileInfo(source.path).fileName()});
        if (pane->selected(false)!=QStringList{QFileInfo(source.path).fileName()}) return;
        editFile(true);ed=editorTabs->current();
        if (!ed || ed->property("documentPath").toString()!=source.path) return;
      }
      if (ed->text()!=source.text) {
        appMessage(&window,FscText::tr("Search across files"),FscText::tr("File changed. Search again."));return;
      }
      editorTabs->activate(ed);
      auto *input=ed->findChild<QPlainTextEdit*>();
      auto cursor=input->textCursor();cursor.setPosition(offset);
      input->setTextCursor(cursor);input->centerCursor();
    };
  };
  auto searchDocuments=[&]{
    if (busy() || engine::insideEngine()) return;
    int id=right->isRemote()?visibleSession():0;
    documentSearch::Review dialog(&window,editorTabs,left->path(),right->path(),id,
        id?tabBar->tabText(curTab):QString(),id?tabSessions.at(curTab).siteId:QString(),
        id?transfer::endpointId(tabSessions.at(curTab).endpoint):QString());
    configureSearch(dialog);
    dialog.exec();
    dispatch();
  };
  auto recoverDrafts=[&]{
    drafts::recover(&window,[&](drafts::Record r){editFile(true,r);});
  };
  auto resumeEditors=[&](QStringList &issues,QSet<QString> &opened) {
    if (!QSettings().value("editor/reopen",false).toBool()) return;
    QPointer<EditorWindow> focus;
    int previous=tabBar->currentIndex();
    QSet<QString> attempted;
    for (auto entry:QSettings().value("editor/windows").toList()) {
      auto row=entry.toMap();
      drafts::Record r;
      auto id=row["draft"].toString();
      r.remote=row["remote"].toBool();
      r.path=row["path"].toString();
      r.profile=row["profile"].toString();
      r.site=row["site"].toString();
      r.endpoint=row["endpoint"].toString();
      auto digest=row["digest"].toByteArray();
      if (!id.isEmpty()) {
        if (opened.contains(id)) continue;
        r.id=id;
        drafts::Key key;
        if (QUuid(id).isNull() || !key.unlock(false) || !r.read(key)) {
          issues<<FscText::tr("Draft locked or missing: %1").arg(id);
          continue;
        }
        digest=r.baseline;
      }
      if (!r.path.startsWith('/') || r.path!=QDir::cleanPath(r.path) || QFileInfo(r.path).fileName().isEmpty()) continue;
      auto note=[&](QString message){issues<<r.profile+" · "+r.path+" — "+message;};
      bool available=true;
      if (r.remote) {
        const auto profile=workspace::profileName(r.site);
        auto select=[&]{
          for (int i=0;i<int(tabSessions.size());++i) {
            auto &tab=tabSessions[i];
            if (tab.sessionId && tab.siteId==r.site && transfer::endpointId(tab.endpoint)==r.endpoint) {
              auto target=tab.sessionId;
              tabBar->setCurrentIndex(i);
              return engine::activeSessionId()==target && engine::remoteConnected();
            }
          }
          return false;
        };
        available=!engine::credentialsLocked && !profile.isEmpty() && select();
        if (!available && !profile.isEmpty() && !engine::credentialsLocked && !attempted.contains(r.site)) {
          attempted.insert(r.site);
          engine::ConnectOptions options;
          if (loadSite(profile,options) && deployment::fingerprint(options)==r.endpoint) {
            options.forwardAgent=false;
            available=connectWith(options) && select();
          }
        }
        if (!available) note(FscText::tr("Profile missing, changed or locked."));
      } else if (!QFileInfo(r.path).isFile() || QFileInfo(r.path).isSymLink()) {
        available=false;note(FscText::tr("File unavailable"));
      }
      if (available && r.remote) {
        std::string error;
        engine::listRemoteDir(s8(QFileInfo(r.path).path()),&error);
        if (!error.empty()) {available=false;note(FscText::tr("File unavailable"));}
      }
      if (!available && id.isEmpty()) continue;
      if (available && !id.isEmpty() && editguard::version(r.path,r.remote)!=digest)
        note(FscText::tr("Original changed or unavailable. Draft retained."));
      auto count=editors.size();
      editFile(true,r);
      if (count==editors.size() || !editors.last()) {note(FscText::tr("File unavailable"));continue;}
      auto *ed=editors.last().data();
      if (id.isEmpty() && drafts::Session::find(ed)->digest()!=digest)
        note(FscText::tr("Original changed. Showing current contents."));
      if (!id.isEmpty()) opened.insert(id);
      ed->applyViewport(row);
      if (row["active"].toBool()) focus=ed;
    }
    if (previous>=0 && previous<tabBar->count()) tabBar->setCurrentIndex(previous);
    if (focus) editorTabs->activate(focus);
  };
  auto resumeDocuments=[&]{
    if (uiScripted()) return;
    QStringList issues;
    QSet<QString> opened;
    resumeEditors(issues,opened);
    if (!issues.isEmpty()) {
      QMessageBox box(QMessageBox::Information,FscText::tr("Recover editor drafts"),issues.join('\n'),QMessageBox::Ok,&window);
      box.setTextFormat(Qt::PlainText);box.exec();
    }
    if (drafts::files().size()>opened.size())
      drafts::recover(&window,[&](drafts::Record r){editFile(true,r);},opened);
  };
  auto newFileFrom = [&](std::optional<fileTemplates::Item> item) {
    newEntry(item?item->name:FscText::tr("New file"),"newfile",[&,item](FilePanel *pane,QString name) -> QString {
      const auto dir=pane->path();
      const auto session=visibleSession();
      const auto path=QDir(dir).filePath(name);
      std::string error;
      bool ok=false;
      if (item) {
        ok=fileTemplates::create(*item,path,pane->isRemote(),error);
        if (!ok && error.empty()) return FscText::tr("Could not create file. Check the template and destination.");
      } else if (pane->isRemote()) {
        QTemporaryDir stage;
        if (!stage.isValid()) return stage.errorString();
        QFile file(stage.filePath(name));
        if (!file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) return file.errorString();
        file.close();
        ok=engine::uploadToRemote(s8(file.fileName()),s8(dir),&error,true,nullptr,true);
      } else {
        QFile file(path);
        if (writeGuard::allow(false,s8(path),&error)) {
          ok=file.open(QIODevice::WriteOnly|QIODevice::NewOnly);
          if (!ok) error=s8(file.errorString());
        }
      }
      logAction(pane,{},FscText::tr("Create file"),{},path,ok);
      if (!ok) return FscText::tr("Create file failed — %1").arg(u8(error));
      pane->refresh();
      if (pane==active && pane->path()==dir && session==visibleSession()) {
        pane->selectNames({name});
        editFile(false,{},name);
      }
      return {};
    });
  };
  auto doNewFile=[&]{newFileFrom({});};
  auto doEdit = [&] { editFile(false); };
  auto openWith = [&](QMenu * menu) {
    menu->clear();
    auto * pane=active;
    const auto names=pane->selectedItems();
    if (names.size()!=1 || pane->selectedFiles().size()!=1 || gTransferRunning.load()) {
      menu->addAction(FscText::tr("Select one file"))->setEnabled(false);
      return;
    }
    const auto name=names.first(),dir=pane->path();
    const auto session=pane->history;
    auto valid = [&,pane,session,dir,names] {
      return !busy() && active==pane && pane->history==session && pane->path()==dir &&
          pane->selectedItems()==names && pane->selectedFiles()==names;
    };
    menu->addAction(FscText::tr("Internal editor"),[&,valid] { if (valid()) editFile(true); });
    auto app=openRules::program(name);
    menu->addAction(app.isEmpty()?FscText::tr("System application"):FscText::tr("Application · %1").arg(QFileInfo(app).fileName()),
                    [&,valid] { if (valid()) doOpen(); });
    QSet<QString> seen;
    for (const auto & editor : gEditors) {
      if (editor.kind!=exteditor::External || editor.command.empty()) continue;
      const auto command=u8(editor.command);
      if (seen.contains(command)) continue;
      seen.insert(command);
      menu->addAction(QString(command).replace("&","&&"),[&,valid,editor,name] {
        if (valid()) editOutside(name,editor);
      });
    }
  };


  auto workflowContext=[&] {
    const auto data=tabBar->tabData(curTab).toStringList();
    const auto scope=bookmarkScope(right);
    const auto session=engine::activeSessionId();
    const auto connection=workflows::digest({scope,data.value(2),data.value(3)});
    return workflows::Context{scope,connection,tabBar->tabText(curTab),{data.value(2),data.value(3)},
      session,left,right,[&,session,scope,connection] {
        const auto current=tabBar->tabData(curTab).toStringList();
        return !scope.isEmpty() && scope==bookmarkScope(right) && engine::activeSessionId()==session &&
          engine::remoteConnected() && !left->isRemote() && right->isRemote() &&
          workflows::digest({scope,current.value(2),current.value(3)})==connection;
      }};
  };
  scheduled::Scheduler scheduler;
  scheduler.resolve=[&](const directorySync::NamedPair &p,int side,serverSync::Remote &remote) {
    bool found=false;
    for (int i=0;i<int(tabSessions.size());++i) {
      const auto &t=tabSessions[i];
      if (t.session<0 || t.lost) continue;
      const auto fields=tabBar->tabData(i).toStringList();
      const auto identity=transfer::endpointId(t.endpoint);
      const auto ref=p.refs[0]=="local" ? fields.value(2)+"@"+fields.value(3) : t.siteId+"@"+identity;
      if (ref!=p.refs[side]) continue;
      if (found) return false;
      remote.session=t.sessionId;
      remote.siteId=t.siteId;
      remote.identity=identity;
      found=true;
    }
    return found;
  };
  scheduler.report=[&](const QString &message){ log(message); window.statusBar()->showMessage(message,15000); };
  scheduler.run=[&](const directorySync::NamedPair &p,serverSync::Remote (&sides)[2]) {
    QProgressDialog progress(p.name,FscText::tr("Cancel"),0,0,&window);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setAttribute(Qt::WA_ShowWithoutActivating);
    progress.show();
    QElapsedTimer pump;
    pump.start();
    const auto error=scheduled::execute(p,sides,[&] {
      if (pump.elapsed()>=40) { pump.restart(); QApplication::processEvents(); }
      return progress.wasCanceled();
    });
    return progress.wasCanceled()?FscText::tr("Cancelled. Schedule paused."):error;
  };
  QTimer scheduleTimer;
  QObject::connect(&scheduleTimer,&QTimer::timeout,&window,[&] {
    if (networkState.waiting() || gTransferRunning.load() || scheduling || draining || reconnecting || attempt ||
        engine::insideEngine() || QApplication::activeModalWidget()) return;
    gTransferRunning=true;
    const auto release=qScopeGuard([&] { gTransferRunning=false; });
    scheduler.tick();
  });
  scheduleTimer.start(15000);

  auto doSync = [&] {
    if (busy()) return;
    auto * lp = left->isRemote() ? right : left;
    auto * rp = left->isRemote() ? left : right;
    const auto tab = tabBar->tabData(curTab).toStringList();
    const auto profile = rp->isRemote() ? directorySync::Profile{tab.value(2), tab.value(3)}
                                        : directorySync::Profile::local(lp->path(), rp->path());
    directorySync::showDialog(&window, lp->path(), rp->path(), !rp->isRemote(), profile, tabBar->tabText(curTab), bookmarkScope(rp),nullptr,
        [lp,rp,l=lp->path(),r=rp->path(),a=lp->selectedItems(),b=rp->selectedItems()](bool verify){
          if (lp->path()!=l || rp->path()!=r || lp->selectedItems()!=a || rp->selectedItems()!=b)
            return QStringList{};
          if (verify) {
            for (auto *pane:{lp,rp}) {
              const auto selected=pane->selectedItems();
              if (selected.isEmpty()) continue;
              std::string error;
              const auto path=pane->path().toStdString();
              const auto files=pane->isRemote()?engine::listRemoteDir(path,&error,true):engine::listLocalDir(path);
              if (!error.empty()) return QStringList{};
              QSet<QString> present;
              for (const auto &file:files) if (!file.isParent) present.insert(u8(file.name));
              for (const auto &name:selected) if (!present.contains(name)) return QStringList{};
            }
          }
          auto names=a+b;
          names.removeDuplicates();
          names.sort(Qt::CaseSensitive);
          return names;
        });
    lp->refresh();
    rp->refresh();
  };

  //--- Keep Remote Directory up to Date -------------------------------------------
  // Watch the local panel's directory and reflect every change on the remote panel's directory.
  auto *watchStatus=new QPushButton(&window);
  watchStatus->setObjectName("watchStatus");
  window.statusBar()->addPermanentWidget(watchStatus);
  watchStatus->hide();
  QTimer watchTimer;
  QObject::connect(&watchTimer,&QTimer::timeout,&window,[&]{
    const auto info=activeWatches();
    watchStatus->setVisible(!info.isEmpty());
    watchStatus->setText(FscText::tr("Watches: %1").arg(info.size()));
    watchStatus->setToolTip(Qt::convertFromPlainText(info.join('\n')));
  });
  watchTimer.start(1000);
  QObject::connect(watchStatus,&QPushButton::clicked,&window,[&]{
    if (busy()) return;
    if (!reopenWatch(engine::activeSessionId()))
      appMessage(&window,FscText::tr("Active watches"),activeWatches().join('\n'));
  });
  QObject::connect(&app,&QApplication::aboutToQuit,stopWatches);
  auto doKeepUpToDate = [&] {
    FilePanel * lp = left->isRemote() ? right : left;
    FilePanel * rp = left->isRemote() ? left : right;
    if (!rp->isRemote()) { appMessage(&window, FscText::tr("Keep remote directory up to date"), FscText::tr("Connect a remote session first.")); return; }
    if (busy()) return;
    KeepUpToDateContext ctx;
    ctx.networkWaiting=[&]{return networkState.waiting();};
    ctx.localDir = lp->path(); ctx.remoteDir = rp->path();
    const auto refs=tabBar->tabData(curTab).toStringList();
    ctx.profileKey=refs.value(2);
    ctx.endpoint=refs.value(3);
    ctx.acquire = [&]() -> bool { if (gTransferRunning.load()) return false; gTransferRunning = true; return true; };
    ctx.release = [&] { gTransferRunning = false; dispatch(); };
    ctx.log = [&](const QString & l) { log(l); };
    showKeepUpToDateDialog(&window, ctx);
    if (!gTransferRunning.load()) {lp->refresh(); rp->refresh();}
  };

  //--- Find Files --------------------------------------------------------------
  auto doFind = [&](const QString & autoMask) {
    FilePanel * panel = active;
    FindContext ctx;
    ctx.remote = panel->isRemote();
    ctx.startDir = panel->path();
    ctx.acquire = [&]() -> bool { if (busy()) return false; gTransferRunning = true; return true; };
    ctx.release = [&] { gTransferRunning = false; dispatch(); };
    ctx.focus = [&, panel](const QString & dir, const QString & name) {
      panel->navigate(dir);
      panel->selectNames(QStringList(name));
      panel->view()->setFocus();
    };
    showFindDialog(&window, ctx, autoMask);
  };

  auto doCalcSizes = [&] {
    auto *panel=active;
    QStringList folders;
    const auto append=[&](const engine::DirEntry &e) {
      if (e.isDir && !e.isParent && !e.isLink)
        folders.append(storage::child(panel->path(),u8(e.name)));
    };
    for (const auto &name:panel->selectedItems())
      if (const auto *e=panel->entryNamed(name)) append(*e);
    if (folders.isEmpty()) for (const auto &e:panel->entries()) append(e);
    if (folders.isEmpty()) { window.statusBar()->showMessage(FscText::tr("No directories here")); return; }
    analyzeStorage(panel,panel->path(),ScanMode::Sizes,folders);
  };

  //--- Compare Directories ------------------------------------------------------
  // Marks, in both panels, the files that are missing or (by the chosen criteria) different on
  // the other side - WinSCP's Commands > Compare Directories.
  auto doCompareDirs = [&] {
    CompareCriteria c; c.byTime = gCompareByTime; c.bySize = gCompareBySize;
    CompareResult r = compareDirectories(left->entries(), right->entries(), c);
    QStringList l, rr;
    for (const std::string & n : r.left) l << u8(n);
    for (const std::string & n : r.right) rr << u8(n);
    left->selectNames(l); right->selectNames(rr);
    const QString how = c.byTime && c.bySize ? "time and size" : c.byTime ? "time" : c.bySize ? "size" : "existence only";
    if (l.isEmpty() && rr.isEmpty())
    {
      window.statusBar()->showMessage(FscText::tr("Compare directories: no differences (by ") + how + ")");
      appMessage(&window, FscText::tr("Compare Directories"), FscText::tr("No differences found (compared by ") + how + ").");
    }
    else
      window.statusBar()->showMessage(FscText::tr("Compare directories (by %1): %2 file(s) marked on the left, %3 on the right")
                                        .arg(how).arg(l.size()).arg(rr.size()));
  };

  //--- Compare Files (side by side) --------------------------------------------
  // The selected file against the file of the same name in the other panel; or, when the other
  // panel has no such file, against the single file selected there.
  auto doChecksum = [&](bool compare) {
    if (busy()) return;
    QList<checksums::File> files;
    const QList<FilePanel*> panes = compare ? QList<FilePanel*>{left,right} : QList<FilePanel*>{active};
    for (auto *pane : panes) {
      const auto selected = pane->selectedFiles();
      if (selected.size()!=1 || pane->selectedItems().size()!=1) {
        window.statusBar()->showMessage(FscText::tr("Select one file per panel to check."));
        return;
      }
      files.append(checksums::File{QDir(pane->path()).filePath(selected.first()),pane->isRemote()});
    }
    gTransferRunning=true;
    auto release=qScopeGuard([&]{ gTransferRunning=false; dispatch(); });
    checksums::run(&window,files);
  };
  auto compareSelected = [&](FilePanel *lpn, FilePanel *rpn,QString lname,QString rname,int firstId,int secondId) -> QString {
    if (busy()) return {};
    const int ids[]={firstId,secondId};
    QString tool;
    if (!comparetools::choose(&window,tool)) return {};
    PreviewSource copies[2];
    const auto previous=engine::activeSession();
    gTransferRunning=true;
    const auto restore=qScopeGuard([&] {
      if (previous>=0) engine::switchSession(previous);
      gTransferRunning=false;
      dispatch();
    });
    auto materialize=[&](FilePanel *pn,const QString &name,int i,DiffSide &side) {
      const auto dir=pn->path();
      const auto *entry=pn->entryNamed(name);
      if (!entry || entry->isLink || entry->isDir) return false;
      const bool writable=entry->rights.find('w')!=std::string::npos;
      side.title=QString("%1 — %2 (%3)").arg(name,dir,pn->isRemote() ? "remote" : "local");
      if (pn->isRemote()) {
        int index=engine::sessionIndex(ids[i]);
        if (index<0 || !engine::connectedSession(index)) return false;
        engine::switchSession(index);
      }
      auto current=[&]{ return (!pn->isRemote() || ids[i]==engine::activeSessionId()) && dir==pn->path(); };
      QString error;
      if (!copies[i].load(&window,QDir(dir).filePath(name),pn->isRemote(),current,error,false)) {
        appMessage(&window,FscText::tr("Compare Files"),error.isEmpty() ? FscText::tr("Download cancelled.") : error);
        return false;
      }
      side.path=copies[i].path;
      side.target=QDir(dir).filePath(name);
      side.session=pn->isRemote() ? ids[i] : 0;
      side.writable=pn->isRemote() ? writable :
          (QFileInfo(side.path).isWritable() && !QFileInfo(side.path).isSymLink());
      return true;
    };
    DiffSide ls,rs;
    if (!materialize(lpn,lname,0,ls) || !materialize(rpn,rname,1,rs)) return {};
    if (!tool.isEmpty()) {
      const auto failure=comparetools::launch(&window,tool,ls.path,rs.path);
      if (!failure.isEmpty()) appMessage(&window,FscText::tr("Compare Files"),failure);
      return failure;
    }
    QString result = showFileComparison(&window, ls, rs);
    window.statusBar()->showMessage(result);
    return result;
  };
  auto doCompareFiles = [&]() -> QString {
    FilePanel * other = (active == left) ? right : left;
    QStringList sel = active->selectedFiles();
    if (sel.size() != 1) { QString m = "Select one file to compare."; window.statusBar()->showMessage(m); return m; }
    QString mine = sel.first(), theirs;
    const engine::DirEntry * same = other->entryNamed(mine);
    if (other->selectedFiles().size() == 1) theirs = other->selectedFiles().first();
    else if (same != nullptr && !same->isDir) theirs = mine;
    else
    {
      QString m = QString("\"%1\" has no counterpart in the other panel. Open the directory that holds the other copy, "
                          "or select the file to compare it with there.").arg(mine);
      appMessage(&window, FscText::tr("Compare Files"), m);
      return m;
    }
    if ((active->isRemote() || other->isRemote()) && busy()) return QString();
    // the file of the LEFT panel goes on the left
    FilePanel * lpn = left, * rpn = right;
    const QString lname = (active == left) ? mine : theirs, rname = (active == left) ? theirs : mine;
    return compareSelected(lpn,rpn,lname,rname,0,visibleSession());
  };

  auto sessionTab = [&](int id) {
    for (int i = 0; i < int(tabSessions.size()); ++i)
      if (id && tabSessions[i].sessionId == id && !tabSessions[i].lost &&
          engine::connectedSession(tabSessions[i].session)) return i;
    return -1;
  };
  auto copyToServer = [&](FilePanel * panel, const QStringList & names, int targetId,
                          int sourceId = 0, const QString & targetPath = {}, bool moving = false, FilePanel::DropCheck valid = {}) {
    if (busy() || curTab < 0) return;
    const bool remote = panel->isRemote();
    const bool direct=targetId && !sourceId && !valid && !targetPath.isEmpty();
    const int owner = sourceId ? sessionTab(sourceId) : curTab;
    if (owner < 0) return;
    const auto sourceTab = tabSessions[owner];
    const auto sourceDirectory = panel->path();
    if (names.isEmpty()) return;
    auto label = [&](int i) {
      return SessionTabs::endpointLabel(tabSessions[i]);
    };
    const auto from = remote ? label(owner) : FscText::tr("Local");
    QDialog d(&window);
    d.setWindowTitle(moving ? FscText::tr("Move to another server") : FscText::tr("Copy to another server"));
    d.setObjectName("serverCopy");
    auto * form = new QFormLayout(&d);
    auto addText = [&](const QString & caption, const QString & text) {
      auto * value = new QLabel;
      value->setTextFormat(Qt::PlainText);
      value->setWordWrap(true);
      value->setText(text);
      form->addRow(caption, value);
      return value;
    };
    addText(FscText::tr("From"), from);
    addText(FscText::tr("Source"), sourceDirectory);
    auto * files = new QListWidget;
    files->addItems(names);
    files->setMaximumHeight(105);
    form->addRow(FscText::tr("Selection"), files);
    auto * list = new QComboBox;
    list->setObjectName("targetServer");
    QMap<int, int> offered;
    for (int i = 0; i < int(tabSessions.size()); ++i) {
      const auto & entry = tabSessions[i];
      if (i == owner || entry.session < 0 || entry.lost || (targetId && entry.sessionId != targetId)) continue;
      list->addItem(label(i), i);
      offered.insert(i, entry.sessionId);
    }
    if (targetId) list->setEnabled(false);
    if (!list->count()) {
      appMessage(&window, d.windowTitle(), FscText::tr("Open a second server connection first."));
      return;
    }
    form->addRow(FscText::tr("To"), list);
    auto * path = new QLineEdit;
    path->setObjectName("targetDirectory");
    if (valid) path->setReadOnly(true);
    form->addRow(FscText::tr("Destination folder"), path);
    auto * summary = addText(FscText::tr("Upload settings"), {});
    auto *verifyRelay=new QCheckBox(FscText::tr("Verify file contents"));
    verifyRelay->setVisible(!moving);
    form->addRow(verifyRelay);
    if (moving) addText(FscText::tr("Move"), FscText::tr("Binary transfer. Delete originals only after verifying both servers. For a pending move, recheck the existing copy without uploading again."));
    auto * message = addText({}, {});
    auto * buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    if (moving) {
      buttons->button(QDialogButtonBox::Ok)->setText(FscText::tr("Move and verify"));
      buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
    }
    form->addRow(buttons);
    auto select = [&] {
      const int i = list->currentData().toInt();
      path->setText(targetPath.isEmpty() ? tabBar->tabData(i).toStringList().value(0) : targetPath);
      summary->setText(moving ? FscText::tr("Binary, all files, unchanged names") : transferSummary(profileTransfers(tabSessions[i].siteId)));
    };
    QObject::connect(list, &QComboBox::currentIndexChanged, &d, select);
    select();
    transfer::ServerCopy relay;
    QStringList paths;
    QString directory;
    QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &d, [&] {
      directory = QDir::cleanPath(path->text());
      if (!directory.startsWith('/') || directory.contains('\n') || directory.contains('\r')) {
        message->setText(FscText::tr("Enter an absolute destination path."));
        return;
      }
      const int i = list->currentData().toInt();
      if (i < 0 || i >= int(tabSessions.size()) || tabSessions[i].sessionId != offered.value(i) ||
          tabSessions[i].lost || (direct && tabBar->folder(i)!=targetPath) || !engine::connectedSession(tabSessions[i].session)) {
        window.statusBar()->showMessage(FscText::tr("Target connection unavailable."));
        d.reject();
        return;
      }
      const auto & target = tabSessions[i];
      relay.from = sourceTab.sessionId;
      relay.to = target.sessionId;
      relay.connections = from + " → " + list->currentText();
      relay.server = transfer::serverKey(target.endpoint);
      relay.site = target.siteId;
      relay.endpoint = transfer::endpointId(target.endpoint);
      relay.sftp = target.endpoint.protocol == engine::Protocol::Sftp;
      relay.ftp = target.endpoint.protocol == engine::Protocol::Ftp;
      relay.settings = profileTransfers(target.siteId);
      relay.settings.verifyContent|=verifyRelay->isChecked();
      if (moving) {
        if (directory.contains(QChar('\0')) || directory.contains("://") || sourceDirectory.contains("://") ||
            sourceDirectory.contains('\n') || sourceDirectory.contains('\r')) {
          message->setText(FscText::tr("Invalid server path."));
          return;
        }
        relay.move = true;
        relay.origin = transfer::endpointId(sourceTab.endpoint);
        relay.settings.mode = 0;
        relay.settings.fileMask.clear();
        relay.settings.excludeHidden = relay.settings.newerOnly = false;
        relay.settings.fileNameCase = 0;
        relay.settings.resume = 2;
      }
      paths.clear();
      for (const auto & name : names) {
        const auto * entry = panel->entryNamed(name);
        if (!entry || entry->isLink || entry->isParent || name.contains('/') || name == "." || name == ".." ||
            (moving && (name.contains('\\') || name.contains('\n') || name.contains('\r')))) {
          message->setText(FscText::tr("Invalid source or symbolic link."));
          return;
        }
        const auto source = QDir(sourceDirectory).filePath(name);
        const auto dest = QDir(directory).filePath(name);
        if (remote && transfer::serverKey(sourceTab.endpoint) == relay.server &&
            (dest.compare(source, Qt::CaseInsensitive) == 0 ||
             (entry->isDir && dest.startsWith(source + "/", Qt::CaseInsensitive)))) {
          message->setText(FscText::tr("Cannot copy a source onto or inside itself."));
          return;
        }
        paths << source;
      }
      d.accept();
    });
    if (d.exec() != QDialog::Accepted || (valid && (directory!=targetPath || !valid())) || panel->path() != sourceDirectory ||
        (sourceId ? sessionTab(sourceId) != owner : visibleSession() != relay.from)) return;
    if (remote) {
      QMap<QString, engine::DirEntry> copied;
      for (const auto & path : paths) {
        const auto * entry = panel->entryNamed(QFileInfo(path).fileName());
        if (!entry) return;
        copied.insert(path, *entry);
      }
      const auto settings = profileTransfers(sourceTab.siteId);
      submit(paths, directory, true, false, false, false, 0, &settings, {}, &copied, {}, &relay, owner);
    }
    else submit(paths, directory, false, true, false, false, 0, &relay.settings, {}, nullptr, {}, nullptr,
                list->currentData().toInt());
  };
  auto serverMove = [&] {
    if (right->isRemote() && active == right) copyToServer(right, right->selectedItems(), 0, 0, {}, true);
  };
  auto serverCopy = [&] {
    if (right->isRemote() && active == right) copyToServer(right, right->selectedItems(), 0);
  };
  struct HoverTransfer {
    QPointer<FilePanel> source;
    quint64 identity=0;
    int session=0;
    QString from,destination;
    QStringList names;
    SessionTabs::Destination target;
    bool switched=false;
  } hoverTransfer;
  auto originIndex=[&](const HoverTransfer &drag) {
    for (int i=0;i<int(tabSessions.size());++i)
      if (tabSessions[i].identity==drag.identity && tabSessions[i].sessionId==drag.session &&
          (!drag.session || sessionTab(drag.session)==i)) return i;
    return -1;
  };
  tabBar->activateDrop=[&](SessionTabs::Destination hit) {
    auto &drag=hoverTransfer;
    const auto i=sessionTab(hit.session);
    if (!drag.source || drag.source!=FilePanel::s_dragSource || i<0 ||
        !hit.matches(tabSessions[i],tabBar->folder(i)) || originIndex(drag)<0 ||
        !drag.source->dragCurrent() || drag.identity==hit.identity || busy()) return;
    drag.switched=true;
    drag.target=hit;
    auto route=[&](QString dest,bool move,bool commit) {
      auto &state=hoverTransfer;
      const auto index=sessionTab(state.target.session);
      if (move || index<0 || curTab!=index || index==originIndex(state) || originIndex(state)<0 ||
          !state.source || state.source!=FilePanel::s_dragSource || !state.source->dragCurrent() ||
          !state.target.matches(tabSessions[index],right->path()) || !right->isRemote() ||
          !dest.startsWith('/') || dest.contains("://") || !state.destination.isEmpty()) return false;
      if (commit) {
        if (!right->accessibleFolder(dest) || sessionTab(state.target.session)!=index ||
            originIndex(state)<0 || !state.switched || visibleSession()!=state.target.session) return false;
        state.destination=dest;
      }
      return true;
    };
    left->tabDrop=[](QString,bool,bool){return false;};
    right->tabDrop=route;
    tabBar->setCurrentIndex(i);
    if (curTab==i && drag.source && drag.source==FilePanel::s_dragSource)
      drag.source->continueDrag(drag.names);
  };
  left->onDragging=right->onDragging=[&](bool active) {
    tabBar->clearHint();
    tabBar->update();
    if (active) {
      hoverTransfer={};
      auto *panel=FilePanel::s_dragSource;
      if (curTab>=0 && curTab<int(tabSessions.size()) && panel && !panel->sessionList) {
        hoverTransfer.source=panel;
        hoverTransfer.identity=tabSessions[curTab].identity;
        hoverTransfer.session=visibleSession();
        hoverTransfer.from=panel->path();
        hoverTransfer.names=panel->dragItems();
        tabBar->originIdentity=hoverTransfer.identity;
      }
      return;
    }
    tabBar->originIdentity=0;
    left->tabDrop={};
    right->tabDrop={};
    auto drag=hoverTransfer;
    hoverTransfer={};
    if (!drag.switched) return;
    const int index=originIndex(drag);
    if (index<0 || !drag.source) return;
    tabBar->setCurrentIndex(index);
    if (curTab!=index || drag.source->path()!=drag.from) return;
    drag.source->selectNames(drag.names);
    if (drag.destination.isEmpty()) return;
    QTimer::singleShot(0,&window,[&,drag]{
      auto valid=[&,drag] {
        const int i=sessionTab(drag.target.session);
        return i>=0 && drag.source && curTab>=0 && originIndex(drag)==curTab &&
            drag.source->path()==drag.from && drag.target.matches(tabSessions[i],tabBar->folder(i));
      };
      if (valid()) copyToServer(drag.source,drag.names,drag.target.session,0,drag.destination,false,valid);
    });
  };
  tabBar->dropFiles = [&](SessionTabs::Destination target, FilePanel * panel, QStringList names) {
    if (hoverTransfer.switched) {
      hoverTransfer.target=target;
      hoverTransfer.destination=target.path;
      return;
    }
    const auto source = visibleSession();
    const auto directory = panel->path();
    QTimer::singleShot(0, &window, [&, source, directory, target, panel, names] {
      const auto i=sessionTab(target.session);
      if (source!=visibleSession() || panel->path()!=directory || i<0 ||
          !target.matches(tabSessions[i],tabBar->folder(i)) || !engine::connectedSession(tabSessions[i].session)) return;
      panel->selectNames(names);
      copyToServer(panel,names,target.session,0,target.path);
    });
  };

  QPointer<ServerPair> pairView;
  auto showPair = [&] {
    if (busy()) return;
    if (pairView) {
      pairView->raise();
      pairView->activateWindow();
      return;
    }
    QList<ServerPair::Endpoint> endpoints;
    for (int i = 0; i < int(tabSessions.size()); ++i) {
      const auto & t = tabSessions[i];
      if (sessionTab(t.sessionId) < 0) continue;
      const QString title = QString("%1 · %2:%3 · #%4").arg(tabBar->tabText(i), u8(t.endpoint.host))
        .arg(t.endpoint.port).arg(t.sessionId);
      ServerPair::Endpoint e{t.sessionId, title, i == curTab ? right->path() : tabBar->tabData(i).toStringList().value(0),endpointKey(t.endpoint,t.siteId)};
      if (i == curTab) endpoints.prepend(e); else endpoints.append(e);
    }
    if (endpoints.size() < 2) {
      appMessage(&window, FscText::tr("Two remote folders"), FscText::tr("Open a second server connection first."));
      return;
    }
    pairView = new ServerPair(&window, endpoints, [&](int id) {
      const int tab = sessionTab(id);
      return tab < 0 ? -1 : tabSessions[tab].session;
    }, [&](FilePanel * from, const QStringList & names, int to, int source, const QString & path, bool move, FilePanel::DropCheck valid) {
      copyToServer(from, names, to, source, path, move,valid);
    });
    pairView->compareFiles = [&] {
      if (!pairView || busy()) return;
      auto *a=pairView->panel(0), *b=pairView->panel(1);
      if (a->selectedFiles().size()!=1 || b->selectedFiles().size()!=1) {
        appMessage(pairView,FscText::tr("Compare Files"),FscText::tr("Select one file on each side."));
        return;
      }
      compareSelected(a,b,a->selectedFiles().first(),b->selectedFiles().first(),pairView->id(0),pairView->id(1));
    };
    pairView->synchronize = [&] {
      if (busy() || !pairView || pairView->id(0) == pairView->id(1)) return;
      serverSync::Remote sides[2];
      for (int i : {0,1}) {
        const int tab = sessionTab(pairView->id(i));
        if (tab < 0) return;
        const auto * pane = pairView->panel(i);
        if (!pane->path().startsWith('/')) return;
        sides[i] = {pairView->id(i),pane->label(),pane->path(),transfer::endpointId(tabSessions[tab].endpoint),tabSessions[tab].siteId};
      }
      if (sides[0].identity == sides[1].identity) {
        const auto a = QDir::cleanPath(sides[0].root) + "/";
        const auto b = QDir::cleanPath(sides[1].root) + "/";
        if (a == "//" || b == "//" || a.startsWith(b,Qt::CaseInsensitive) || b.startsWith(a,Qt::CaseInsensitive)) return;
      }
      const auto previous = engine::activeSession();
      gTransferRunning = true;
      serverSync::Preview preview(pairView, sides[0], sides[1]);
      preview.exec();
      engine::switchSession(previous);
      gTransferRunning = false;
      for (int i : {0,1}) pairView->panel(i)->refresh();
      dispatch();
    };
    pairView->show();
  };

  // Only an opaque nonce leaves the process. Never import clipboard paths or commands.
  struct FileSelection {
    QByteArray nonce;
    int session = 0;
    bool remote = false, cut = false;
    QString directory;
    QStringList paths;
    QMap<QString, engine::DirEntry> entries;
    QMap<QString, transfer::Metadata> local;
  } selection;
  auto * clipboard = QApplication::clipboard();
  const QString selectionType = "application/x-freescp-selection";
  auto ownsSelection = [&] {
    if (selection.nonce.isEmpty()) return false;
    const auto * mime = clipboard->mimeData();
    return mime && mime->data(selectionType) == selection.nonce;
  };
  auto updateCut = [&] { left->markCutItems(); right->markCutItems(); };
  QObject::connect(clipboard, &QClipboard::dataChanged, &window, [&] {
    if (!selection.nonce.isEmpty() && !ownsSelection()) {
      selection = {};
      updateCut();
    }
  });
  for (auto * panel : {left, right}) {
    panel->cutItem = [&, panel](const QString & name) {
      return selection.cut && selection.remote == panel->isRemote() &&
        (!selection.remote || selection.session == visibleSession()) && selection.directory == panel->path() &&
        selection.entries.contains(QDir(panel->path()).filePath(name));
    };
    panel->onClipboardCopy = [&, panel](bool cut) {
      FileSelection next;
      next.remote = panel->isRemote();
      next.cut = cut;
      next.session = next.remote ? visibleSession() : 0;
      next.directory = panel->path();
      for (const auto & name : panel->selectedItems()) {
        const auto * entry = panel->entryNamed(name);
        if (!entry || entry->isParent || entry->isLink || name.contains('/')) {
          window.statusBar()->showMessage(FscText::tr("Cannot copy this selection or symbolic link."));
          return;
        }
        const auto path = QDir(next.directory).filePath(name);
        next.paths << path;
        next.entries.insert(path, *entry);
        if (!next.remote) {
          std::string error;
          next.local.insert(path, transfer::inspectPath(path, false, error));
        }
      }
      if (next.paths.isEmpty()) return;
      next.nonce = QUuid::createUuid().toRfc4122();
      auto * mime = new QMimeData;
      mime->setData(selectionType, next.nonce);
      selection = std::move(next);
      clipboard->setMimeData(mime);
      updateCut();
    };
    panel->onClipboardPaste = [&, panel] {
      if (!ownsSelection()) return;
      const auto target = panel->path();
      const auto source = selection;
      if (source.remote && (panel->isRemote() || !source.session || source.session != visibleSession())) {
        window.statusBar()->showMessage(FscText::tr("Paste into a local folder in the original session."));
        return;
      }
      for (const auto & path : source.paths) {
        if (source.remote) continue;
        const QFileInfo file(path);
        const auto root = file.canonicalFilePath();
        const auto dir = panel->isRemote() ? QString() : QDir(target).canonicalPath();
        const auto entry = source.entries.value(path);
        std::string error;
        if (!source.local.value(path).sameAs(transfer::inspectPath(path, false, error)) ||
            root.isEmpty() || file.isSymLink() || file.isDir() != entry.isDir ||
            (!entry.isDir && (!file.isFile() || file.size() != entry.size)) ||
            (!panel->isRemote() && (dir.isEmpty() || dir == file.canonicalPath() ||
              (file.isDir() && (dir == root || dir.startsWith(root + "/")))))) {
          window.statusBar()->showMessage(FscText::tr("Source unavailable or invalid destination."));
          return;
        }
      }
      if (source.cut) {
        selection = {};
        clipboard->clear();
        updateCut();
      }
      submit(source.paths, target, source.remote, panel->isRemote(), source.cut,
             false, 0, nullptr, {}, &source.entries);
    };
  }

  // Right-click context menu on each panel (WinSCP-style).
  std::function<void()> ctxOpen, ctxEdit, ctxMove, ctxNewFile;   // set below, once those operations exist
  auto fileScope = [&](FilePanel *pane) {
    return pane->isRemote() ? bookmarkScope(pane) : QString("local");
  };
  auto favoriteError = [&] {
    appMessage(&window,FscText::tr("Favorites"),
               FscText::tr("Target unavailable or filtered out. For remote favorites, connect using the saved profile."));
  };
  auto favoriteAction = [&](QMenu *menu,FilePanel *pane) {
    const auto names=pane->selectedItems();
    const bool file=!pane->selectedFiles().isEmpty();
    const auto path=u8(engine::joinPath(s8(pane->path()),s8(names.value(0))));
    const auto scope=bookmarkScope(pane);
    const auto key=file ? "files/"+fileScope(pane) :
      (bookmarkList().contains(path) ? QString() : scope);
    const bool remove=bookmarkList(key).contains(path);
    auto *action=menu->addAction(remove ? FscText::tr("Remove favorite") : FscText::tr("Add favorite"),
      [&,pane,path,scope,key,remove] {
        if (bookmarkScope(pane)!=scope || (pane->isRemote() && scope.isEmpty())) return favoriteError();
        auto paths=bookmarkList(key);
        if (remove) paths.removeAll(path);
        else if (!paths.contains(path)) paths.append(path);
        setBookmarkList(paths,key);
        updateBookmarks();
      });
    action->setEnabled(names.size()==1);
    return action;
  };
  auto visitFile = [&](FilePanel *pane,const QString &scope,const QString &path,bool recent=false) {
    auto current=[&]{return recent?recentScope(pane):fileScope(pane);};
    const auto split=path.lastIndexOf('/');
    const auto name=path.mid(split+1);
    if (scope.isEmpty() || current()!=scope || split<0) return false;
    pane->onActivated();
    if (!pane->navigate(path.left(qMax(1,int(split)))) || scope!=current()) return false;
    for (const auto &entry:pane->entries()) {
      if (!entry.isDir && u8(entry.name)==name) {
        pane->selectNames({name});
        pane->view()->setFocus();
        return true;
      }
    }
    return false;
  };
  auto installContextMenu = [&](FilePanel * panel) {
    panel->view()->setContextMenuPolicy(Qt::CustomContextMenu);
    QObject::connect(panel->view(), &QWidget::customContextMenuRequested, [&, panel](const QPoint & pos) {
      auto *view=panel->view();
      const auto index=view->indexAt(pos);
      if (index.isValid() && !view->selectionModel()->isSelected(index))
        view->selectRow(index.row());
      view->setFocus(Qt::OtherFocusReason);
      active = panel; panel->onActivated();
      FilePanel * other = (panel == left) ? right : left;
      const bool any = !panel->selectedItems().isEmpty();
      const bool single=panel->selectedItems().size()==1 && panel->selectedFiles().size()==1;
      QMenu menu;
      auto add = [&](const QString & icon, const QString & text, const std::function<void()> & fn, bool enabled = true) {
        QAction * a = menu.addAction(appIcon(icon), text, fn); a->setEnabled(enabled); return a;
      };
      add("preview", FscText::tr("Preview"), doPreview, single);
      add("open", shortcuts::contextLabel(FscText::tr("&Open\tF3"),"main-open"), ctxOpen, single);
      auto * once=menu.addMenu(FscText::tr("Open with…"));
      openWith(once);
      once->setEnabled(single);
      add("edit", shortcuts::contextLabel(FscText::tr("&Edit\tF4"),"main-edit"), ctxEdit, single);
      menu.addSeparator();
      add(panel->isRemote() ? "download" : (other->isRemote() ? "upload" : "copy"),
          shortcuts::contextLabel(FscText::tr("&Copy (Upload / Download)\xE2\x80\xA6\tF5"),"main-copy"), doCopy, any);
      if (panel->isRemote()) {
        add("copy", FscText::tr("Copy to another server…"), serverCopy, any);
        add("move", FscText::tr("Move to another server…"), serverMove, any);
      }
      add("duplicate", shortcuts::contextLabel(FscText::tr("D&uplicate\xE2\x80\xA6\tShift+F5"),"main-duplicate"), [&]{ doCopyOrMoveWithin(false); }, any);
      add("move", shortcuts::contextLabel(FscText::tr("Move &To\xE2\x80\xA6\tShift+F6"),"main-move-within-directory"), [&]{ doCopyOrMoveWithin(true); }, any);
      add("delete", shortcuts::contextLabel(FscText::tr("&Delete\tF8"),"main-delete-files"), doDelete, any);
#ifdef Q_OS_MACOS
      if (!panel->isRemote()) add("delete",FscText::tr("Delete permanently…"),deletePermanently,any);
#endif
      add("rename", shortcuts::contextLabel(FscText::tr("&Rename\tF2"),"main-rename"), doRename, any);
      if (editableLink(panel)) add("link",FscText::tr("Edit link target…"),editLink);
      menu.addSeparator();
      QMenu * mNew = menu.addMenu(appIcon("newfile"), FscText::tr("New"));
      mNew->addAction(appIcon("newfile"), shortcuts::contextLabel(FscText::tr("&File\xE2\x80\xA6\tShift+F4"),"main-new-file"), ctxNewFile);
      fileTemplates::menu(mNew,&window,newFileFrom,[&]{return !active->isRemote() || engine::editorSftp();});
      mNew->addAction(appIcon("newdir"), shortcuts::contextLabel(FscText::tr("&Directory\xE2\x80\xA6\tF7"),"main-create-directory"), doMkdir);
      mNew->addAction(appIcon("link"), shortcuts::contextLabel(FscText::tr("&Link\xE2\x80\xA6\tCtrl+Alt+F6"),"main-new-link"), doNewLink);
      menu.addSeparator();
      add("copy", shortcuts::contextLabel(FscText::tr("Copy"),"copyFiles"), [panel] { panel->onClipboardCopy(false); }, any)->setObjectName("files.copy");
      add("move", shortcuts::contextLabel(FscText::tr("Cut"),"cutFiles"), [panel] { panel->onClipboardCopy(true); }, any)->setObjectName("files.cut");
      add("copy", shortcuts::contextLabel(FscText::tr("Paste"),"pasteFiles"), [panel] { panel->onClipboardPaste(); }, ownsSelection())->setObjectName("files.paste");
      menu.addSeparator();
      add("copy", shortcuts::contextLabel(FscText::tr("Copy Pat&h to Clipboard\tCtrl+Shift+C"),"main-copy-path"), doCopyPath, any);
      add("compare", shortcuts::contextLabel(FscText::tr("Compare F&iles\tCtrl+Shift+D"),"main-compare-files"), [&]{ doCompareFiles(); }, !explorer->isChecked() && single);
      add("find", shortcuts::contextLabel(FscText::tr("Calculate Directory Si&zes\tShift+Alt+Enter"),"main-calculate-sizes-keypad"), doCalcSizes);
      add("find",FscText::tr("Analyze storage usage…"),[&,panel] { analyzeStorage(panel,selectedFolder(panel),ScanMode::Analyze); });
      add("find",FscText::tr("Recalculate folder…"),[&,panel] { analyzeStorage(panel,selectedFolder(panel)); },
          storage::under(panel->history->analysis.root,selectedFolder(panel)));
      menu.addSeparator();
      add("properties", shortcuts::contextLabel(FscText::tr("&Properties\tF9"),"main-properties"), doProps, any);
      favoriteAction(&menu,panel);
      panel->markMenu(&menu);
      menu.exec(view->viewport()->mapToGlobal(pos));
      if (!panel->editingName() && view->isVisible() && !QApplication::activeModalWidget()) view->setFocus(Qt::OtherFocusReason);
    });
  };
  installContextMenu(left);
  installContextMenu(right);
  ctxOpen = doOpen; ctxEdit = doEdit; ctxMove = doMove; ctxNewFile = doNewFile;

  // About dialog: icon on top, GPLv3, repo link, credit to WinSCP.
  // "What is this and who pays for it" - shown once on first launch and from Help > Support FreeSCP.
  // FreeSCP sends no usage data. The only request it makes on its own is the optional check for a
  // newer version (updatecheck.h); everything else is traffic to the servers the user connects to.
  // The Ko-fi page opens in the browser, on click.
  static const char * const kKofiUrl = "https://ko-fi.com/oriolegea";
  auto showWelcome = [&](bool firstRun){
    QDialog d(&window); d.setWindowTitle(firstRun ? FscText::tr("Welcome to FreeSCP") : FscText::tr("Support FreeSCP"));
    auto * lay = new QVBoxLayout(&d); lay->setContentsMargins(26, 22, 26, 18); lay->setSpacing(12);
    auto * icon = new QLabel; icon->setAlignment(Qt::AlignHCenter);
    icon->setPixmap(QPixmap(":/winscp.png").scaled(84, 84, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    lay->addWidget(icon);
    auto * body = new QLabel(
      "<div align='center'>"
      "<h2 style='margin:4px'>FreeSCP is 100% free</h2>"
      "<p style='margin:2px;color:gray'>No paid tier, no ads, no account.</p>"
      "</div>"
      "<table cellspacing='8' style='margin-top:6px'>"
      "<tr><td><b>Free&nbsp;forever</b></td><td>Every feature, for everyone. There is nothing to unlock.</td></tr>"
      "<tr><td><b>Open&nbsp;source</b></td><td>GPLv3 &mdash; the code is at "
      "<a href='https://github.com/oegea/FreeSCP'>github.com/oegea/FreeSCP</a>.</td></tr>"
      "<tr><td><b>Privacy</b></td><td>No usage tracking. Crash reports are off by default and "
      "require confirmation before sending. See Help for details. Optional update checks contact GitHub.</td></tr>"
      "</table>"
      "<p style='margin:10px 2px 0'>FreeSCP is built in spare time. If it is useful to you and you would "
      "like to help its development, you can buy me a coffee &mdash; entirely optional.</p>");
    body->setTextFormat(Qt::RichText); body->setOpenExternalLinks(true); body->setWordWrap(true);
    body->setMinimumWidth(430); body->setMaximumWidth(470);
    lay->addWidget(body);
    auto * bb = new QDialogButtonBox;
    auto * coffee = bb->addButton(QString::fromUtf8("\xE2\x98\x95  Buy me a coffee (Ko-fi)"), QDialogButtonBox::ActionRole);
    auto * go = bb->addButton(firstRun ? "Start using FreeSCP" : "Close", QDialogButtonBox::AcceptRole);
    go->setDefault(true);
    lay->addWidget(bb);
    QObject::connect(coffee, &QPushButton::clicked, [&]{ QDesktopServices::openUrl(QUrl(kKofiUrl)); });
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    if (!qEnvironmentVariableIsEmpty("WINSCP_WELCOME_SHOT"))   // dev affordance: render the dialog and return
      QTimer::singleShot(150, &d, [&]{ d.grab().save(qEnvironmentVariable("WINSCP_WELCOME_SHOT")); d.accept(); });
    d.exec();
  };

  auto showAbout = [&]{
    QDialog d(&window); d.setWindowTitle(FscText::tr("About FreeSCP"));
    auto * lay = new QVBoxLayout(&d);
    auto * icon = new QLabel; icon->setAlignment(Qt::AlignHCenter);
    icon->setPixmap(QPixmap(":/winscp.png").scaled(96, 96, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    lay->addWidget(icon);
    const auto revision=QStringLiteral(FSC_REVISION).isEmpty()?FscText::tr("Unknown"):QStringLiteral(FSC_REVISION);
    const QStringList lines{
      "FreeSCP", "Fork: anli-xsigns/FreeSCP",
      "Version: "+QCoreApplication::applicationVersion(),
      "Build: " FSC_BUILD, "Commit: "+revision,
      FscText::tr("Base version: %1").arg(FSC_BASE),
      FscText::tr("Operating system: %1").arg(QSysInfo::prettyProductName()),
      FscText::tr("Architecture: %1").arg(QSysInfo::buildCpuArchitecture()),
      FscText::tr("Installed channel: %1").arg(FSC_CHANNEL),
      FscText::tr("Update channel: %1").arg(releases::channels.at(releases::channel()))};
    auto *heading=new QLabel("<h2>FreeSCP</h2>");
    heading->setTextFormat(Qt::RichText);
    heading->setAlignment(Qt::AlignCenter);
    lay->addWidget(heading);
    auto *values=new QLabel(lines.mid(1).join('\n'));
    values->setTextFormat(Qt::PlainText);
    values->setTextInteractionFlags(Qt::TextSelectableByMouse);
    lay->addWidget(values);
    auto *link=new QLabel("<a href='https://github.com/anli-xsigns/FreeSCP'>github.com/anli-xsigns/FreeSCP</a>");
    link->setTextFormat(Qt::RichText);
    link->setOpenExternalLinks(true);
    lay->addWidget(link);
    auto *credits=new QLabel("<h3>"+FscText::tr("Contributors and license")+"</h3><b>"+
      FscText::tr("Development and maintenance")+"</b><br>anli-xsigns<br><br>"+
      FscText::tr("Original FreeSCP port: Oriol Egea")+"<br>"+
      FscText::tr("WinSCP: Martin Přikryl and the WinSCP team")+"<br>GPLv3");
    credits->setTextFormat(Qt::RichText);
    credits->setWordWrap(true);
    credits->setMinimumWidth(355);
    lay->addWidget(credits);
    auto *bb=new QDialogButtonBox(QDialogButtonBox::Ok);
    lay->addWidget(bb);
    auto *copy=bb->addButton(FscText::tr("Copy version details"),QDialogButtonBox::ActionRole);
    copy->setObjectName("copyVersion");
    auto *historyButton=new QPushButton(FscText::tr("Version history"));
    lay->insertWidget(lay->count()-1,historyButton);
    QObject::connect(historyButton,&QPushButton::clicked,&d,[&]{updates::history(&d);});
    QObject::connect(copy,&QPushButton::clicked,&d,[lines]{QApplication::clipboard()->setText(lines.join('\n'));});
    QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
    d.exec();
  };

  // The Options > "Show hidden files" toggle (also in Preferences).
  auto * actHidden = new QAction(FscText::tr("Show &hidden files"), &window); actHidden->setCheckable(true); actHidden->setChecked(gShowHidden);
  actHidden->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_H));
  QObject::connect(actHidden, &QAction::toggled, [&](bool on){ gShowHidden = on; left->refresh(); right->refresh();
    QSettings().setValue("prefs/showHidden", on); });

  auto currentServer = [&] {
    const int i = tabBar->currentIndex();
    return i < 0 || i >= int(tabSessions.size()) ? Endpoint{} : tabSessions[i].endpoint;
  };
  auto limitFields = [&](QFormLayout * form) {
    const auto server = currentServer();
    auto * global = new QSpinBox;
    global->setObjectName("globalLimit");
    global->setRange(1, 9);
    global->setValue(gLimits.global);
    form->addRow(FscText::tr("Maximum parallel transfers:"), global);
    auto *automatic=new QCheckBox(FscText::tr("Adjust parallel transfers per server"));
    automatic->setObjectName("adaptiveSlots");
    automatic->setChecked(adaptive.enabled);
    form->addRow(automatic);
    const auto key = transfer::serverKey(server);
    const auto label = protocolName(server.protocol) + " " + u8(server.host) + ":" + key.section(':', 1, 1);
    auto * local = gLimits.addServerField(form, key, label);
    const int index = tabBar->currentIndex();
    const auto site = index >= 0 && index < int(tabSessions.size()) ? tabSessions[index].siteId : QString();
    const int session = visibleSession();
    auto * total = transfer::Bandwidth::field(bandwidth.global, "totalKB");
    auto * profile = transfer::Bandwidth::field(bandwidth.connection(site, session), "profileKB");
    profile->setEnabled(session != 0);
    form->addRow(FscText::tr("Total speed (KB/s):"), total);
    form->addRow(site.isEmpty() ? FscText::tr("Current connection (KB/s):") :
                                 FscText::tr("Current profile (KB/s):"), profile);
    return [&, global, local, key, total, profile, site, session, automatic] {
      if (!gLimits.save(global->value(), key, local->value())) return false;
      adaptive.enable(automatic->isChecked());
      if (!adaptive.enabled) slotSummary->hide();
      bandwidth.save(total->value(), site, session, profile->value());
      redistribute();
      return true;
    };
  };
  auto * limitsButton = new QPushButton(FscText::tr("Limits…"));
  limitsButton->setObjectName("transferLimits");
  controls->addWidget(limitsButton);
  QObject::connect(limitsButton, &QPushButton::clicked, &window, [&] {
    QDialog dialog(&window);
    dialog.setWindowTitle(FscText::tr("Transfer limits"));
    auto * form = new QFormLayout(&dialog);
    auto apply = limitFields(form);
    auto draft=bandwidth.schedule;
    auto *schedules=new QPushButton(FscText::tr("Bandwidth schedules"));
    schedules->setObjectName("rateWindows");
    form->addRow(schedules);
    QObject::connect(schedules,&QPushButton::clicked,&dialog,[&]{draft.edit(&dialog,transferSite());});
    const auto ids = selectedIds();
    const auto id = ids.size() == 1 ? ids.first() : 0;
    auto * speed = transfer::Bandwidth::field(records.value(id).settings.speedLimitKB, "jobKB");
    speed->setEnabled(id && canCancel(statusOf(id)));
    form->addRow(FscText::tr("Selected transfer (KB/s):"), speed);
    auto * buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    form->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() == QDialog::Accepted && apply()) {
      if (draft.save()) { bandwidth.schedule=draft; refreshRates(true); }
      else QMessageBox::warning(&window,dialog.windowTitle(),FscText::tr("Could not save bandwidth schedules."));
      if (id && records.contains(id) && speed->isEnabled() && canCancel(statusOf(id))) {
        records[id].settings.speedLimitKB = speed->value();
        saveQueue();
      }
      dispatch();
    }
  });
  auto preferencesAt = [&](const QString &field){
    QDialog d(&window); d.setWindowTitle(FscText::tr("Preferences")); d.resize(920, 560);
    auto * outer = new QVBoxLayout(&d);
    auto * tabs = new QTabWidget(&d);
    auto *body=new QHBoxLayout;
    outer->addLayout(body,1);

    // --- Environment ---
    auto * envTab = new QWidget; auto * envLay = new QVBoxLayout(envTab);
    auto *language=new QComboBox;
    language->setObjectName("language");
    language->addItem(FscText::tr("System language"),QString());
    language->addItem("Deutsch","de");
    language->addItem("English","en");
    language->setCurrentIndex(language->findData(FscText::preference()));
    auto *languageLabel=new QLabel(FscText::tr("Language"));
    languageLabel->setBuddy(language);
    envLay->addWidget(languageLabel);
    envLay->addWidget(language);
    auto *languageNotice=new QLabel(FscText::tr("Language changes take effect the next time you start FreeSCP."));
    languageNotice->setObjectName("languageNotice");
    languageNotice->setWordWrap(true);
    envLay->addWidget(languageNotice);
    auto * cbHidden = new QCheckBox(FscText::tr("Show hidden files")); cbHidden->setChecked(gShowHidden);
    cbHidden->setObjectName("showHidden");
    auto * cbDel = new QCheckBox(FscText::tr("Confirm file deletion")); cbDel->setChecked(gConfirmDelete);
    cbDel->setObjectName("confirmDelete");
    auto *deleteCount=new QSpinBox;
    auto *deleteMiB=new QSpinBox;
    for (auto *limit:{deleteCount,deleteMiB}) limit->setRange(1,2147483647);
    deleteCount->setValue(deletionReview::countLimit());
    deleteMiB->setValue(deletionReview::sizeLimit());
    deleteCount->setPrefix(FscText::tr("Extra confirmation from item count: "));
    deleteMiB->setPrefix(FscText::tr("Or size in MiB: "));
    auto * cbOvr = new QCheckBox(FscText::tr("Confirm overwrites")); cbOvr->setChecked(gConfirmOverwrite);
    cbOvr->setObjectName("confirmOverwrite");
    auto * cbSession = new QCheckBox(FscText::tr("Restore open tabs at startup (local tabs and saved connections)"));
    cbSession->setObjectName("restoreSession");
    cbSession->setChecked(workspace::restoreEnabled());
    envLay->addWidget(cbSession);
    auto *hoverFolders=new QCheckBox(FscText::tr("Open folders after hovering for 700 ms while dragging"));
    hoverFolders->setChecked(QSettings().value("drag/openFolders",true).toBool());
    envLay->addWidget(hoverFolders);
    auto *hoverTabs=new QCheckBox(FscText::tr("Activate tabs after hovering for 700 ms while dragging"));
    hoverTabs->setChecked(QSettings().value("drag/openTabs",true).toBool());
    envLay->addWidget(hoverTabs);
    auto * cbUpd = new QCheckBox(FscText::tr("Check for new &versions at startup")); cbUpd->setChecked(updates::enabled());
    cbUpd->setObjectName("updateCheck");
    auto *channel=new QComboBox;
    channel->setObjectName("updateChannel");
    channel->addItems(releases::channels);
    channel->setCurrentIndex(releases::channel());
    auto *effect=new QLabel;
    effect->setObjectName("channelEffect");
    effect->setWordWrap(true);
    auto previewChannel=[=] {
      const auto selected=channel->currentIndex();
      effect->setText(QStringList{FscText::tr("Stable releases only. No downgrade."),
        FscText::tr("Stable and Beta releases, including prereleases."),
        FscText::tr("All releases, including experimental Dev builds.")}.at(selected));
    };
    QObject::connect(channel,&QComboBox::currentIndexChanged,envTab,previewChannel);
    previewChannel();
    envLay->addWidget(new QLabel(FscText::tr("Update channel")));
    envLay->addWidget(channel);
    envLay->addWidget(effect);
    auto *autoInstall=new QCheckBox(FscText::tr("Install verified fork updates on safe exit"));
    autoInstall->setObjectName("installUpdates");
    autoInstall->setChecked(updates::automatic());
    autoInstall->setEnabled(updates::supported());
    auto * updHint = new QLabel(FscText::tr("Check anli-xsigns/FreeSCP daily. Automatic installation requires a signed package and a user-managed copy."));
    updHint->setWordWrap(true); updHint->setStyleSheet("color: gray; margin-left: 22px;");
#ifdef Q_OS_MACOS
    auto *showMenu=new QCheckBox(FscText::tr("Show FreeSCP in the menu bar"));
    showMenu->setObjectName("macMenu");
    showMenu->setChecked(macMenu::Status::enabled());
    envLay->addWidget(showMenu);
    auto *stay=new QCheckBox(FscText::tr("Keep FreeSCP running when the main window closes"));
    stay->setObjectName("stayRunning");
    stay->setChecked(QSettings().value("menu/stayRunning",false).toBool());
    envLay->addWidget(stay);
    auto *dockOption=new QCheckBox(FscText::tr("Show transfer progress in the Dock"));
    dockOption->setObjectName("macDockProgress");
    dockOption->setChecked(showDock);
    envLay->addWidget(dockOption);
    auto *dockCount=new QComboBox;
    dockCount->setObjectName("dockCount");
    dockCount->addItems({FscText::tr("Running jobs only"),FscText::tr("All open jobs")});
    dockCount->setCurrentIndex(dockAll ? 1 : 0);
    dockCount->setEnabled(showDock);
    QObject::connect(dockOption,&QCheckBox::toggled,dockCount,&QWidget::setEnabled);
    envLay->addWidget(dockCount);
    auto *finderIcons=new QCheckBox(FscText::tr("Show individual Finder icons for local files"));
    finderIcons->setObjectName("finderIcons");
    auto *thumbnails=new QCheckBox(FscText::tr("Show local PNG and JPEG thumbnails"));
    thumbnails->setObjectName("thumbnails");
    finderIcons->setChecked(QSettings().value("panel/finderIcons").toBool());
    thumbnails->setChecked(QSettings().value("panel/thumbnails").toBool());
    envLay->addWidget(finderIcons);
    envLay->addWidget(thumbnails);
#endif
    envLay->addWidget(cbHidden); envLay->addWidget(cbDel); envLay->addWidget(deleteCount); envLay->addWidget(deleteMiB); envLay->addWidget(cbOvr);
    envLay->addSpacing(10); envLay->addWidget(cbUpd); envLay->addWidget(autoInstall); envLay->addWidget(updHint); envLay->addStretch(1);
    tabs->addTab(envTab, FscText::tr("Environment"));

    // --- Transfer ---
    auto * trTab = new QWidget; auto * trForm = new QFormLayout(trTab);
    auto applyLimits = limitFields(trForm);
    auto * xferSummary = new QLabel(transferSummary(engine::transferSettings())); xferSummary->setWordWrap(true);
    auto * xferEdit = new QPushButton(FscText::tr("Transfer settings\xE2\x80\xA6"));
    xferEdit->setObjectName("transferDefaults");
    trForm->addRow(FscText::tr("Transfer settings:"), xferSummary);
    trForm->addRow("", xferEdit);
    trForm->addRow(new QLabel(FscText::tr("Transfer settings saved in this subdialog take effect immediately.")));
    QObject::connect(xferEdit, &QPushButton::clicked, &d, [&, xferSummary] {
      if (editTransferSettings(&d)) xferSummary->setText(transferSummary(engine::transferSettings()));
    });
    tabs->addTab(trTab, FscText::tr("Transfer"));

    // --- Endurance: WinSCP's "Automatic reconnect" ---
    auto * enTab = new QWidget; auto * enLay = new QVBoxLayout(enTab);
    auto * enBox = new QGroupBox(FscText::tr("Automatic reconnect"));
    auto * enGrid = new QGridLayout(enBox);
    auto secs = [](const char * name, int ms, int fallback) {
      auto * sp = new QSpinBox; sp->setObjectName(name); sp->setRange(1, 300); sp->setValue(ms > 0 ? ms / 1000 : fallback); return sp; };
    auto * cbXfer = new QCheckBox(FscText::tr("&Automatically reconnect session, if it breaks during transfer")); cbXfer->setObjectName("reopenAutoCheck");
    cbXfer->setChecked(gEndurance.reopenAuto > 0);
    auto * spXfer = secs("reopenAuto", gEndurance.reopenAuto, 5);
    auto * cbIdle = new QCheckBox(FscText::tr("Automatically reconnect session, if it breaks &while idle")); cbIdle->setObjectName("reopenAutoIdleCheck");
    cbIdle->setChecked(gReopenAutoIdleMs > 0);
    auto * spIdle = secs("reopenAutoIdle", gReopenAutoIdleMs, 9);
    auto * cbStall = new QCheckBox(FscText::tr("Automatically reconnect session, if it &stalls")); cbStall->setObjectName("reopenAutoStallCheck");
    cbStall->setChecked(gEndurance.reopenAutoStall > 0);
    auto * spStall = secs("reopenAutoStall", gEndurance.reopenAutoStall, 60);
    auto * spKeep = new QSpinBox; spKeep->setObjectName("reopenTimeout"); spKeep->setRange(0, 86400);
    spKeep->setSpecialValueText("Unlimited"); spKeep->setValue(gReopenTimeoutMs / 1000);
    int row = 0;
    auto addPair = [&](QCheckBox * cb, QSpinBox * sp, const char * label) {
      enGrid->addWidget(cb, row++, 0, 1, 3);
      auto * l = new QLabel(label); l->setBuddy(sp);
      enGrid->addWidget(l, row, 0, Qt::AlignRight); enGrid->addWidget(sp, row, 1); enGrid->addWidget(new QLabel(FscText::tr("seconds")), row++, 2);
      auto sync = [cb, sp, l] { sp->setEnabled(cb->isChecked()); l->setEnabled(cb->isChecked()); };
      sync(); QObject::connect(cb, &QCheckBox::toggled, sp, sync);
    };
    addPair(cbXfer, spXfer, "&Reconnect after:");
    addPair(cbIdle, spIdle, "Reco&nnect after:");
    auto *cbInactive=new QCheckBox(FscText::tr("Reconnect inactive tabs"));
    cbInactive->setObjectName("reopenInactiveTabs");
    cbInactive->setChecked(reopenInactive);
    cbInactive->setEnabled(cbIdle->isChecked());
    QObject::connect(cbIdle,&QCheckBox::toggled,cbInactive,&QCheckBox::setEnabled);
    enGrid->addWidget(cbInactive,row++,0,1,3);
    addPair(cbStall, spStall, "Re&connect after:");
    { auto * l = new QLabel(FscText::tr("&Keep reconnecting for:")); l->setBuddy(spKeep);
      enGrid->addWidget(l, row, 0, Qt::AlignRight); enGrid->addWidget(spKeep, row, 1); enGrid->addWidget(new QLabel(FscText::tr("seconds")), row++, 2); }
    enGrid->setColumnStretch(3, 1);
    enLay->addWidget(enBox); enLay->addStretch(1);
    tabs->addTab(enTab, FscText::tr("Endurance"));

    // --- Panels ---
    auto * pnTab = new QWidget; auto * pnLay = new QVBoxLayout(pnTab);
    auto * theme = new QComboBox;
    theme->setObjectName("appearance");
    theme->addItems({FscText::tr("System"), FscText::tr("Light"), FscText::tr("Dark")});
    theme->setCurrentIndex(appearance.mode());
    auto * themeLabel = new QLabel(FscText::tr("Appearance"));
    themeLabel->setBuddy(theme);
    pnLay->addWidget(themeLabel);
    pnLay->addWidget(theme);
    auto *iconSizes=new iconsizes::Settings;
    pnLay->addWidget(iconSizes);
    auto * cbAlt = new QCheckBox(FscText::tr("Alternating row colors")); cbAlt->setChecked(gAltColors);
    cbAlt->setObjectName("alternateRows");
    auto * cmpBox = new QGroupBox(FscText::tr("Compare directories"));
    auto * cmpLay = new QVBoxLayout(cmpBox);
    auto * cbCmpTime = new QCheckBox(FscText::tr("Compare by &time (mark the newer file)")); cbCmpTime->setChecked(gCompareByTime);
    cbCmpTime->setObjectName("compareTime");
    auto * cbCmpSize = new QCheckBox(FscText::tr("Compare by &size (mark files whose sizes differ)")); cbCmpSize->setChecked(gCompareBySize);
    cbCmpSize->setObjectName("compareSize");
    auto * cmpHint = new QLabel(FscText::tr("Files that exist in one panel only are always marked."));
    cmpHint->setStyleSheet("color: gray;");
    cmpLay->addWidget(cbCmpTime); cmpLay->addWidget(cbCmpSize); cmpLay->addWidget(cmpHint);
    auto colors=fileColors::load();
    auto *rules=new QPushButton(FscText::tr("File colors…"));
    rules->setObjectName("fileColors");
    QObject::connect(rules,&QPushButton::clicked,&d,[&]{fileColors::edit(&d,colors);});
    pnLay->addWidget(rules);
    auto *foldersByName=new QCheckBox(FscText::tr("Always sort folders by name"));
    foldersByName->setObjectName("foldersByName");
    foldersByName->setChecked(QSettings().value("prefs/foldersByName",false).toBool());
    pnLay->addWidget(cbAlt);
    pnLay->addWidget(foldersByName);
    pnLay->addWidget(cmpBox); pnLay->addStretch(1);
    tabs->addTab(pnTab, FscText::tr("Panels"));

    // --- Editors: WinSCP's editor list ---
    auto * edTab = new QWidget; auto * edLay = new QVBoxLayout(edTab);
    auto * edBox = new QGroupBox(FscText::tr("Editor preference"));
    auto * edBoxLay = new QHBoxLayout(edBox);
    auto * edList = new QTreeWidget; edList->setObjectName("editorList");
    edList->setRootIsDecorated(false); edList->setHeaderLabels({ FscText::tr("Editor"), FscText::tr("Mask") });
    edList->setColumnWidth(0, 260);
    auto edItems = std::make_shared<std::vector<exteditor::Editor>>(gEditors);
    auto fillEd = [edList, edItems](int select) {
      edList->clear();
      for (const exteditor::Editor & e : *edItems)
        edList->addTopLevelItem(new QTreeWidgetItem({ QString::fromStdString(exteditor::describe(e)), QString::fromStdString(e.mask) }));
      if (select >= 0 && select < edList->topLevelItemCount()) edList->setCurrentItem(edList->topLevelItem(select));
    };
    fillEd(0);
    auto * edBtns = new QVBoxLayout;
    auto * edAdd = new QPushButton(FscText::tr("&Add\xE2\x80\xA6")); auto * edEdit = new QPushButton(FscText::tr("&Edit\xE2\x80\xA6"));
    auto * edUp = new QPushButton(FscText::tr("&Up")); auto * edDown = new QPushButton(FscText::tr("&Down")); auto * edRemove = new QPushButton(FscText::tr("&Remove"));
    for (QPushButton * b : { edAdd, edEdit, edUp, edDown, edRemove }) edBtns->addWidget(b);
    edBtns->addStretch(1);
    edBoxLay->addWidget(edList, 1); edBoxLay->addLayout(edBtns);
    auto edCur = [edList] { return edList->indexOfTopLevelItem(edList->currentItem()); };
    auto syncEd = [=] {
      const int i = edCur(), n = (int)edItems->size();
      edEdit->setEnabled(i >= 0); edUp->setEnabled(i > 0); edDown->setEnabled(i >= 0 && i < n - 1);
      edRemove->setEnabled(i >= 0 && n > 1);    // the list is never empty
    };
    syncEd();
    QObject::connect(edList, &QTreeWidget::currentItemChanged, &d, syncEd);
    QObject::connect(edAdd, &QPushButton::clicked, &d, [=, &d] {
      exteditor::Editor e; e.kind = exteditor::External;
      if (!editEditorDialog(&d, e, true)) return;
      int i = edCur(); if (i < 0) i = (int)edItems->size();       // WinSCP: before the selected editor
      edItems->insert(edItems->begin() + i, e); fillEd(i); syncEd();
    });
    auto editCur = [=, &d] {
      const int i = edCur(); if (i < 0) return;
      exteditor::Editor e = (*edItems)[i];
      if (editEditorDialog(&d, e, false)) { (*edItems)[i] = e; fillEd(i); syncEd(); }
    };
    QObject::connect(edEdit, &QPushButton::clicked, &d, editCur);
    QObject::connect(edList, &QTreeWidget::itemDoubleClicked, &d, editCur);
    QObject::connect(edUp, &QPushButton::clicked, &d, [=] { const int i = edCur(); if (i > 0) { std::swap((*edItems)[i], (*edItems)[i - 1]); fillEd(i - 1); syncEd(); } });
    QObject::connect(edDown, &QPushButton::clicked, &d, [=] { const int i = edCur(); if (i >= 0 && i + 1 < (int)edItems->size()) { std::swap((*edItems)[i], (*edItems)[i + 1]); fillEd(i + 1); syncEd(); } });
    QObject::connect(edRemove, &QPushButton::clicked, &d, [=] { const int i = edCur(); if (i >= 0 && edItems->size() > 1) { edItems->erase(edItems->begin() + i); fillEd(qMin(i, (int)edItems->size() - 1)); syncEd(); } });
    auto * edHint = new QLabel(FscText::tr("F4 (Edit) opens a file in the first editor whose mask matches its name. A remote file opened "
                               "in an external editor is uploaded again each time it is saved."));
    edHint->setWordWrap(true); edHint->setStyleSheet("color: gray;");
    auto *fontSettings=new editorfont::Settings(denseFont(QApplication::font()));
    tabs->addTab(fontSettings,FscText::tr("Fonts and colors"));
    edLay->addWidget(edBox, 1); edLay->addWidget(edHint);
    tabs->addTab(edTab, FscText::tr("Editors"));

    // --- Security: the master password protecting the saved sites' passwords ---
    auto * secTab = new QWidget; auto * secLay = new QVBoxLayout(secTab);
    auto * secState = new QLabel; secState->setWordWrap(true);
    auto * secBtn = new QPushButton; secBtn->setObjectName("masterButton");
    auto * secHint = new QLabel(QString(secrets::keychainAvailable()
                                ? "Without a master password, the passwords of saved sites (also tunnel and proxy passwords) are kept "
                                  "in the macOS Keychain, one item per site (\"FreeSCP: <site>\" in Keychain Access): nothing to type. "
                                : "")
                                + "With a master password they are stored encrypted (AES-256) with a key made from it instead; you are "
                                  "asked for it once per start, when a saved password is first needed. Touch ID unlocks saved "
                                  "passwords in FreeSCP for this app session. Keychain permissions still apply.");
    secHint->setWordWrap(true); secHint->setStyleSheet("color: gray;");
    auto * secKeychain = new QCheckBox(FscText::tr("Keep saved passwords in the macOS &Keychain")); secKeychain->setObjectName("useKeychain");
#ifdef Q_OS_LINUX
    secKeychain->setText(FscText::tr("Save new passwords with the Linux Secret Service"));
    secHint->setText(FscText::tr("The master password takes precedence. You can move existing unprotected site, proxy and tunnel passwords separately."));
    auto *migrate=new QPushButton(FscText::tr("Move unprotected passwords…"));
    auto confirmMigration=[&d] {
      const int count=secrets::plainPasswordCount();
      return !count || QMessageBox::question(&d,FscText::tr("Saved passwords"),
        FscText::tr("Move %1 unprotected site, proxy and tunnel passwords to the Secret Service?").arg(count),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes;
    };
#endif
    secKeychain->setVisible(secrets::keychainAvailable());
    auto * secTouchId = new QCheckBox(FscText::tr("Unlock saved passwords with Touch ID at startup")); secTouchId->setObjectName("touchId");
    secTouchId->setVisible(secrets::touchIdAvailable());
    auto refreshSec = [=] {
      const bool on = secrets::masterEnabled();
      secState->setText(secrets::stateText());
      secBtn->setText(on ? FscText::tr("Change or remove the &master password\xE2\x80\xA6") : FscText::tr("Set a &master password\xE2\x80\xA6"));
      const QSignalBlocker block(secKeychain);
      secKeychain->setChecked(secrets::keychainWanted());
      secKeychain->setEnabled(!on && !secrets::touchIdWanted());
#ifdef Q_OS_LINUX
      migrate->setVisible(secrets::keychainEnabled() && secrets::plainPasswordCount()>0);
#endif
      const QSignalBlocker blockTouch(secTouchId);
      secTouchId->setChecked(secrets::touchIdWanted());
      secTouchId->setEnabled(!on && secrets::keychainWanted());
    };
    refreshSec();
    QObject::connect(secBtn, &QPushButton::clicked, &d, [&d, refreshSec] { secrets::showMasterPasswordDialog(&d); refreshSec(); });
    auto changeStore=[&](bool on) {
#ifdef Q_OS_LINUX
      if (on ? !confirmMigration() :
          QMessageBox::warning(&d,FscText::tr("Saved passwords"),
            FscText::tr("Disable the Secret Service and store passwords unprotected in profiles?"),
            QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) {
        refreshSec();
        return;
      }
#endif
      QString error;
      if (!secrets::setUseKeychain(on, &error)) appMessage(&d, FscText::tr("Preferences"), error);
      refreshSec();
    };
    QObject::connect(secKeychain,&QCheckBox::toggled,&d,changeStore);
#ifdef Q_OS_LINUX
    QObject::connect(migrate,&QPushButton::clicked,&d,[&]{ changeStore(true); });
    secLay->addWidget(migrate);
#endif
    QObject::connect(secTouchId, &QCheckBox::toggled, &d, [&d, refreshSec](bool on) {
      QString error;
      if (!secrets::setTouchIdWanted(on, &error)) appMessage(&d, FscText::tr("Preferences"), error);
      refreshSec();
    });
    auto * secBtnRow = new QHBoxLayout; secBtnRow->addWidget(secBtn); secBtnRow->addStretch(1);
    auto *notice=new QLabel(FscText::tr("Password, Keychain and Touch ID changes take effect immediately."));
    notice->setWordWrap(true);
    auto *locking=new QPushButton(FscText::tr("Automatic password lock…"));
    QObject::connect(locking,&QPushButton::clicked,&d,[&]{credentialLock.configure(&d);});
    secLay->addWidget(locking);
    secLay->addWidget(notice);
    secLay->addWidget(secState); secLay->addWidget(secKeychain); secLay->addWidget(secTouchId);
    secLay->addLayout(secBtnRow); secLay->addSpacing(8); secLay->addWidget(secHint);
    // SSH agent: which socket. Empty = the environment's SSH_AUTH_SOCK, which is right almost always.
    auto * agBox = new QGroupBox(FscText::tr("SSH agent"));
    auto * agLay = new QVBoxLayout(agBox);
    auto * agRow = new QHBoxLayout;
    auto * agEdit = new QLineEdit(QSettings().value("ssh/agentSocket").toString()); agEdit->setObjectName("agentSocket");
    const QString envSock = qEnvironmentVariable("SSH_AUTH_SOCK");
    agEdit->setPlaceholderText(envSock.isEmpty() ? "SSH_AUTH_SOCK is not set" : envSock);
    agEdit->setClearButtonEnabled(true);
    auto * agLabel = new QLabel(FscText::tr("Agent &socket:")); agLabel->setBuddy(agEdit);
    agRow->addWidget(agLabel); agRow->addWidget(agEdit, 1);
    auto * agHint = new QLabel(FscText::tr("FreeSCP uses the keys of the SSH agent you already run (ssh-agent, KeePassXC, 1Password, "
                               "Secretive, gpg-agent\xE2\x80\xA6) and never starts one. Leave this empty to use the "
                               "SSH_AUTH_SOCK environment variable; enter the socket's path if your agent uses another "
                               "one, or if applications started from the desktop do not get the variable."));
    agHint->setWordWrap(true); agHint->setStyleSheet("color: gray;");
    agLay->addLayout(agRow); agLay->addWidget(agHint);
    secLay->addSpacing(10); secLay->addWidget(agBox); secLay->addStretch(1);
    tabs->addTab(secTab, FscText::tr("Security"));
    auto *comparisonSettings=new comparetools::Settings;
    tabs->addTab(comparisonSettings,FscText::tr("Comparison tools"));
    QVariantMap comparisonMap;
    auto * openSettings=new openRules::Settings(tabs);
    auto *keySettings=new shortcuts::Settings;
    tabs->addTab(keySettings,FscText::tr("Keyboard shortcuts"));
    tabs->addTab(openSettings,FscText::tr("Open with"));
    QVariantMap openMap;
    { bool okIdx = false; const int forced = qEnvironmentVariable("WINSCP_PREFS_TAB").toInt(&okIdx);   // dev: render a given page
      if (okIdx && forced >= 0 && forced < tabs->count()) tabs->setCurrentIndex(forced); }

    auto * bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    auto *navigation=new PreferenceSearch(tabs);
    body->addWidget(navigation);
    body->addWidget(tabs,1);
    outer->addWidget(bb);
    QObject::connect(bb,&QDialogButtonBox::accepted,&d,[&] {
      if (!keySettings->validate()) navigation->invalid(keySettings);
      else if (!fontSettings->validate()) navigation->invalid(fontSettings);
      else if (!comparisonSettings->validate(comparisonMap)) navigation->invalid(comparisonSettings);
      else if (openSettings->validate(openMap)) d.accept();
      else navigation->invalid(openSettings);
    });
    QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
    if (!field.isEmpty()) {
      auto *target=d.findChild<QWidget*>(field);
      if (!target) return;
      for (int i=0;i<tabs->count();++i) if (tabs->widget(i)->isAncestorOf(target)) {
        tabs->setCurrentIndex(i);
        navigation->invalid(tabs->widget(i));
        target->setFocus(Qt::ShortcutFocusReason);
        break;
      }
    }
    if (execDialog(d, "preferences") != QDialog::Accepted || !openSettings->validate(openMap)) return;
    if (!keySettings->validate() || !fontSettings->validate() || !comparisonSettings->validate(comparisonMap)) return;
    if (language->currentIndex()==0) QSettings().remove(FscText::languageKey);
    else QSettings().setValue(FscText::languageKey,language->currentData());
    QSettings().setValue("comparison/tools",comparisonMap);
    keySettings->save(&window);
    fontSettings->save();
    fileColors::save(colors);
    left->reloadColors();
    right->reloadColors();
#ifdef Q_OS_MACOS
    QSettings().setValue("menu/stayRunning",stay->isChecked());
    menuBarStatus.enable(showMenu->isChecked());
    showDock=dockOption->isChecked();
    dockAll=dockCount->currentIndex()==1;
    QSettings().setValue("menu/dockAll",dockAll);
    QSettings().setValue("menu/dockProgress",showDock);
    QSettings().setValue("panel/finderIcons",finderIcons->isChecked());
    QSettings().setValue("panel/thumbnails",thumbnails->isChecked());
    left->artwork.configure();
    right->artwork.configure();
    refreshDock();
#endif
    iconSizes->save();
    QSettings().setValue("openByExtension",openMap);
    gShowHidden = cbHidden->isChecked(); gConfirmDelete = cbDel->isChecked();
    appearance.save(Appearance::Mode(theme->currentIndex()));
    refreshStyles();
    gConfirmOverwrite = cbOvr->isChecked(); gAltColors = cbAlt->isChecked();
    gCompareByTime = cbCmpTime->isChecked(); gCompareBySize = cbCmpSize->isChecked();
    workspace::setRestoreEnabled(cbSession->isChecked());
    QSettings().setValue("drag/openFolders",hoverFolders->isChecked());
    QSettings().setValue("drag/openTabs",hoverTabs->isChecked());
    updates::setEnabled(cbUpd->isChecked());
    updates::setAutomatic(autoInstall->isChecked());
    QSettings().setValue("updates/channel",channel->currentText());
    actHidden->setChecked(gShowHidden);
    QSettings s;
    s.setValue("ssh/agentSocket", agEdit->text().trimmed());
    engine::setAgentSocket(s8(agEdit->text().trimmed()));
    s.setValue("prefs/deleteCount",deleteCount->value());
    s.setValue("prefs/deleteMiB",deleteMiB->value());
    s.setValue("prefs/showHidden", gShowHidden); s.setValue("prefs/confirmDelete", gConfirmDelete);
    s.setValue("prefs/confirmOverwrite", gConfirmOverwrite);
    if (applyLimits()) dispatch();
    s.setValue("prefs/altColors", gAltColors);
    s.setValue("prefs/foldersByName",foldersByName->isChecked());
    s.setValue("prefs/compareByTime", gCompareByTime); s.setValue("prefs/compareBySize", gCompareBySize);
    gEditors = *edItems; saveEditors(gEditors);
    gEndurance.reopenAuto = cbXfer->isChecked() ? spXfer->value() * 1000 : 0;
    gEndurance.reopenAutoStall = cbStall->isChecked() ? spStall->value() * 1000 : 0;
    gReopenAutoIdleMs = cbIdle->isChecked() ? spIdle->value() * 1000 : 0;
    reopenInactive=cbInactive->isChecked();
    s.setValue("endurance/inactiveTabs",reopenInactive);
    if (attempt && (!reopenInactive || !gReopenAutoIdleMs)) attempt->cancelled=true;
    for (int i=0; i<int(tabSessions.size()); ++i) {
      auto &tab=tabSessions[i];
      if (!tab.retry.paused && !tab.retry.dismissed) {
        tab.retry={};
        if (tab.lost) tabBar->setTabToolTip(i,FscText::tr("Connection lost"));
      }
    }
    gReopenTimeoutMs = spKeep->value() * 1000;
    gEndurance.reopenTimeout = gReopenTimeoutMs;
    engine::setEndurance(gEndurance);
    s.setValue("endurance/reopenAuto", gEndurance.reopenAuto); s.setValue("endurance/reopenAutoStall", gEndurance.reopenAutoStall);
    s.setValue("endurance/reopenAutoIdle", gReopenAutoIdleMs); s.setValue("endurance/reopenTimeout", gReopenTimeoutMs);
    left->view()->setAlternatingRowColors(gAltColors); right->view()->setAlternatingRowColors(gAltColors);
    left->refresh(); right->refresh();
  };

  auto addBookmark = [&]{
    const auto p = active->path();
    auto scope = bookmarkScope(active);
    if (!scope.isEmpty()) {
      const QStringList options{FscText::tr("Global bookmarks"),FscText::tr("Profile: %1").arg(workspace::profileName(transferSite()))};
      bool ok = false;
      const auto selected = QInputDialog::getItem(&window,FscText::tr("Add bookmark"),p,options,0,false,&ok);
      if (!ok || scope!=bookmarkScope(active)) return;
      if (selected==options.first()) scope.clear();
    }
    auto bm = bookmarkList(scope);
    if (!bm.contains(p)) { bm << p; setBookmarkList(bm,scope); }
    updateBookmarks();
    window.statusBar()->showMessage(FscText::tr("Bookmarked ") + p);
  };
  auto showXferCaption = [&] {
    const auto effective = profileTransfers(transferSite());
    const bool def = transferSummary(effective) == transferSummary(engine::TransferSettings());
    tbXfer->setText(def ? FscText::tr("Transfer Settings: Default") : FscText::tr("Transfer Settings: Custom"));
    tbXfer->setToolTip(FscText::tr("Transfer settings: ") + transferSummary(effective));
  };
  showXferCaption();
  QObject::connect(tbXfer, &QAction::hovered, &window, showXferCaption);
  QObject::connect(tabBar, &QTabBar::currentChanged, &window, showXferCaption);

  auto showPreferences=[&]{preferencesAt({});};
  #include "additionalwindows.h"
  #include "movetabs.h"
  #include "windowlayout.h"
  auto *searchAction=new QAction(FscText::tr("Search connections, commands and settings"),&window);
  searchAction->setObjectName("quickSearchAction");
  QAction * actPrefs = nullptr;
  // Menu bar in WinSCP's Commander order: Local, Mark, Files, Commands, Tabs, Options, Remote, Help.
  // "Local" acts on the left panel and "Remote" on the right one, as in WinSCP.
  {
    auto * mb = window.menuBar();
    auto sideMenu = [&](const QString & title, FilePanel * pn) {
      auto * m = mb->addMenu(title);
      auto on = [&, pn](const std::function<void()> & f) -> std::function<void()> { return [&, pn, f]{ pn->onActivated(); f(); }; };
      auto * go = m->addMenu(FscText::tr("&Go To"));
      go->addAction(appIcon("opendir"), FscText::tr("&Open Directory/Bookmark\xE2\x80\xA6\tCtrl+O"), on(doOpenDir));
      go->addSeparator();
      go->addAction(appIcon("parent"), FscText::tr("&Parent Directory\tBackspace"), on([&]{ active->goUp(); }));
      go->addAction(appIcon("root"), FscText::tr("&Root Directory\tCtrl+\\"), on([&]{ active->navigate("/"); }));
#ifdef Q_OS_MACOS
      go->addAction(appIcon("home"), FscText::tr("&Home Directory"), on([&]{ if (active->onHome) active->onHome(); }));
#else
      go->addAction(appIcon("home"), FscText::tr("&Home Directory\tCtrl+H"), on([&]{ if (active->onHome) active->onHome(); }));
#endif
      go->addSeparator();
      go->addAction(appIcon("back"), FscText::tr("&Back\tAlt+Left"), on([&]{ active->goBack(); }));
      go->addAction(appIcon("forward"), FscText::tr("&Forward\tAlt+Right"), on([&]{ active->goForward(); }));
      m->addAction(appIcon("refresh"), FscText::tr("&Refresh\tCtrl+R"), on([&]{ active->refresh(); }));
      m->addSeparator();
      m->addAction(appIcon("bookmark"), FscText::tr("&Add Path to Bookmarks\tCtrl+B"), on(addBookmark));
      auto * pairs = m->addMenu(FscText::tr("Directory pairs"));
      pairs->setObjectName(pn==left ? "pairsLeft" : "pairsRight");
      QObject::connect(pairs,&QMenu::aboutToShow,&window,[&,pairs] {
        pairs->clear();
        const auto scope=bookmarkScope(right);
        if (scope.isEmpty() || left->isRemote() || !right->isRemote()) {
          pairs->addAction(FscText::tr("Connect with a saved profile first."))->setEnabled(false);
          return;
        }
        auto valid = [&,scope] { return !busy() && right->isRemote() && scope==bookmarkScope(right); };
        pairs->addAction(FscText::tr("Save current pair…"),[&,scope,valid] {
          if (valid()) directoryPairs::edit(&window,scope,{{},left->path(),right->path()});
        });
        const auto entries = directoryPairs::read(scope);
        if (entries.isEmpty()) return;
        auto * edit = pairs->addMenu(FscText::tr("Edit pair"));
        auto * remove = pairs->addMenu(FscText::tr("Remove pair"));
        pairs->addSeparator();
        for (const auto & p : entries) {
          const auto label=QString(p.name).replace("&","&&");
          edit->addAction(label,[&,valid,scope,p] { if (valid()) directoryPairs::edit(&window,scope,p); });
          remove->addAction(label,[&,valid,scope,p] {
            if (valid() && QMessageBox::question(&window,FscText::tr("Remove pair"),
                FscText::tr("Remove directory pair %1?").arg(p.name),QMessageBox::Yes|QMessageBox::Cancel,
                QMessageBox::Cancel)==QMessageBox::Yes) directoryPairs::store(scope,p.name,{});
          });
          auto * action = pairs->addAction(label,[&,valid,p] {
            if (!valid()) return;
            const auto error=directoryPairs::open(left,right,p);
            if (error.isEmpty()) syncBanner->reset();
            if (!error.isEmpty()) appMessage(&window,FscText::tr("Directory pair"),error);
          });
          action->setData(p.name);
          action->setStatusTip(p.local+" ↔ "+p.remote);
        }
      });
      auto * bm = m->addMenu(FscText::tr("&Bookmarks"));
      bm->setObjectName(pn==left ? "bookmarksLeft" : "bookmarksRight");
      QObject::connect(bm, &QMenu::aboutToShow, [&, bm, pn]{
        bm->clear();
        const auto profile = bookmarkScope(pn);
        auto section = [&](const QString & title, const QString & scope) {
          bm->addSection(title);
          const auto paths = bookmarkList(scope);
          for (auto path : paths) {
            auto * item = bm->addAction(appIcon("bookmark"),QString(path).replace("&","&&"),[&,pn,path,profile] {
              if (profile==bookmarkScope(pn)) { pn->onActivated(); pn->navigate(path); }
            });
            item->setData(path);
          }
          if (paths.isEmpty()) bm->addAction(FscText::tr("(no bookmarks)"))->setEnabled(false);
          if (paths.contains(pn->path())) bm->addAction(FscText::tr("&Remove current directory"),[&,pn,scope,profile] {
            if (profile!=bookmarkScope(pn)) return;
            auto b=bookmarkList(scope);
            b.removeAll(pn->path());
            setBookmarkList(b,scope);
            updateBookmarks();
          });
        };
        section(FscText::tr("Global bookmarks"),{});
        if (!profile.isEmpty()) section(FscText::tr("Profile: %1").arg(workspace::profileName(transferSite())),profile);
        const auto scope=fileScope(pn);
        bm->addSection(FscText::tr("File favorites"));
        if (scope.isEmpty()) {
          bm->addAction(FscText::tr("Connect using a saved profile"))->setEnabled(false);
          return;
        }
        const auto key="files/"+scope;
        const auto files=bookmarkList(key);
        if (files.isEmpty()) bm->addAction(FscText::tr("(no bookmarks)"))->setEnabled(false);
        for (const auto &path:files) {
          auto *entry=bm->addMenu(QString(path).replace("&","&&"));
          entry->addAction(FscText::tr("Select file"),[&,pn,path,scope] {
            if (!visitFile(pn,scope,path)) favoriteError();
          });
          entry->addAction(FscText::tr("Remove favorite"),[key,path] {
            auto paths=bookmarkList(key);
            paths.removeAll(path);
            setBookmarkList(paths,key);
          });
        }
      });
      m->addSeparator();
      m->addAction(appIcon("filter"), FscText::tr("&Filter\xE2\x80\xA6\tCtrl+Alt+I"), on(doFilter));
      auto * sort = m->addMenu(FscText::tr("&Sort"));
      sort->setObjectName(pn==left ? "sortLeft" : "sortRight");
      QObject::connect(sort, &QMenu::aboutToShow, [sort, pn]{
        sort->clear();
        const QStringList cols = pn->dumpColumns().value(0).split(" | ");
        for (int i = 0; i < cols.size(); ++i) {
          if (pn->view()->isColumnHidden(i)) continue;
          auto * action = sort->addAction(FscText::tr("By ") + pn->view()->model()->headerData(i,Qt::Horizontal).toString(),
                                        [pn, i]{ pn->sortByColumn(i); });
          action->setData(i);
        }
      });
      auto * tree = m->addAction(appIcon("tree"), FscText::tr("&Tree"));
      tree->setCheckable(true);
      bothPanels<<tree<<pairs->menuAction();
      QObject::connect(tree, &QAction::triggered, [pn](bool v){ pn->setTreeVisible(v); });
      QObject::connect(m, &QMenu::aboutToShow, [tree, pn]{ tree->setChecked(pn->treeVisible()); });
    };

    sideMenu(FscText::tr("&Local"), left);

    auto * mMark = mb->addMenu(FscText::tr("&Mark"));
    mMark->addAction(appIcon("select"), FscText::tr("&Select Files\xE2\x80\xA6\tCtrl++"), [&]{ doSelectMask(true); });
    mMark->addAction(appIcon("unselect"), FscText::tr("&Unselect Files\xE2\x80\xA6\tCtrl+-"), [&]{ doSelectMask(false); });
    mMark->addAction(appIcon("selectall"), FscText::tr("Select &All\tCtrl+A"), [&]{ active->selectAll(); });
    mMark->addAction(FscText::tr("&Invert Selection\tCtrl+*"), [&]{ active->invertSelection(); });
    mMark->addAction(FscText::tr("&Clear Selection"), [&]{ active->clearSelection(); });

    auto * mFiles = mb->addMenu(FscText::tr("&Files"));
    editorTabs->commands(mFiles,&window);
    mFiles->addAction(FscText::tr("Search across files"),searchDocuments);
    mFiles->addAction(FscText::tr("Offline folders"),[&]{
      if (!secrets::unlocked()) {
        appMessage(&window,FscText::tr("Offline folders"),FscText::tr("Unlock protected storage to cache listings."));return;
      }
      offlineList::Browser d(&window);d.submit=queueOffline;d.exec();
    });
    mFiles->addAction(FscText::tr("Queue offline transfer"),[&]{
      offline::Dialog d(&window);
      if (d.exec()==QDialog::Accepted && !queueOffline(d.job))
        appMessage(&window,d.windowTitle(),FscText::tr("Could not save pending transfers"));
    });
    auto *reopen=mFiles->addAction(FscText::tr("Reopen internal editors on startup"));
    reopen->setCheckable(true);
    reopen->setChecked(QSettings().value("editor/reopen",false).toBool());
    QObject::connect(reopen,&QAction::toggled,&window,[](bool on){
      QSettings().setValue("editor/reopen",on);
      if (!on) QSettings().remove("editor/windows");
    });
    auto *secure=mFiles->addAction(FscText::tr("Save encrypted editor drafts"));
    secure->setCheckable(true);
    secure->setChecked(drafts::enabled());
    QObject::connect(secure,&QAction::toggled,&window,[&](bool on){
      QSettings().setValue("editor/secureDrafts",on);
      if (on) {
        drafts::Key key;
        if (!key.unlock(true)) appMessage(&window,FscText::tr("Drafts"),
          FscText::tr("Draft not secured. Check protected storage and free space."));
        for (auto ed:editors) if (ed && ed->isModified() && ed->draftChanged) ed->draftChanged();
      }
    });
    mFiles->addAction(FscText::tr("Recover editor drafts"),recoverDrafts);
    auto *recent=mFiles->addMenu(FscText::tr("Recent files and folders"));
    recent->setObjectName("recentTargets");
    QObject::connect(recent,&QMenu::aboutToShow,recent,[&,recent]{
      recent->clear();
      auto *record=recent->addAction(FscText::tr("Record recent files and folders"));
      record->setCheckable(true);
      record->setChecked(recentTargets::enabled());
      QObject::connect(record,&QAction::toggled,record,[](bool on){QSettings().setValue("visited/record",on);});
      recent->addAction(FscText::tr("Clear history"),recentTargets::clear);
      recent->addSeparator();
      for (auto row:recentTargets::list()) {
        const auto fields=row.toStringList();
        if (fields.size()!=3) continue;
        const auto scope=fields[0],path=fields[1];
        const bool file=fields[2]=="file";
        QString endpoint=scope=="local"?FscText::tr("Local"):workspace::profileName(
            QString::fromUtf8(QByteArray::fromHex(scope.section('/',0,0).toLatin1())));
        if (endpoint.isEmpty()) endpoint=FscText::tr("Remote")+" #"+scope.right(8);
        auto label=(file?FscText::tr("File"):FscText::tr("Folder"))+" · "+endpoint+" · "+path;
        auto *entry=recent->addMenu(label.replace("&","&&"));
        entry->addAction(file?FscText::tr("Select file"):FscText::tr("Open directory"),[&,scope,path,file]{
          auto *pane=scope=="local"?(active->isRemote()?left:active):right;
          if (recentScope(pane)!=scope || !pane->isVisible()) return favoriteError();
          pane->onActivated();
          if (file) {
            if (!visitFile(pane,scope,path,true)) favoriteError();
          } else if (pane->navigate(path) && recentScope(pane)==scope) recentTargets::add(scope,path,false);
        });
        entry->addAction(FscText::tr("Remove from history"),[row]{recentTargets::forget(row);});
      }
    });
    mFiles->addAction(FscText::tr("File operations"),[&]{operations.show(&window,fileUndo,undoAction,history);});
    mFiles->addAction(undoAction);
    auto *allowVerification=mFiles->addAction(FscText::tr("Verify SFTP changes for undo"));
    allowVerification->setCheckable(true);
    QObject::connect(mFiles,&QMenu::aboutToShow,&window,[&,allowVerification]{
      allowVerification->setEnabled(right->isRemote() && visibleSession() && engine::exclusiveRenameSupported());
      allowVerification->setChecked(fileUndo.enabled(visibleSession()));
    });
    QObject::connect(allowVerification,&QAction::triggered,&window,[&,allowVerification](bool on){
      const auto id=visibleSession();
      if (on && QMessageBox::question(&window,FscText::tr("Undo file action"),
          FscText::tr("Read SFTP files after changes and before undo for this session? Up to 16 MiB per item. No file contents are saved."),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) on=false;
      if (id && visibleSession()==id) fileUndo.enable(id,on);
      allowVerification->setChecked(on);
    });
    QObject::connect(undoAction,&QAction::triggered,&window,[&]{
      if (busy()) return;
      fileUndo.preview(&window,serverTrash());
      left->refresh(); right->refresh();
    });
    mFiles->setObjectName("filesMenu");
    mFiles->addAction(FscText::tr("Protected directories…"),[&] {
      if (busy() || engine::insideEngine()) return;
      protectedPaths::manage(&window,active->isRemote(),active->path());
      left->refresh();
      right->refresh();
    });
    auto * mNew = mFiles->addMenu(appIcon("newfile"), FscText::tr("&New"));
    mNew->addAction(appIcon("newfile"), FscText::tr("&File\xE2\x80\xA6\tShift+F4"), doNewFile);
    fileTemplates::menu(mNew,&window,newFileFrom,[&]{return !active->isRemote() || engine::editorSftp();});
    mNew->addAction(appIcon("newdir"), FscText::tr("&Directory\xE2\x80\xA6\tF7"), doMkdir);
    mNew->addAction(appIcon("link"), FscText::tr("&Link\xE2\x80\xA6\tCtrl+Alt+F6"), doNewLink);
    mFiles->addSeparator();
    mFiles->addAction(FscText::tr("Create server archive…"),[&] {
      auto *pane=active;
      if (busy() || !pane->isRemote() || engine::credentialsLocked) return;
      const auto id=pane->spaceSession?pane->spaceSession:visibleSession();
      if (serverArchive::create(&window,id,pane->path(),pane->selectedItems())) pane->refresh();
    });
    mFiles->addAction(FscText::tr("Extract server archive…"),[&] {
      auto *pane=active;
      if (busy() || !pane->isRemote() || engine::credentialsLocked) return;
      const auto id=pane->spaceSession?pane->spaceSession:visibleSession();
      if (serverArchive::extract(&window,id,pane->path(),pane->selectedItems())) pane->refresh();
    });
    mFiles->addAction(FscText::tr("Browse server archive…"),[&] {
      auto *pane=active;
      if (busy() || !pane->isRemote() || engine::credentialsLocked) return;
      const auto id=pane->spaceSession?pane->spaceSession:visibleSession();
      serverArchive::browse(&window,id,pane->path(),pane->selectedItems());
    });
    mFiles->addAction(FscText::tr("Follow remote log…"),followLog);
    mFiles->addAction(FscText::tr("Preview"), doPreview);
    mFiles->addAction(previewDock->toggleViewAction());
    mFiles->addAction(appIcon("open"), FscText::tr("&Open\tF3"), doOpen);
    auto * once=mFiles->addMenu(FscText::tr("Open with…"));
    once->setObjectName("openWith");
    QObject::connect(mFiles,&QMenu::aboutToShow,&window,[&,once] {
      once->setEnabled(active->selectedItems().size()==1 && active->selectedFiles().size()==1);
    });
    QObject::connect(once,&QMenu::aboutToShow,&window,[&,once] { openWith(once); });
    mFiles->addAction(appIcon("edit"), FscText::tr("&Edit\tF4"), doEdit);
    mFiles->addSeparator();
    mFiles->addAction(appIcon("copy"), FscText::tr("&Copy (Upload / Download)\xE2\x80\xA6\tF5"), doCopy);
    mFiles->addAction(appIcon("copy"), FscText::tr("Copy to another server…"), serverCopy);
    mFiles->addAction(appIcon("move"), FscText::tr("Move to another server…"), serverMove);
    mFiles->addAction(appIcon("duplicate"), FscText::tr("D&uplicate\xE2\x80\xA6\tShift+F5"), [&]{ doCopyOrMoveWithin(false); });
    mFiles->addAction(appIcon("move"), FscText::tr("&Move\xE2\x80\xA6\tF6"), doMove);
    mFiles->addAction(appIcon("move"), FscText::tr("Move &To\xE2\x80\xA6\tShift+F6"), [&]{ doCopyOrMoveWithin(true); });
    mFiles->addAction(FscText::tr("File versions…"),[&]{
      if (busy()) return;
      auto *panel=active;
      gTransferRunning=true;
      versions::manage(&window,panel->isRemote());
      gTransferRunning=false;
      panel->refresh();
      dispatch();
    });
    mFiles->addAction(FscText::tr("Server trash…"), manageTrash);
    mFiles->addAction(appIcon("delete"), FscText::tr("&Delete\tF8"), doDelete);
#ifdef Q_OS_MACOS
    auto *permanent=mFiles->addAction(FscText::tr("Delete permanently…"),deletePermanently);
    QObject::connect(mFiles,&QMenu::aboutToShow,&window,[&,permanent]{ permanent->setVisible(!active->isRemote()); });
#endif
    mFiles->addAction(appIcon("rename"), FscText::tr("&Rename\tF2"), doRename);
    auto * editTarget=mFiles->addAction(FscText::tr("Edit link target…"),editLink);
    QObject::connect(mFiles,&QMenu::aboutToShow,&window,[&,editTarget] {
      editTarget->setEnabled(!gTransferRunning.load() && editableLink(active));
    });
    mFiles->addAction(appIcon("properties"), FscText::tr("&Properties\tF9"), doProps);
    mFiles->addSeparator();
    mFiles->addAction(FscText::tr("Copy Pat&h to Clipboard\tCtrl+Shift+C"), doCopyPath);
    mFiles->addAction(FscText::tr("Calculate checksum…"),[&]{ doChecksum(false); });
    bothPanels << mFiles->addAction(FscText::tr("Compare file contents (SHA-256)…"),[&]{ doChecksum(true); });
    bothPanels << mFiles->addAction(appIcon("compare"), FscText::tr("Compare F&iles\tCtrl+Shift+D"), [&]{ doCompareFiles(); });
    mFiles->addAction(FscText::tr("Analyze storage usage…"),[&] { analyzeStorage(active,active->path(),ScanMode::Analyze); });
    auto *browseAction=mFiles->addAction(FscText::tr("Calculate folder sizes while browsing"));
    browseAction->setCheckable(true);
    QObject::connect(mFiles,&QMenu::aboutToShow,&window,[&,browseAction] {
      const auto session=active->spaceSession?active->spaceSession:visibleSession();
      browseAction->setEnabled(!browseKey(active).isEmpty() &&
          (!active->isRemote() || bool(engine::storageProbe(session))));
      browseAction->setChecked(browseEnabled(active));
      browseAction->setText(active->isRemote()?FscText::tr("Calculate folder sizes for this connection while browsing"):
                                               FscText::tr("Calculate local folder sizes while browsing"));
    });
    QObject::connect(browseAction,&QAction::triggered,&window,[&](bool on){setBrowse(active,on);});
    mFiles->addAction(FscText::tr("Storage thresholds…"),[&] {
      if (!busy()) storage::settings(&window,storageTarget(active),active->path());
    });
    mFiles->addAction(FscText::tr("Storage history…"),[&] {
      if (!busy()) storage::timeline(&window,storageTarget(active),active->history->analysis,active->history->storageHistory);
    });
    mFiles->addAction(FscText::tr("Export storage analysis…"),[&] {
      if (!busy()) storage::exportDialog(&window,storageTarget(active),active->history->analysis);
    });
    mFiles->addAction(FscText::tr("Storage map…"),[&] { storageReport(active,storage::treeMap); });
    mFiles->addAction(FscText::tr("Largest folders…"),[&] { storageReport(active,storage::folderReport); });
    mFiles->addAction(FscText::tr("Usage by file type…"),[&] { fileReport(active,storage::typeReport); });
    mFiles->addAction(FscText::tr("Old files…"),[&] { fileReport(active,storage::ageReport); });
    mFiles->addAction(FscText::tr("Find duplicate files…"),[&] {
      auto *pane=active;
      fileReport(pane,[&](QWidget *parent,const storage::Scan &scan) {
        return storage::duplicates(parent,scan,pane->isRemote());
      });
    });
    mFiles->addAction(FscText::tr("Largest files…"),[&] { fileReport(active,storage::ranking); });
    mFiles->addAction(FscText::tr("Analyze again…"),[&] {
      const auto root=active->history->analysis.root;
      analyzeStorage(active,root.isEmpty()?active->path():root);
    });
    mFiles->addAction(FscText::tr("Hide analysis"),[&] { active->displayUsage(false); });
    mFiles->addAction(FscText::tr("Calculate Directory Si&zes\tShift+Alt+Enter"), doCalcSizes);

    auto * mCommands = mb->addMenu(FscText::tr("&Commands"));
    mCommands->addAction(searchAction);
    mCommands->addAction(FscText::tr("Upload Git changes"),uploadGit);
    mCommands->addAction(FscText::tr("Deployment profiles"),deploymentProfiles);
    mCommands->addAction(FscText::tr("Deploy to multiple servers"),[&] {
      if (busy() || engine::credentialsLocked || !running.isEmpty()) return;
      QList<deployment::multi::Connection> connections;
      for (const auto &tab:tabSessions) if (!tab.lost && tab.sessionId>0 && tab.endpoint.protocol==engine::Protocol::Sftp)
        connections.append({tab.siteId,transfer::endpointId(tab.endpoint),transfer::serverKey(tab.endpoint),tab.sessionId});
      deployment::multi::Dialog dialog(&window,connections,gLimits);
      dialog.exec();
      if (right->isRemote()) right->refresh();
    });
    mCommands->addAction(FscText::tr("Deployment history"),[&] {
      if (busy() || engine::credentialsLocked) return;
      deployment::history::Dialog dialog(&window);
      if (dialog.exec()!=QDialog::Accepted || busy()) return;
      QSettings db;
      db.beginGroup("deploymentHistory/"+dialog.chosen);
      auto i=tabBar->currentIndex();
      for (const auto &p:deployment::read()) if (p.id==db.value("profile").toString() &&
          i>=0 && i<int(tabSessions.size()) && !tabSessions[i].lost && visibleSession()==tabSessions[i].sessionId &&
          p.matches(tabSessions[i].siteId,transfer::endpointId(tabSessions[i].endpoint),visibleSession())) {
        auto id=db.value("backup").toString();
        if (deployment::backup::load(p,id).isEmpty()) break;
        auto plan=deployment::scan(p,visibleSession());
        deployment::Restore restore(&window,plan,id);
        restore.exec();
        if (right->isRemote()) right->refresh();
        return;
      }
      QMessageBox::warning(&window,dialog.windowTitle(),FscText::tr("Check the backup and open the matching writable session."));
    });
    mCommands->addSeparator();
    bothPanels << mCommands->addAction(appIcon("compare"), FscText::tr("&Compare Directories\tShift+F2"), doCompareDirs);
    mCommands->addAction(FscText::tr("Project workflows"),[&] {
      if (busy() || attempt) return;
      auto ctx=workflowContext();
      if (!ctx.current()) { appMessage(&window,FscText::tr("Project workflows"),FscText::tr("Connect with a saved profile first.")); return; }
      gTransferRunning=true;
      const auto release=qScopeGuard([&]{ gTransferRunning=false; dispatch(); });
      workflows::manage(&window,ctx);
    });
    mCommands->addAction(FscText::tr("Custom commands"),[&] {
      if (busy() || attempt || !active) return;
      const bool remote=active->isRemote();
      if (remote && !engine::sessionWriteAllowed()) {
        appMessage(&window,FscText::tr("Production"),FscText::tr("Production: write access locked"));
        return;
      }
      commands::Target target{active->path(),remote ? tabBar->tabText(curTab) : QString(),
        active->selectedItems(),remote ? engine::activeSessionId() : 0,remote};
      gTransferRunning=true;
      const auto release=qScopeGuard([&]{gTransferRunning=false; dispatch();});
      commands::manage(&window,target);
    });
    mCommands->addAction(FscText::tr("Event sounds"),[&] {sounds.settings(&window);});
    mCommands->addAction(FscText::tr("Synchronization notifications"),[&] { syncAlerts::configure(&window); });
    mCommands->addAction(FscText::tr("Notification rules"),[&]{webhooks::configureRules(&window);});
    mCommands->addAction(FscText::tr("Webhook settings"),[&]{webhooks::configure(&window);});
    mCommands->addAction(FscText::tr("Automated tasks"),[&] {
      automation::show(&window,[&](QString id) {
        if (busy() || attempt) return;
        const auto ctx=workflowContext();
        for (const auto &flow:workflows::read()) if (flow.id==id && flow.connection==ctx.connection && ctx.current()) {
          QStringList results;
          for (const auto &title:flow.titles) results<<title;
          gTransferRunning=true;
          const auto guard=qScopeGuard([&]{gTransferRunning=false; dispatch();});
          workflows::run(&window,ctx,flow,results);
          return;
        }
        appMessage(&window,FscText::tr("Project workflows"),workflows::missing());
      });
    });
    mCommands->addAction(FscText::tr("Synchronization log"),[&] { syncLog::show(&window); });
    mCommands->addAction(FscText::tr("Server maintenance"),[&]{
      if (busy() || attempt) return;
      const auto session=visibleSession();
      maintenance::Job seed;
      seed.site=transferSite();
      if (session && right->isRemote() && !workspace::profileName(seed.site).isEmpty()) {
        const auto &e=tabSessions[tabBar->currentIndex()].endpoint;
        seed.profile=workspace::profileName(seed.site)+" · "+QString::fromStdString(e.host);
        seed.endpoint=transfer::endpointId(e);
        seed.path=right->path();
      }
      maintenance::configure(&window,seed,[&]{return session && visibleSession()==session && !busy() &&
        !attempt && !engine::credentialsLocked && transferSite()==seed.site && !seed.profile.isEmpty();});
    });
    mCommands->addAction(FscText::tr("Synchronization schedules"),[&] {
      if (!busy() && !attempt) scheduled::configure(&window,scheduler);
    });
    bothPanels << mCommands->addAction(appIcon("sync"), FscText::tr("&Synchronize\xE2\x80\xA6\tCtrl+S"), doSync);
    bothPanels << mCommands->addAction(appIcon("upload"), FscText::tr("&Keep Remote Directory up to Date\xE2\x80\xA6\tCtrl+U"), doKeepUpToDate);
    actSync->setText(FscText::tr("Synchronize &Browsing")); actSync->setIconText(FscText::tr("Sync browsing"));
    mCommands->addAction(actSync);
    mCommands->addAction(FscText::tr("Compare server configurations"),[&]{
      if (busy() || attempt || engine::credentialsLocked) return;
      QList<serverResources::Source> sources;
      for (auto s:serverSources()) for (const auto &tab:tabSessions)
        if (tab.sessionId==s.id && tab.endpoint.protocol==engine::Protocol::Sftp) sources.append(s);
      serverConfig::show(&window,sources,visibleSession());
    });
    mCommands->addAction(appIcon("find"),FscText::tr("Search across servers"),openServerSearch);
    mCommands->addAction(appIcon("find"), FscText::tr("&Find Files\xE2\x80\xA6\tCtrl+Alt+F"), [&]{ doFind(QString()); });
    mCommands->addSeparator();
    mCommands->addAction(appIcon("terminal"),FscText::tr("Open terminal here"),terminalHere);
    mCommands->addAction(appIcon("terminal"),FscText::tr("Integrated SSH terminal"),integratedTerminal);
    mCommands->addAction(appIcon("terminal"), FscText::tr("Open &Terminal\tCtrl+T"), doOpenTerminal);

    auto * mTabs = mb->addMenu(FscText::tr("&Tabs"));
    mTabs->addAction(FscText::tr("New Window"),[&]{newWindow();},QKeySequence("Ctrl+Shift+N"));
    mTabs->addAction(appIcon("newtab"), FscText::tr("&New Tab\xE2\x80\xA6\tCtrl+N"), doConnect);
    mTabs->addAction(appIcon("folder"), FscText::tr("New &Local Tab"), addLocalTab);
    mTabs->addAction(reopen);
    mTabs->addAction(FscText::tr("Two remote folders…"), showPair);
    auto * workspaces = mTabs->addMenu(FscText::tr("Workspaces"));
    workspaces->addAction(FscText::tr("Save Workspace…"), saveWorkspace)->setObjectName("saveWorkspace");
    workspaces->addAction(FscText::tr("Load Workspace…"), [&] { chooseWorkspace(false); })->setObjectName("loadWorkspace");
    workspaces->addAction(FscText::tr("Delete Workspace…"), [&] { chooseWorkspace(true); })->setObjectName("deleteWorkspace");
    mTabs->addAction(appIcon("disconnect"), FscText::tr("&Close Tab (Disconnect)\tCtrl+Shift+W"), doDisconnect);
    mTabs->addAction(FscText::tr("Azure Blob Storage"),[&] {
      auto *browser=new azure::Browser(&window);
      browser->setAttribute(Qt::WA_DeleteOnClose);
      browser->show();
    });
    mTabs->addAction(FscText::tr("Nextcloud"),[&] {
      if (busy()) return;
      const auto session=visibleSession();
      const auto selected=right->selectedItems();
      const auto path=storage::child(right->path(),selected.size()==1?selected.first():QStringLiteral("_"));
      nextcloud::Dialog dialog(&window);
      if (!session || !right->isRemote() || !dialog.service.init(connOpts,path,[&]{
            auto site=productionSite();
            return session==visibleSession() && !busy() && (site.isEmpty() || production::permitted(site,session));
          })) {
        QMessageBox::information(&window,dialog.windowTitle(),
          FscText::tr("Open a direct HTTPS WebDAV connection under /remote.php/dav/files/USER/ first."));
        return;
      }
      if (selected.size()!=1) dialog.service.path.clear();
      dialog.reload();
      dialog.exec();
      if (session==visibleSession() && !busy()) right->refresh();
    });
    mTabs->addAction("Google Cloud Storage",[&] {
      auto *browser=new cloudPanel::Bucket(&window);
      browser->setAttribute(Qt::WA_DeleteOnClose);
      browser->show();
    });
    mTabs->addAction("Google Drive",[&] {
      auto *browser=new cloudPanel::Drive(&window);
      browser->setAttribute(Qt::WA_DeleteOnClose);
      browser->show();
    });
    mTabs->addAction("Dropbox",[&] {
      auto *browser=new cloudPanel::Dropbox(&window);
      browser->setAttribute(Qt::WA_DeleteOnClose);
      browser->show();
    });
    mTabs->addAction(FscText::tr("OneDrive"),[&] {
      auto *browser=new cloudDrive::Browser(&window);
      browser->setAttribute(Qt::WA_DeleteOnClose);
      browser->show();
    });
    mTabs->addAction(FscText::tr("NFS mounts"),[&] {
      auto *browser=new shares::Nfs(&window);
      browser->setAttribute(Qt::WA_DeleteOnClose);
      browser->show();
    });
    mTabs->addAction(FscText::tr("SMB shares"),[&] {
      auto *browser=new shares::Browser(&window);
      browser->setAttribute(Qt::WA_DeleteOnClose);
      browser->show();
    });
    auto * mSites = mTabs->addMenu(appIcon("login"), FscText::tr("&Sites"));
    QObject::connect(mSites, &QMenu::aboutToShow, [&, mSites]{
      mSites->clear();
      const QStringList names = savedSiteNames();
      for (const QString & n : names)
        mSites->addAction(appIcon("login"), n, [&, n]{ if (busy()) return; secrets::askAgain(); engine::ConnectOptions o; if (loadSite(n, o)) connectWith(o); });
      if (names.isEmpty()) mSites->addAction(FscText::tr("(no saved sites)"))->setEnabled(false);
      mSites->addSeparator();
      mSites->addAction(FscText::tr("Site &Manager\xE2\x80\xA6"), doConnect);
    });
    mTabs->addSeparator();
    mTabs->addAction(appIcon("info"),FscText::tr("Server dashboard"),openDashboard);
    mTabs->addAction(FscText::tr("Server alerts"),openAlerts);
    mTabs->addAction(appIcon("info"),FscText::tr("Compare servers"),openComparison);
    mTabs->addAction(appIcon("info"),FscText::tr("Compare storage"),openStorageComparison);
    mTabs->addAction(appIcon("info"),FscText::tr("Server processes"),openProcesses);
    mTabs->addAction(appIcon("info"),FscText::tr("System services"),openServices);
    mTabs->addAction(appIcon("info"),FscText::tr("My crontab"),openCron);
    mTabs->addAction(appIcon("info"),FscText::tr("Server file systems"),openMounts);
    mTabs->addAction(appIcon("info"),FscText::tr("Docker containers"),openContainers);
    auto *installPublic=mTabs->addAction(FscText::tr("Install public key"),[&] {
      const int session=engine::activeSessionId();
      const auto path=QFileDialog::getOpenFileName(&window,FscText::tr("Install public key"),{},FscText::tr("Public keys (*.pub)"));
      if (path.isEmpty()) return;
      const auto message=installKey::install(&window,session,path);
      if (!message.isEmpty()) QMessageBox::information(&window,FscText::tr("Install public key"),message);
    });
    QObject::connect(mTabs,&QMenu::aboutToShow,&window,[installPublic] {
      installPublic->setEnabled(engine::commandAvailable(engine::activeSessionId()));
    });
    mTabs->addAction(appIcon("info"), FscText::tr("Server/Protocol &Information\tCtrl+I"), doSessionInfo);
    mTabs->addSeparator();
    auto * quitAction = mTabs->addAction(appIcon("quit"), FscText::tr("&Quit"), doQuit);
    quitAction->setMenuRole(QAction::QuitRole);
    quitAction->setShortcut(QKeySequence::Quit);
    shortcuts::bind("quit",FscText::tr("Quit"),quitAction);
    window.addAction(quitAction);

    auto * mOptions = mb->addMenu(FscText::tr("&Options"));
    auto *custom=mOptions->addMenu(FscText::tr("Customize toolbar…"));
    custom->addAction(FscText::tr("Main"),[&]{ mainTools->customize(); });
    custom->addAction(FscText::tr("Left navigation"),[&]{ left->navigation->customize(); });
    custom->addAction(FscText::tr("Right navigation"),[&]{ right->navigation->customize(); });
    auto *all=mOptions->addMenu(FscText::tr("Main toolbar commands"));
    QObject::connect(all,&QMenu::aboutToShow,&window,[&,all]{ mainTools->populate(all); });
    mOptions->addAction(actHidden);
    mOptions->addAction(toggleBookmarks);
    actTree->setText(FscText::tr("Directory &Tree in Both Panels\tCtrl+Alt+T"));
    mOptions->addAction(explorer);
    mOptions->addAction(otherSide);
    mOptions->addAction(actTree);
    mOptions->addSeparator();
    mOptions->addAction(FscText::tr("SSH host keys"),[&]{ hostkeys::show(&window); });
    mOptions->addAction(FscText::tr("Transfer history…"), [&]{ history.show(&window); });
    auto * queueAction = mOptions->addAction(appIcon("queue"), FscText::tr("Transfer &Queue"), [&]{ queueDock->setVisible(!queueDock->isVisible()); });
#ifdef Q_OS_MACOS
    if (!portable::active()) mOptions->addAction(FscText::tr("Start at login…"),[&] {macServices::loginDialog(&window);});
    auto * notificationSettings = mOptions->addAction(notices::text::menu(), [&] {
      QDialog dialog(&window);
      dialog.setWindowTitle(notices::text::title());
      auto * layout = new QVBoxLayout(&dialog);
      layout->addWidget(new QLabel(notices::text::background()));
      auto * success = new QCheckBox(notices::text::success());
      auto * errors = new QCheckBox(notices::text::failure());
      success->setChecked(notifySuccess);
      errors->setChecked(notifyError);
      layout->addWidget(success);
      layout->addWidget(errors);
      auto * info = new QLabel(notices::text::checking());
      info->setWordWrap(true);
      info->setMinimumWidth(350);
      layout->addWidget(info);
      auto * close = new QDialogButtonBox(QDialogButtonBox::Close);
      layout->addWidget(close);
      QObject::connect(close, &QDialogButtonBox::rejected, &dialog, &QDialog::accept);
      int revision = 0;
      auto refresh = [&](bool request) {
        auto version = ++revision;
        notices::permission(request, [label = QPointer<QLabel>(info), version, &revision](notices::Permission state) {
          if (!label || version != revision) return;
          using notices::Permission;
          switch (state) {
          case Permission::Undecided: label->setText(notices::text::undecided()); break;
          case Permission::Denied: label->setText(notices::text::denied()); break;
          case Permission::Quiet: label->setText(notices::text::quiet()); break;
          case Permission::Allowed: label->setText(notices::text::allowed()); break;
          case Permission::Unavailable: label->setText(notices::text::unavailable()); break;
          }
        });
      };
      refresh(false);
      QObject::connect(success, &QCheckBox::toggled, &dialog, [&](bool on) {
        QSettings().setValue("notifications/success", notifySuccess = on);
        refresh(on);
      });
      QObject::connect(errors, &QCheckBox::toggled, &dialog, [&](bool on) {
        QSettings().setValue("notifications/error", notifyError = on);
        refresh(on);
      });
      dialog.exec();
    });
    notificationSettings->setObjectName("notificationSettings");
    // Qt maps physical Control to Meta and Command to Ctrl on macOS.
    queueAction->setShortcut(Qt::META | Qt::Key_Q);
#else
    queueAction->setShortcut(Qt::CTRL | Qt::SHIFT | Qt::Key_Q);
    tbQueue->setToolTip(FscText::tr("Transfer queue (Ctrl+Shift+Q)"));
#endif
    queueAction->setAutoRepeat(false);
    shortcuts::bind("queue",FscText::tr("Transfer queue"),queueAction);
    window.addAction(queueAction);
    mOptions->addAction(appIcon("log"), FscText::tr("Session &Log\tCtrl+L"), [&]{ logDock->setVisible(!logDock->isVisible()); });
    mOptions->addAction(FscText::tr("Session logging"),[&] {
      sessionLogs::configure(&window);
      if (!sessionLogs::writer().level()) logView->clear();
    });
    mOptions->addAction(FscText::tr("Diagnostic package"),[&]{diagnostics::show(&window);});
    mOptions->addAction(FscText::tr("Open &Diagnostics Log File"), [&]{
      const QString p = sessionLogs::writer().path();
      window.statusBar()->showMessage(FscText::tr("Diagnostics log: ") + p);
#ifdef Q_OS_MACOS
      QProcess::startDetached("open", { "-R", p });   // reveal in Finder
#else
      QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(p).absolutePath()));
#endif
    });
    mOptions->addSeparator();
    mOptions->addAction(appIcon("transfer"), FscText::tr("&Transfer Settings\xE2\x80\xA6"), [&]{ editTransferSettings(&window); showXferCaption(); });
    mOptions->addAction(FscText::tr("Export preferences…"),[&]{ preferencefile::exportFile(&window); });
    mOptions->addAction(FscText::tr("Import preferences…"),[&]{ preferencefile::importFile(&window); });
    actPrefs = mOptions->addAction(appIcon("settings"), FscText::tr("&Preferences\xE2\x80\xA6"), showPreferences);

    sideMenu(FscText::tr("&Remote"), right);

    auto * mHelp = mb->addMenu(FscText::tr("&Help"));
    mHelp->addAction(FscText::tr("User guide"),[&]{handbook::show(&window);});
    mHelp->addAction(FscText::tr("&Support FreeSCP (free, open source, no telemetry)\xE2\x80\xA6"), [&]{ showWelcome(false); });
    mHelp->addAction(FscText::tr("Check for &Updates\xE2\x80\xA6"), [&]{ updates::check(&window, true); });
    mHelp->addAction(FscText::tr("Crash reports"),[&]{crashes::show(&window,crashCapture);});
    mHelp->addAction(FscText::tr("&About FreeSCP"), showAbout);
  }

  // The panels' own toolbar buttons.
  auto panelCommand = [&](const QString & c) {
    if (c == "transfer") doCopy();
    else if (c == "edit") doEdit();
    else if (c == "delete") doDelete();
    else if (c == "props") doProps();
    else if (c == "newfile") doNewFile();
    else if (c == "newdir") doMkdir();
    else if (c == "newlink") doNewLink();
    else if (c == "selectmask") doSelectMask(true);
    else if (c == "unselectmask") doSelectMask(false);
    else if (c == "find") doFind(QString());
    else if (c == "filter") doFilter();
    else if (c == "opendir") doOpenDir();
  };
  left->onCommand = panelCommand; right->onCommand = panelCommand;

  //--- function-key bar buttons ------------------------------------------
  auto addFKey = [&](const QString & icon, const QString & text, const std::function<void()> & fn) {
    auto * b = new QToolButton;                      // flat, like WinSCP's bottom toolbar
    b->setText(text); b->setIcon(appIcon(icon)); b->setIconSize(iconsizes::tools());
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); b->setAutoRaise(true);
    b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    b->setFocusPolicy(Qt::TabFocus);
    QObject::connect(b, &QToolButton::clicked, fn);
    fkeys->add(b);
    return b;
  };
  addFKey("rename", FscText::tr("F2 Rename"), doRename);
  addFKey("edit", FscText::tr("F4 Edit"), doEdit);
  addFKey("copy", FscText::tr("F5 Copy"), doCopy);
  addFKey("move", FscText::tr("F6 Move"), doMove);
  addFKey("newdir", FscText::tr("F7 Create Directory"), doMkdir);
  addFKey("delete", FscText::tr("F8 Delete"), doDelete);
  addFKey("properties", FscText::tr("F9 Properties"), doProps);
  addFKey("quit", FscText::tr("F10 Quit"), doQuit);
  fkeys->refresh();

#ifdef Q_OS_MACOS
  struct FinderSelection { macServices::Action action; QStringList paths; std::shared_ptr<QTemporaryDir> stage; };
  QList<FinderSelection> incomingSelections;
  bool externalLaunch=!incomingLinks.requests.isEmpty() || !incomingLinks.shares.isEmpty();
  bool handlingRequest=false;
  QTimer serviceTimer;
  incomingLinks.notify=[&]{
    externalLaunch=true;
    serviceTimer.start(250);
  };
  if (externalLaunch) serviceTimer.start(250);
  if (!portable::active()) macServices::install(&window,[&](macServices::Action action,QStringList paths) {
    externalLaunch=true;
    incomingSelections.append(FinderSelection{action,paths,{}});
    serviceTimer.start(250);
  });
#endif
  auto confirmUpload=[&](const QStringList &paths,std::shared_ptr<QTemporaryDir> stage) -> bool {
    const auto before=nextJob;
    if (!right->isRemote() || !engine::remoteConnected()) doConnect();
    if (!right->isRemote() || !engine::remoteConnected() || curTab<0) return false;
    const auto session=visibleSession();
    auto destination=right->path();
    const auto chosen=finderUpload::confirm(&window,paths,tabSessions[curTab].standardTitle,destination);
    if (engine::credentialsLocked || chosen.isEmpty() || busy() || session!=visibleSession()) return false;
    std::string error;
    QSet<QString> existing;
    for (const auto &e:engine::listRemoteDir(s8(destination),&error,true))
      existing.insert(destinationNames::key(u8(e.name)));
    if (!error.empty()) {
      appMessage(&window,finderUpload::uploadTitle(),FscText::tr("Cannot list the target directory."));
      return false;
    }
    QStringList ready,skipped;
    for (const auto &path:chosen) {
      const auto key=destinationNames::key(QFileInfo(path).fileName());
      if (existing.contains(key) || existing.contains(key+".filepart") || !finderUpload::readable(path))
        skipped.append(path);
      else ready.append(path);
    }
    if (!skipped.isEmpty()) {
      QMessageBox warning(QMessageBox::Warning,finderUpload::uploadTitle(),
        FscText::tr("Skipped because the target exists or the source is unavailable:\n%1").arg(skipped.join('\n')),
        QMessageBox::Ok|QMessageBox::Cancel,&window);
      warning.setTextFormat(Qt::PlainText);
      if (warning.exec()!=QMessageBox::Ok) return false;
    }
    if (ready.isEmpty() || engine::credentialsLocked || busy() || session!=visibleSession() || !engine::remoteConnected()) return false;
    auto settings=profileTransfers(transferSite());
    settings.fileNameCase=0;
    settings.namePolicy=0;
    settings.targetName.clear();
    submit(ready,destination,false,true,false,false,0,&settings,{},nullptr,{},nullptr,-1,true,stage);
    return nextJob>before;
  };
#ifdef Q_OS_LINUX
  QTimer desktopTimer;
  desktopTimer.setInterval(150);
  inbox.wake=[&] { externalLaunch=true; desktopTimer.start(); };
  if (externalLaunch) desktopTimer.start();
  QObject::connect(&desktopTimer,&QTimer::timeout,&window,[&] {
    if (busy() || attempt || tabSwitching || engine::insideEngine() || QApplication::activeModalWidget()) return;
    desktopTimer.stop();
    const auto paths=inbox.pending.takeFirst();
    auto resume=qScopeGuard([&]{if (!inbox.pending.isEmpty()) desktopTimer.start();});
    if (window.isMinimized()) window.showNormal();
    window.show();
    window.raise();
    window.activateWindow();
    auto denied=[&] {
      window.statusBar()->showMessage(FscText::tr("Cannot open the selection. Check access permissions."),15000);
    };
    if (paths.size()==1 && QFileInfo(paths.first()).isDir()) {
      const auto folder=paths.first();
      if (access(QFile::encodeName(folder).constData(),R_OK|X_OK) || !left->navigate(folder)) {
        denied();
        return;
      }
      showSide(left);
      left->view()->setFocus();
      left->onActivated();
      return;
    }
    for (const auto &path:paths) {
      const QFileInfo info(path);
      if (!info.exists() || info.isSymLink() || (!info.isDir() && !info.isFile()) || !info.isReadable()) {
        denied();
        return;
      }
    }
    if (!right->isRemote() || !engine::remoteConnected()) {
      QMessageBox preview(QMessageBox::Question,finderUpload::uploadTitle(),
        FscText::tr("Choose a connection to review the upload destination?")+"\n\n"+paths.join('\n'),
        QMessageBox::Ok|QMessageBox::Cancel,&window);
      preview.setTextFormat(Qt::PlainText);
      preview.setDefaultButton(QMessageBox::Cancel);
      if (preview.exec()!=QMessageBox::Ok) return;
    }
    confirmUpload(paths,{});
  });
#endif
#ifdef Q_OS_MACOS
#include "shortcuts/dispatch.h"
  QObject::connect(&serviceTimer,&QTimer::timeout,&window,[&] {
    if (handlingRequest) return;
    while (!incomingLinks.shares.isEmpty()) {
      auto stage=std::make_shared<QTemporaryDir>(QDir::tempPath()+"/freescp-share-XXXXXX");
      auto files=finderUpload::importShare(incomingLinks.shares.takeFirst(),*stage);
      if (!files.isEmpty()) incomingSelections.append(FinderSelection{macServices::Action::Upload,files,stage});
    }
    if (incomingSelections.isEmpty() && incomingLinks.requests.isEmpty()) { serviceTimer.stop(); return; }
    if (gTransferRunning.load() || engine::insideEngine() || attempt ||
        tabSwitching || QApplication::activeModalWidget()) return;
    serviceTimer.stop();
    handlingRequest=true;
    auto nextRequest=qScopeGuard([&]{
      handlingRequest=false;
      if (!incomingSelections.isEmpty() || !incomingLinks.requests.isEmpty() || !incomingLinks.shares.isEmpty()) serviceTimer.start(250);
    });
    if (window.isMinimized()) window.showNormal();
    window.show();
    window.raise();
    window.activateWindow();
    if (!incomingLinks.requests.isEmpty()) {
      auto request=incomingLinks.requests.takeFirst();
      if (!request) {
        window.statusBar()->showMessage(FscText::tr("Unsupported or unsafe connection link."),12000);
        return;
      }
      if (!engine::credentialsLocked && connectionLinks::confirm(&window,*request) &&
          !engine::credentialsLocked && !busy()) connectWith(*request);
      return;
    }
    const auto selection=incomingSelections.takeFirst();
    const auto &paths=selection.paths;
    if (selection.action==macServices::Action::OpenFolder) {
      if (paths.size()!=1) {
        window.statusBar()->showMessage(FscText::tr("Select exactly one folder in Finder."),15000);
        return;
      }
      const auto &folder=paths.first();
      if (!QFileInfo(folder).isDir() || access(QFile::encodeName(folder).constData(),R_OK|X_OK) ||
          !left->navigate(folder)) {
        window.statusBar()->showMessage(FscText::tr("Cannot open this Finder folder. Check access permissions."),15000);
        return;
      }
      showSide(left);
      left->view()->setFocus();
      left->onActivated();
      return;
    }
    confirmUpload(paths,selection.stage);
  });
  auto createWindow=[&] {
    if(engine::credentialsLocked || QApplication::activeModalWidget()) return;
    newWindow();
  };
  // Sidebar opens the application before requesting its first window.
  // The startup window already satisfies that first request.
  QElapsedTimer sidebarStartup;
  sidebarStartup.start();
  bool sidebarCold=false;
  auto sidebarWindow=[&] {
    if(!sidebarCold && sidebarStartup.elapsed()<1500 && companions.isEmpty()){
      sidebarCold=true;
      if(window.isMinimized()) window.showNormal();
      window.raise();window.activateWindow();
      return;
    }
    createWindow();
  };
  macServices::watchSidebar(&window,sidebarWindow);
  menuBarStatus.setup(window,appIcon("queue"),doConnect,createWindow,[&](const QString &id) {
    if (busy() || engine::credentialsLocked) return;
    const auto name=workspace::profileName(id);
    if (name.isEmpty()) return;
    secrets::askAgain();
    engine::ConnectOptions o;
    if (loadSite(name,o) && u8(o.siteId)==id) connectWith(o);
  },[&](const QString &name) {
    if (busy() || engine::credentialsLocked || !workspace::names().contains(name)) return;
    const auto layout=workspace::decode(QSettings().value("workspaces/"+name).toByteArray());
    if (!layout.isEmpty()) restoreLayout(layout);
  },[&]{queueDock->show();queueDock->raise();},pauseAll,resumeAll,showPreferences,doQuit);
  showTotals();
#endif
  //--- toolbar / shortcuts ------------------------------------------------
  QObject::connect(tbSyncDirs, &QAction::triggered, doSync);
  QObject::connect(tbCompare, &QAction::triggered, doCompareDirs);
  QObject::connect(tbTerminal, &QAction::triggered, doOpenTerminal);
  QObject::connect(tbXfer, &QAction::triggered, [&]{ editTransferSettings(&window); showXferCaption(); });
  QObject::connect(tbPrefs, &QAction::triggered, showPreferences);
  QObject::connect(tbQueue, &QAction::toggled, [&](bool v){ queueDock->setVisible(v); });
  QObject::connect(tbLog,   &QAction::toggled, [&](bool v){ logDock->setVisible(v); });
  QObject::connect(queueDock, &QDockWidget::visibilityChanged, [tbQueue](bool v){ tbQueue->setChecked(v); });
  QObject::connect(logDock,   &QDockWidget::visibilityChanged, [tbLog](bool v){ tbLog->setChecked(v); });
  QObject::connect(actDisconnect, &QAction::triggered, doDisconnect);

  auto shortcut = [&](QString id,QString name,QKeySequence k, const std::function<void()> & fn) {
    auto * a = new QAction(&window); a->setShortcut(k);
    if (id=="main-back" || id=="main-forward") {
      const bool forward=id=="main-forward";
      QList<QKeySequence> defaults{k,QKeySequence(forward?Qt::Key_Forward:Qt::Key_Back)};
#ifdef Q_OS_MACOS
      defaults.append(QKeySequence(Qt::CTRL | (forward?Qt::Key_BracketRight:Qt::Key_BracketLeft)));
#endif
      a->setShortcuts(defaults);
    }
    shortcuts::bind(id,name,a);
    if (id=="main-compare-files" || id=="main-compare-directories" || id=="main-synchronize" ||
        id=="main-directory-tree" || id=="main-keep-up-to-date") bothPanels<<a;
    QObject::connect(a, &QAction::triggered, fn); window.addAction(a);
  };
  shortcut("main-rename",FscText::tr("Rename"),Qt::Key_F2, doRename);
  shortcut("main-open",FscText::tr("Open"),Qt::Key_F3, doOpen);
  shortcut("main-edit",FscText::tr("Edit"),Qt::Key_F4, doEdit);
  shortcut("main-copy",FscText::tr("Copy"),Qt::Key_F5, doCopy);
  left->onFileOpen = doOpen; right->onFileOpen = doOpen;
  shortcut("main-move",FscText::tr("Move"),Qt::Key_F6, doMove);
  shortcut("main-create-directory",FscText::tr("Create directory"),Qt::Key_F7, doMkdir);
  shortcut("main-delete-files",FscText::tr("Delete files"),Qt::Key_F8, doDelete);
  shortcut("main-delete-selection",FscText::tr("Delete selection"),QKeySequence::Delete, doDelete);
  shortcut("main-properties",FscText::tr("Properties"),Qt::Key_F9, doProps);
  shortcut("main-quit-via-function-key",FscText::tr("Quit via function key"),Qt::Key_F10, doQuit);
  // toggle the session log
  { auto * a = new QAction(&window); a->setShortcut(Qt::CTRL | Qt::Key_L);
    QObject::connect(a, &QAction::triggered, [&]{ logDock->setVisible(!logDock->isVisible()); });
    shortcuts::bind("sessionLog",FscText::tr("Session log"),a);
    window.addAction(a); }
  // WinSCP keyboard set. Qt::CTRL auto-maps to Command on macOS and Ctrl on Linux/Windows, so these
  // are faithful on Linux and native on mac with no per-OS code. F-keys are identical everywhere.
  shortcut("main-refresh",FscText::tr("Refresh"),Qt::CTRL | Qt::Key_R, [&]{ active->refresh(); });               // refresh
  if (!QKeySequence(QKeySequence::Refresh).isEmpty() && QKeySequence(QKeySequence::Refresh)!=QKeySequence(Qt::CTRL|Qt::Key_R) && QKeySequence(QKeySequence::Refresh)!=QKeySequence(Qt::Key_F5))
    shortcut("main-refresh-alternative",FscText::tr("Refresh alternative"),QKeySequence::Refresh, [&]{ active->refresh(); });
  shortcut("main-back",FscText::tr("Back"),Qt::ALT | Qt::Key_Left,  [&]{ active->goBack(); });             // history back
  shortcut("main-forward",FscText::tr("Forward"),Qt::ALT | Qt::Key_Right, [&]{ active->goForward(); });          // history forward
  shortcut("main-parent-folder",FscText::tr("Parent folder"),Qt::ALT | Qt::Key_Up,    [&]{ active->goUp(); });               // parent dir
  shortcut("main-new-session",FscText::tr("New session"),Qt::CTRL | Qt::Key_N, [&]{ doConnect(); });                     // new session
  shortcut("main-terminal",FscText::tr("Terminal"),Qt::CTRL | Qt::Key_T, doOpenTerminal);                          // open ssh terminal
  shortcut("main-new-file",FscText::tr("New file"),Qt::SHIFT | Qt::Key_F4, doNewFile);                             // new empty file
  shortcut("main-select-by-mask",FscText::tr("Select by mask"),Qt::CTRL | Qt::Key_Plus,  [&]{ doSelectMask(true); });          // select by mask
  shortcut("main-select-by-mask-alternative",FscText::tr("Select by mask alternative"),Qt::CTRL | Qt::Key_Equal, [&]{ doSelectMask(true); });          // (same key without shift)
  shortcut("main-unselect-by-mask",FscText::tr("Unselect by mask"),Qt::CTRL | Qt::Key_Minus, [&]{ doSelectMask(false); });         // unselect by mask
  shortcut("main-copy-path",FscText::tr("Copy path"),Qt::CTRL | Qt::SHIFT | Qt::Key_C, doCopyPath);                  // copy path/URL
  shortcut("main-toggle-selection",FscText::tr("Toggle selection"),Qt::Key_Insert, [&]{ active->toggleSelectAndAdvance(); });      // Norton select + advance
  shortcut("main-about",FscText::tr("About"),Qt::Key_F1, showAbout);
  shortcut("main-find-files",FscText::tr("Find files"),Qt::CTRL | Qt::ALT | Qt::Key_F, [&]{ doFind(QString()); });        // find files
  shortcut("main-compare-directories",FscText::tr("Compare directories"),Qt::SHIFT | Qt::Key_F2, doCompareDirs);                           // compare directories
  shortcut("main-compare-files",FscText::tr("Compare files"),Qt::CTRL | Qt::SHIFT | Qt::Key_D, [&]{ doCompareFiles(); });       // compare files (diff)
  shortcut("main-calculate-sizes",FscText::tr("Calculate sizes"),Qt::SHIFT | Qt::ALT | Qt::Key_Return, doCalcSizes);               // calculate directory sizes
  shortcut("main-calculate-sizes-keypad",FscText::tr("Calculate sizes keypad"),Qt::SHIFT | Qt::ALT | Qt::Key_Enter, doCalcSizes);
  shortcut("main-synchronize",FscText::tr("Synchronize"),Qt::CTRL | Qt::Key_S, doSync);                                    // synchronize
  shortcut("main-bookmark",FscText::tr("Bookmark"),Qt::CTRL | Qt::Key_B, addBookmark);                               // bookmark the current directory
  shortcut("main-keep-up-to-date",FscText::tr("Keep up to date"),Qt::CTRL | Qt::Key_U, doKeepUpToDate);                            // keep remote directory up to date
  shortcut("main-open-directory",FscText::tr("Open directory"),Qt::CTRL | Qt::Key_O, doOpenDir);                                 // open directory / bookmark
  shortcut("main-duplicate",FscText::tr("Duplicate"),Qt::SHIFT | Qt::Key_F5, [&]{ doCopyOrMoveWithin(false); });       // duplicate
  shortcut("main-move-within-directory",FscText::tr("Move within directory"),Qt::SHIFT | Qt::Key_F6, [&]{ doCopyOrMoveWithin(true); });        // move to
  shortcut("main-new-link",FscText::tr("New link"),Qt::CTRL | Qt::ALT | Qt::Key_F6, doNewLink);                      // new link
  shortcut("main-root-directory",FscText::tr("Root directory"),Qt::CTRL | Qt::Key_Backslash, [&]{ active->navigate("/"); });     // root directory
#ifndef Q_OS_MACOS      // Cmd+H hides the application there
  shortcut("main-home-directory",FscText::tr("Home directory"),Qt::CTRL | Qt::Key_H, [&]{ if (active->onHome) active->onHome(); });   // home directory
#endif
  shortcut("main-filter",FscText::tr("Filter"),Qt::CTRL | Qt::ALT | Qt::Key_I, doFilter);                        // filter
  shortcut("main-invert-selection",FscText::tr("Invert selection"),Qt::CTRL | Qt::Key_Asterisk, [&]{ active->invertSelection(); });  // invert selection
  shortcut("main-session-information",FscText::tr("Session information"),Qt::CTRL | Qt::Key_I, doSessionInfo);                             // server/protocol information
  shortcut("main-close-tab",FscText::tr("Close tab"),Qt::CTRL | Qt::SHIFT | Qt::Key_W, doDisconnect);                  // close tab
  shortcut("main-directory-tree",FscText::tr("Directory tree"),Qt::CTRL | Qt::ALT | Qt::Key_T, [&]{ actTree->toggle(); });       // directory tree

  shortcuts::bind("hidden",FscText::tr("Show hidden files"),actHidden);
  quicksearch::bind(searchAction);
  window.addAction(searchAction);
  QObject::connect(searchAction,&QAction::triggered,&window,[&]{
    auto locked=[] {return engine::credentialsLocked || QSettings().value("security/locked").toBool();};
    if (locked() || busy() || QApplication::activeModalWidget()) return;
    const QPointer<QWidget> focus=window.focusWidget();
    const auto pane=active;
    const auto session=visibleSession();
    const auto path=pane->path();
    const auto selection=pane->selectedItems();
    QList<quicksearch::Hit> sites;
    if (secrets::unlocked()) {
      QSettings db;
      for (const auto &name:savedSiteNames()) {
        const auto folder=db.value("sites/"+name+"/folder").toString();
        sites.append({quicksearch::Site,name,folder.isEmpty()?name:folder+" / "+name,{}});
      }
    }
    quicksearch::Dialog dialog(&window,sites);
    const auto result=dialog.exec();
    if (focus && focus->isVisible() && focus->isEnabled()) focus->setFocus(Qt::OtherFocusReason);
    const auto hit=dialog.chosen;
    if (result!=QDialog::Accepted || locked() || busy() || !quicksearch::available(hit)) return;
    if (hit.kind==quicksearch::Setting) return preferencesAt(hit.id);
    if (hit.kind==quicksearch::Site) {
      if (!secrets::unlocked() || !savedSiteNames().contains(hit.id)) return;
      engine::ConnectOptions options;
      secrets::askAgain();
      if (loadSite(hit.id,options) && !locked()) connectWith(options);
      return;
    }
    if (active==pane && session==visibleSession() && path==pane->path() && selection==pane->selectedItems())
      hit.action->trigger();
  });
  // Recheck defaults after later commands have registered their overrides.
  for (const auto &id:{"main-back","main-forward"})
    for (const auto &action:shortcuts::commands[id].actions) if (action) shortcuts::update(id,action);
  new shortcuts::Guard(&window);
#ifdef Q_OS_MACOS
  macServices::watchHistory(&window,[&](QPoint pos,bool forward) {
    if (QApplication::activeModalWidget() || QApplication::activePopupWidget()) return false;
    for (auto *pane:{left,right}) {
      auto *area=pane->view()->viewport();
      if (!area->isVisible() || !area->rect().contains(area->mapFrom(&window,pos))) continue;
      if (forward) pane->goForward(); else pane->goBack();
      return true;
    }
    return false;
  },[&](bool forward,int digit) {
    auto *focus=QApplication::focusWidget();
    if (!focus || focus->window()!=&window || shortcuts::editing(focus) ||
        QApplication::activeModalWidget() || QApplication::activePopupWidget()) return false;
    const auto id=forward?"main-forward":"main-back";
    const QKeySequence chord(Qt::CTRL | (forward?Qt::Key_BracketRight:Qt::Key_BracketLeft));
    if (!shortcuts::keys(id,shortcuts::saved).contains(chord)) return false;
    if (digit>0 && digit<=9) {
      const QKeySequence physical(Qt::CTRL | Qt::ALT | Qt::Key(Qt::Key_0+digit));
      for (auto it=shortcuts::commands.cbegin();it!=shortcuts::commands.cend();++it)
        if (it->scope<=shortcuts::Panel && shortcuts::keys(it.key(),shortcuts::saved).contains(physical)) return false;
    }
    if (forward) active->goForward(); else active->goBack();
    return true;
  });
#endif
  tbQueue->setProperty("keyCommand","queue");
  shortcuts::hints(&window);
  left->setActive(true);
  left->navigate(u8(engine::homeDir()));
  right->navigate(u8(engine::homeDir()));
  updateStatuses();
  refreshPanelRoles();      // two local panels: the transfer buttons say "Copy"

  // Closing the main window closes the editors first: each asks about unsaved changes, and a
  // "Cancel" there keeps the application open (they are children of this window and would
  // otherwise be destroyed with it, changes and all).
  struct CloseGuard : QObject
  {
    std::function<bool()> canClose;
    std::function<void()> shown;
    bool eventFilter(QObject *, QEvent * ev) override
    {
      if (ev->type()==QEvent::Show && shown) shown();
      if (ev->type() == QEvent::Close && canClose && !canClose()) { ev->ignore(); return true; }
      return false;
    }
  };
  auto * closeGuard = new CloseGuard; closeGuard->setParent(&window);
  auto closeEditors = [&] {
    QList<QPointer<EditorWindow>> open;
    for (int i=0;i<editorTabs->count();++i) open.append(editorTabs->page(i));
    for (auto ed:editors) if (ed && ed->isVisible() && !editorTabs->contains(ed)) open.append(ed);
    bool reopen=QSettings().value("editor/reopen",false).toBool();
    auto last=drafts::Session::last;
    QVariantList rows;
    for (const auto &e:open) {
      if (!e) continue;
      if (editorTabs->contains(e)) editorTabs->activate(e);
      else if (!e->isVisible()) continue;
      auto session=drafts::Session::find(e);
      if (!reopen || !session) {
        if (!e->close()) {if (e) e->raise();return false;}
        continue;
      }
      auto row=e->viewportState();
      row["active"]=e==last;
      auto r=session->data;
      auto digest=session->digest();
      if (!e->closeForSession()) {if (e) e->raise();return false;}
      if (QFile::exists(r.file())) row["draft"]=r.id;
      else {
        row["path"]=r.path;row["remote"]=r.remote;row["profile"]=r.profile;
        row["site"]=r.site;row["endpoint"]=r.endpoint;
        row["digest"]=e?session->digest():digest;
      }
      rows.append(row);
    }
    if (reopen) QSettings().setValue("editor/windows",rows);
    return true;
  };
#ifdef Q_OS_MACOS
  bool hiddenForWork=false;
  QObject::connect(&app,&QGuiApplication::applicationStateChanged,&window,[&](Qt::ApplicationState state) {
    if (state==Qt::ApplicationActive && hiddenForWork && !window.isVisible()) {
      if (resumeWindow) {
        resumeWindow->show();resumeWindow->raise();resumeWindow->activateWindow();
        resumeWindow.clear();hiddenForWork=false;return;
      }
      window.show();
      window.raise();
      window.activateWindow();
    }
  });
  closeGuard->shown=[&]{hiddenForWork=false;};
#endif
  bool confirmingExit = false, closingLastCompanion = false;
  bool safeUpdateExit=false;
  closeGuard->canClose = [&]() -> bool {
    if (!explicitQuit && !confirmingExit && !closingLastCompanion && !companions.isEmpty()) {
      if (editorTabs->owner()==&window) editorTabs->detach();
      window.hide();
      return false;
    }
#ifdef Q_OS_MACOS
    if (!explicitQuit && !confirmingExit && QSettings().value("menu/stayRunning",false).toBool()) {
      hiddenForWork=true;
      window.hide();
      return false;
    }
#endif
    if (confirmingExit || scheduling || engine::insideEngine()) return false;
    QScopedValueRollback<bool> guard(confirmingExit, true);
    if (!reviewWatches(&window)) return false;
    scheduleQuit(false);
    const auto ids = openJobs();
    safeUpdateExit=false;
    if (ids.isEmpty()) {
      safeUpdateExit=closeEditors() && openJobs().isEmpty();
      return safeUpdateExit;
    }
    int paused = 0, retrying = 0, activeCount = 0;
    for (auto id : ids) {
      const auto job = records.value(id);
      if (job.pause->pending() || parked.contains(id)) ++paused;
      else if (job.retryAt) ++retrying;
      else if (running.contains(id)) ++activeCount;
    }
    const auto before = failures;
    QMessageBox box(QMessageBox::Question, FscText::tr("Quit FreeSCP"),
        FscText::tr("Open transfers: %1").arg(ids.size()), QMessageBox::NoButton, &window);
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6,6,0)
    // Keep ownership in Qt when the window is hidden immediately after cancellation.
    box.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
    box.setInformativeText(FscText::tr("Active: %1 · Waiting: %2 · Paused: %3 · Retrying: %4")
        .arg(activeCount).arg(ids.size() - paused - retrying - activeCount).arg(paused).arg(retrying));
    auto * keep = box.addButton(FscText::tr("Keep working"), QMessageBox::RejectRole);
    auto * wait = box.addButton(FscText::tr("Quit when finished"), QMessageBox::ActionRole);
    auto * save = box.addButton(FscText::tr("Save for later and quit"), QMessageBox::AcceptRole);
    box.setDefaultButton(keep);
    box.setEscapeButton(keep);
    box.exec();
    if (box.clickedButton() == wait) {
      if (before == failures) {
        scheduleQuit(true);
        checkQuit.start(0);
      } else queueDock->show();
      return false;
    }
    if (box.clickedButton() != save || !closeEditors()) return false;
    if (openJobs().isEmpty()) return before == failures;
    auto verifySnapshot = [&] {
      for (auto id : openJobs()) if (records.value(id).editor) {
        QMessageBox::warning(&window, FscText::tr("Transfer queue"),
            FscText::tr("Finish editor uploads before saving the queue. FreeSCP will stay open."));
        return false;
      }
      for (auto id : openJobs()) if (records[id].relay.to || records[id].promised) {
        QMessageBox::warning(&window, FscText::tr("Transfer queue"),
            FscText::tr("Finish or cancel Finder and server copies before saving the queue."));
        return false;
      }
      if (persistQueue(true)) return true;
      QMessageBox::warning(&window, FscText::tr("Transfer queue"),
          FscText::tr("Could not verify the saved queue. FreeSCP will stay open. Check available space and write access, then try again."));
      return false;
    };
    if (!verifySnapshot()) return false;
    QScopedValueRollback<bool> saving(savingExit, true);
    queuePaused = true;
    for (auto id : running) {
      auto & job = records[id];
      if (!job.cancelled->exchange(true)) suspending.insert(id);
      job.pause->set(false);
    }
    if (!running.isEmpty()) {
      QProgressDialog progress(FscText::tr("Stopping transfers safely…"), {}, 0, 0, &window);
      progress.setCancelButton(nullptr);
      progress.setWindowModality(Qt::ApplicationModal);
      progress.show();
      QEventLoop loop;
      QTimer poll;
      QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (running.isEmpty()) loop.quit();
        else if (!progress.isVisible()) progress.show();
      });
      poll.start(50);
      loop.exec();
    }
    std::sort(pendingTransfers.begin(), pendingTransfers.end(),
              [&](quint64 a, quint64 b) { return rowOf(a) < rowOf(b); });
    for (auto id : pendingTransfers) {
      records[id].pause->set(true);
      if (!records[id].restored) queueStatus(rowOf(id), "paused");
    }
    refreshActions();
    queueDock->show();
    return verifySnapshot() && before == failures;
  };
  window.installEventFilter(closeGuard);
  lastCompanion=[&] {
    QScopedValueRollback<bool> lastGuard(closingLastCompanion,true);
    if (!closeGuard->canClose()) return false;
    lastClosingLayout.clear();
    lastClosingSkipped=addWindows(lastClosingLayout);
    return true;
  };
  QObject::connect(&app, &QApplication::aboutToQuit, [] { removePrivateTemp(); });

  const bool normalSession = qEnvironmentVariableIsEmpty("WINSCP_NO_AUTOLOGIN") &&
      qEnvironmentVariableIsEmpty("WINSCP_UITEST") && qEnvironmentVariableIsEmpty("WINSCP_SHOT") &&
      qEnvironmentVariableIsEmpty("WINSCP_DIALOG_SHOTS") && qEnvironmentVariableIsEmpty("WINSCP_WELCOME_SHOT") &&
      qEnvironmentVariableIsEmpty("WINSCP_AUTOCONNECT") && qEnvironmentVariableIsEmpty("WINSCP_AUTOCONNECT_SITE");
  QString queueDirectory;
  if (normalSession) offlineList::prune();
  if (normalSession) queueDirectory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
#ifdef FREESCP_SYNC_TEST
  queueDirectory = qEnvironmentVariable("SYNC_ROOT") + "/state";
#endif
  QList<transfer::Job> recovered;
  if (portable::active()) queueDirectory=portable::root+"/state";
  const auto queueError = store.load(queueDirectory, recovered);
  recovery::Session checkpoint;
  bool monitor=normalSession;
#ifdef FREESCP_SYNC_TEST
  monitor=qEnvironmentVariableIsSet("RECOVERY_FIXTURE");
#endif
  bool reviewing=false;
  QTimer checkpointTimer;
  auto saveCheckpoint=[&]{
    if (reviewing || replacingLayout || engine::credentialsLocked || engine::insideEngine()) return;
    workspace::Layout layout;
    for (int i=0;i<tabBar->count() && i<int(tabSessions.size());++i) {
      auto tab=describeTab(i);
      if (tab.local || !tab.profile.isEmpty()) layout.append(tab);
    }
    addWindows(layout);
    if (!checkpoint.save(layout)) window.statusBar()->showMessage(FscText::tr("Could not save workspace checkpoint."));
  };
  if (monitor && checkpoint.start(queueDirectory)) {
    reviewing=checkpoint.crashed;
    if (reviewing) {
#ifdef FREESCP_SYNC_TEST
      QTimer simulate;
      QObject::connect(&simulate,&QTimer::timeout,&window,[&] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        if (!d) return;
        if (auto *msg=qobject_cast<QMessageBox*>(d)) {msg->button(QMessageBox::Yes)->click();return;}
        if (d->objectName()!="recoveryPreview") return;
        auto *tree=d->findChild<QTreeWidget*>();
        auto phase=qEnvironmentVariable("RECOVERY_FIXTURE");
        if (phase=="interrupt") {QFile f(queueDirectory+"/prompt");f.open(QFile::WriteOnly);return;}
        if (phase=="empty") {d->reject();return;}
        for (int i=0;i<3;++i) {
          auto *group=tree->topLevelItem(i);
          for (int j=0;j<group->childCount();++j) if (!group->child(j)->isDisabled()) {
            group->child(j)->setCheckState(0,Qt::Checked);break;
          }
        }
        if (phase=="selected") for (int width:{540,850}) {
          d->resize(width,410);d->layout()->activate();
          d->grab().save(qEnvironmentVariable("DASH_SHOT")+"/review"+QString::number(width)+".png");
        }
        d->accept();
      });
      simulate.start(20);
#endif
      checkpoint.preview(&window,recovered);
#ifdef FREESCP_SYNC_TEST
      simulate.stop();
#endif
    }
    QObject::connect(&checkpointTimer,&QTimer::timeout,&window,saveCheckpoint);
    checkpointTimer.start(3000);

  }
  auto restoreCheckpoint=[&]{
    if (!reviewing) return;
    if (!engine::credentialsLocked && !checkpoint.tabs.isEmpty()) restoreLayout(checkpoint.tabs,nullptr,true);
    for (auto id:checkpoint.ids) {
      drafts::Record r;r.id=id;
      drafts::Key key;
      if (key.unlock(false) && r.read(key)) editFile(true,r);
      else window.statusBar()->showMessage(FscText::tr("Unlock protected storage to read drafts."));
    }
    reviewing=false;
    saveCheckpoint();
    recovery::Session::replace(checkpoint.marker,"running");
  };
  history.open(queueDirectory);
  operations.open(queueDirectory);
  moves.open(queueDirectory);
  if (moves.pending()) window.statusBar()->showMessage(FscText::tr("Pending server moves: %1. Select the same paths and confirm Move again to recheck both servers.").arg(moves.pending()));
  if (!queueError.isEmpty()) {
    queueUnavailable=true;
    auto * warning = new QMessageBox(QMessageBox::Warning, "Transfer queue", queueError, QMessageBox::Ok, &window);
    warning->setTextFormat(Qt::PlainText);
    warning->setAttribute(Qt::WA_DeleteOnClose);
    warning->open();
  }
  const auto restoredBatch = nextJob + 1;
  const bool timedQueue=std::any_of(recovered.cbegin(),recovered.cend(),[](const auto &job){
    return job.startAt && !job.scheduledHold && !job.pause->individual && transfer::timed::allowed(job);
  });
  for (auto & job : recovered) {
    job.id = ++nextJob;
    noticesByJob.add(restoredBatch, job.id);
    const bool armed=timedQueue && !job.scheduledHold && !job.pause->individual && transfer::timed::allowed(job);
    if (job.startAt && !transfer::timed::allowed(job)) transfer::timed::forget(job);
    if (job.deferred && !armed) job.pause->individual=true;
    job.pause->set(!armed);
    if (timedQueue && !armed) job.pause->individual=true;
    if (job.scheduledHold) schedulePaused=true;
    records.insert(job.id, job);
    pendingTransfers.append(job.id);
    const int r = queueAdd(job, job.size, job.folder);
    queueModel->item(r, 0)->setData(QVariant::fromValue(job.id));
    jobRows.insert(job.id, queueModel->index(r, 0));
    const QString state = job.interrupted ? "interrupted" : job.pause->individual ? "paused" : "waiting";
    if (job.startAt) queueCell(r,0,job.operation+" · "+transfer::timed::label(job));
    queueStatus(r,job.deferred?offlineStatus(job):QString("Restored · %1 · retries %2/3").arg(state).arg(job.retries));
    queueCell(r, 10, priorities.at(job.priority));
  }
  if (!recovered.isEmpty()) {
    queuePaused = !timedQueue;
    showTotals();
    refreshActions();
    queueDock->show();
  }
  if (reviewing && !queueUnavailable) saveQueue();
  QObject::connect(&app, &QApplication::aboutToQuit, saveQueue);
  QObject::connect(&app,&QApplication::aboutToQuit,&window,[&]{checkpointTimer.stop();checkpoint.clean();});
  // Persist window geometry + splitter on quit.
  QObject::connect(&app, &QApplication::aboutToQuit, [&]{
    for (int i=0;i<tabBar->count();++i) if (i!=curTab) rememberTab(i);
    if (curTab>=0 && curTab<tabBar->count()) rememberTab(curTab);
    QSettings s;
    if (engine::credentialsLocked) return;
    if (normalSession && workspace::restoreEnabled()) {
      workspace::Layout layout;
      int skipped = 0;
      for (int i = 0; i < tabBar->count(); ++i) {
        const auto t = describeTab(i);
        if (!t.local && t.profile.isEmpty()) { ++skipped; continue; }
        layout.append(t);
      }
      skipped+=addWindows(layout);
      if (!lastClosingLayout.isEmpty() && companions.isEmpty()) {
        layout+=lastClosingLayout;
        skipped+=lastClosingSkipped;
      }
      if (layout.isEmpty()) s.remove("lastSession/layout");
      else s.setValue("lastSession/layout", workspace::encode(layout));
      s.setValue("lastSession/skipped", skipped);
    }
    s.setValue("win/geometry", window.saveGeometry());
    s.setValue("win/logicalRect",window.normalGeometry());
    s.setValue("win/splitter", explorer->isChecked() ? commanderLayout : splitter->saveState());
  });

  engine::logLine("[ui] " + engine::banner());
  window.statusBar()->showMessage(FscText::tr("Ready"));
#ifdef Q_OS_MACOS
  const bool startMinimized=normalSession && !externalLaunch && QSettings().value("menu/startMinimized",false).toBool();
  if (startMinimized) window.showMinimized(); else
#endif
  window.show();
  explorer->setChecked(QSettings().value("win/explorer",false).toBool());
  if (!engine::credentialsLocked) secrets::startup(&window);   // passwords saved as typed -> into the keychain (macOS)


  // Dev affordances (scripted runs).
  auto optionsFromEnv = [&](engine::ConnectOptions & o) {
    QStringList p = qEnvironmentVariable("WINSCP_AUTOCONNECT").split(':');
    o.host = s8(p.value(0)); o.port = p.value(1).toInt(); o.user = s8(p.value(2)); o.password = s8(p.value(3));
    QString pr = p.value(4);
    o.protocol = pr=="scp"?engine::Protocol::Scp : pr=="dav"?engine::Protocol::WebDav
               : pr=="s3"?engine::Protocol::S3 : pr=="ftp"?engine::Protocol::Ftp : engine::Protocol::Sftp;
    o.keyFile = s8(p.value(5));
    QStringList t = qEnvironmentVariable("WINSCP_AC_TUNNEL").split(':', Qt::SkipEmptyParts);
    if (t.size() >= 3) { o.tunnel = true; o.tunnelHost = s8(t[0]); o.tunnelPort = t[1].toInt(); o.tunnelUser = s8(t[2]);
                         o.tunnelPassword = s8(t.value(3)); o.tunnelKeyFile = s8(t.value(4)); }
    QStringList x = qEnvironmentVariable("WINSCP_AC_PROXY").split(':', Qt::SkipEmptyParts);
    if (x.size() >= 3) { o.proxyMethod = x[0]=="socks4" ? 1 : x[0]=="socks5" ? 2 : 3; o.proxyHost = s8(x[1]); o.proxyPort = x[2].toInt();
                         o.proxyUser = s8(x.value(3)); o.proxyPassword = s8(x.value(4)); }
    if (!qEnvironmentVariableIsEmpty("WINSCP_AC_TLS")) { o.tls = true; o.ftpExplicitTls = qEnvironmentVariable("WINSCP_AC_TLS") != "implicit"; }
    if (qEnvironmentVariable("WINSCP_AC_PASSIVE") == "0") o.ftpPassive = false;
    if (qEnvironmentVariable("WINSCP_AC_CRLF") == "1") o.serverCrLf = true;
    if (!qEnvironmentVariableIsEmpty("WINSCP_AC_UTF8")) o.utf8Names = qEnvironmentVariable("WINSCP_AC_UTF8") == "on" ? 1 : 2;
    // WINSCP_AC_TIMEOUT=<s>, WINSCP_AC_PING=<type>:<interval> (SSH 0 off / 1 null packets / 2 dummy commands; FTP 0/1/2)
    if (!qEnvironmentVariableIsEmpty("WINSCP_AC_TIMEOUT")) o.timeout = qEnvironmentVariableIntValue("WINSCP_AC_TIMEOUT");
    if (!qEnvironmentVariableIsEmpty("WINSCP_AC_PING"))
    {
      const QStringList p = qEnvironmentVariable("WINSCP_AC_PING").split(':');
      o.pingType = o.ftpPingType = p.value(0).toInt();
      o.pingInterval = o.ftpPingInterval = p.value(1, "30").toInt();
    }
  };
  auto autoConnectFromEnv = [&] {
      // WINSCP_AUTOCONNECT=host:port:user:pass:proto[:keyfile]; optional WINSCP_AC_TUNNEL=host:port:user:pass[:keyfile]
      // and WINSCP_AC_PROXY=socks4|socks5|http:host:port[:user:pass]. WINSCP_AUTOCONNECT_SITE=<name>
      // connects with a saved site instead (exercises the Login dialog's stored settings).
      QString ac = qEnvironmentVariable("WINSCP_AUTOCONNECT");
      QString acSite = qEnvironmentVariable("WINSCP_AUTOCONNECT_SITE");
      if (!ac.isEmpty() || !acSite.isEmpty()) {
        engine::ConnectOptions o;
        bool have = true;
        if (!acSite.isEmpty()) {
          have = loadSite(acSite, o);
          o.forwardAgent=false;
          if (!have) { window.statusBar()->showMessage(FscText::tr("Connect failed: no saved site named ") + acSite);
                       fprintf(stderr, "[autoconnect] no saved site named %s\n", acSite.toUtf8().constData()); }
        } else optionsFromEnv(o);
        engine::ConnectResult r;
        if (have) r = connectShowing(o, false);
        if (have && r.ok) { sessionOpened(o, r);
          if (!qEnvironmentVariable("WINSCP_DEMO").isEmpty()) {   // marketing screenshot: generic dirs
            left->navigate("/tmp/freescp-demo");
            right->navigate("/config/demo");
          }
          // exercise the BACKGROUND transfer queue end-to-end (multi-file, on the worker thread)
          QString xf = qEnvironmentVariable("WINSCP_AUTOXFER");
          if (!xf.isEmpty()) {
            QDir().mkpath("/tmp/dlq"); left->navigate("/tmp/dlq");
            startTransfer(right, left, xf.split(','), false);
          }
        }
        else if (have)   // make a failed auto-connect visible in the render (verifies the error text the user would see)
        { window.statusBar()->showMessage(FscText::tr("Connect failed: %1").arg(QString::fromUtf8(r.error.c_str())));
          fprintf(stderr, "[autoconnect] failed: %s\n", r.error.c_str()); }
      }
  };

  // WINSCP_UITEST="cmd;cmd;..." drives the UI without a human, after the optional auto-connect.
  // Commands are registered in uiCmd by the features they exercise; the generic ones are below.
  // Arguments are separated by '|'. Each command runs to completion before the next starts.
#ifdef Q_OS_LINUX
#include "tests/desktopdriver.h"
#endif
#include "tests/guidecheck.h"
  uiCmd["about-test"]=[&](const QStringList &) {
    if (QApplication::platformName()!="offscreen") return;
    QTimer::singleShot(0,&window,[&]{
      auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
      auto *box=dlg->findChild<QDialogButtonBox*>();
      for (auto *button:box->buttons()) if (box->buttonRole(button)==QDialogButtonBox::ActionRole) button->click();
      for (auto *label:dlg->findChildren<QLabel*>()) qInfo().noquote()<<label->text();
      qInfo().noquote()<<"COPY"<<QApplication::clipboard()->text();
      dlg->accept();
    });
    showAbout();
  };
#ifdef Q_OS_MACOS
  // A self-contained acceptance run, only via the scripted UI with an isolated profile.
  uiCmd["notification-demo"] = [&](const QStringList & args) {
    if (qEnvironmentVariable("WINSCP_SETTINGS_ORG") != "FreeSCP-notification-test") return;
    const bool interactive = args.value(0) == "interactive";
    if (interactive) window.findChild<QAction *>("notificationSettings")->trigger();
    else notifySuccess = notifyError = false;
    QTemporaryDir dir;
    if (!dir.isValid() || !QDir(dir.path()).mkdir("out")) qFatal("Missing test folder");
    QStringList files;
    for (const auto * name : {"one", "two"}) {
      QFile file(dir.filePath(name));
      if (!file.open(QIODevice::WriteOnly) || file.write("test") != 4) qFatal("Missing test input");
      files.append(file.fileName());
    }
    for (int phase : {0, 1}) {
      if (interactive) {
        window.statusBar()->showMessage(phase ? notices::text::errorTest()
                                              : notices::text::successTest());
        uiCmd.at("wait")({"15000"});
      }
      submit(phase ? QStringList{dir.filePath("missing")} : files, dir.filePath("out"), false, false, false);
      uiCmd.at("waitidle")({});
      if (interactive) {
        queueDock->hide(); // Make the notification click observable.
        uiCmd.at("wait")({"25000"});
      }
    }
    if (interactive) return;
    if (queueModel->rowCount() != 3 || queueModel->item(0, 6)->text() != "done" ||
        queueModel->item(1, 6)->text() != "done" || !queueModel->item(2, 6)->text().startsWith("failed"))
      qFatal("Unexpected notification fixture results");
    qInfo("PASS notification fixture: two copies and one failed source");
  };
  uiCmd["notification-test"] = [&](const QStringList &) {
    if (!notices::checkRequest()) qFatal("Invalid native request");
    QEventLoop loop;
    bool available = false;
    notices::permission(false, [guard = QPointer<QEventLoop>(&loop), &available](notices::Permission state) {
      if (!guard) return;
      available = state != notices::Permission::Unavailable;
      guard->quit();
    });
    QTimer::singleShot(5000, &loop, &QEventLoop::quit);
    if (!available) loop.exec();
    if (!available) qFatal("Missing notification settings");
    queueDock->hide();
    revealQueue();
    if (!queueDock->isVisible()) qFatal("Queue not visible");
    qInfo("PASS macOS notification settings, native request and queue activation");
  };
#endif
  uiCmd["language-test"] = [&](const QStringList &) {
    const bool german=qEnvironmentVariable("FREESCP_LANGUAGE").startsWith("de");
    const bool translated = german || qEnvironmentVariable("FREESCP_LANGUAGE") == "test";
    auto * files = window.findChild<QMenu *>("filesMenu");
    const QString raw = "/Ready/Login/%1.txt";
    const auto error = FscText::tr("Connect failed: %1").arg(raw);
    bool ok = files && files->title() == (translated ? "&Dateien" : "&Files") &&
        newTabTool->toolTip() == (translated ? "Remote- oder lokalen Tab öffnen" : "Open a remote or local tab") &&
        window.statusBar()->currentMessage() == (translated ? "Bereit" : "Ready") &&
        error == (translated ? "Verbindung fehlgeschlagen – " : "Connect failed: ") + raw &&
        tbQueue->text() == (german ? "Warteschlange" : "Queue") && high->text() == (translated ? "Hoch" : "High") &&
        FscText::tr("Login (%n)", nullptr, 0) == (translated ? "Anmelden (0 Profile)" : "Login (0)") &&
        FscText::tr("Login (%n)", nullptr, 1) == (translated ? "Anmelden (1 Profil)" : "Login (1)") &&
        FscText::tr("Login (%n)", nullptr, 2) == (translated ? "Anmelden (2 Profile)" : "Login (2)");
#ifdef Q_OS_MACOS
    ok = ok && notices::text::complete() == (german ? "Übertragungen abgeschlossen" : "Transfers complete");
#endif
    bool login = false;
    QTimer probe;
    QObject::connect(&probe, &QTimer::timeout, [&] {
      auto * dialog = QApplication::activeModalWidget();
      if (!dialog) return;
      auto * button = dialog->findChild<QPushButton *>("loginAction");
      auto * search = dialog->findChild<QLineEdit *>("siteSearch");
      if (button && search) {
        search->setText(raw);
        login = button->text() == (translated ? "Anmelden" : "Login") && search->text() == raw;
      }
    });
    probe.start(25);
    showLoginDialog(&window);
    qInfo() << (ok && login ? "PASS catalog" : "FAIL catalog") << translated << ok << login;
  };
  uiCmd["wait"] = [&](const QStringList & a) { QEventLoop l; QTimer::singleShot(a.value(0).toInt(), &l, &QEventLoop::quit); l.exec(); };
  uiCmd["waitidle"] = [&](const QStringList &) {   // until the background transfer batch has finished
    QEventLoop l; QTimer tm; QObject::connect(&tm, &QTimer::timeout, [&]{ if (!gTransferRunning.load()) l.quit(); });
    tm.start(50); l.exec();
    QEventLoop l2; QTimer::singleShot(150, &l2, &QEventLoop::quit); l2.exec();   // let the queued completion handlers run
  };
  uiCmd["shot"] = [&](const QStringList & a) { window.grab().save(a.value(0)); };
  // endurance|<transfer ms>|<idle ms>|<stall ms>|<keep reconnecting ms> : Preferences > Endurance (not saved); without arguments: prints it
  uiCmd["endurance"] = [&](const QStringList & a) {
    if (a.isEmpty())
    {
      fprintf(stdout, "[endurance] transfer=%d idle=%d stall=%d keep=%d\n", gEndurance.reopenAuto, gReopenAutoIdleMs, gEndurance.reopenAutoStall, gReopenTimeoutMs);
      fflush(stdout); return;
    }
    gEndurance.reopenAuto = a.value(0).toInt(); gReopenAutoIdleMs = a.value(1).toInt();
    gEndurance.reopenAutoStall = a.value(2).toInt(); gReopenTimeoutMs = a.value(3).toInt();
    gEndurance.reopenTimeout = gReopenTimeoutMs; engine::setEndurance(gEndurance);
  };
  // editors : prints the editor list; editoradd : the Add Editor dialog (inserted at the top, as with
  // the first editor selected), saved
  uiCmd["editors"] = [&](const QStringList &) {
    for (const exteditor::Editor & e : gEditors)
      fprintf(stdout, "[editors] kind=%d command=<%s> mask=<%s>\n", e.kind, e.command.c_str(), e.mask.c_str());
    fflush(stdout);
  };
  uiCmd["editoradd"] = [&](const QStringList &) {
    exteditor::Editor e; e.kind = exteditor::External;
    if (editEditorDialog(&window, e, true)) { gEditors.insert(gEditors.begin(), e); saveEditors(gEditors); }
  };
  uiCmd["pumpcount"] = [&](const QStringList &) { fprintf(stdout, "[pump] %ld\n", engine::pumpCount()); fflush(stdout); };
  uiCmd["login"] = [&](const QStringList &) { doConnect(); };
  uiCmd["terminal"] = [&](const QStringList &) { doOpenTerminal(); };   // offscreen: writes the script, opens nothing
  // connect|host:port:user:pass:proto : open ANOTHER session (a new tab);  tab|<index> : switch;  closetab|<index>
  uiCmd["connect"] = [&](const QStringList & a) {
    QStringList p = a.value(0).split(':');
    engine::ConnectOptions o;
    o.host = s8(p.value(0)); o.port = p.value(1).toInt(); o.user = s8(p.value(2)); o.password = s8(p.value(3));
    QString pr = p.value(4);
    o.protocol = pr=="scp"?engine::Protocol::Scp : pr=="dav"?engine::Protocol::WebDav
               : pr=="s3"?engine::Protocol::S3 : pr=="ftp"?engine::Protocol::Ftp : engine::Protocol::Sftp;
    connectWith(o);
  };
  uiCmd["tab"] = [&](const QStringList & a) { tabBar->setCurrentIndex(a.value(0).toInt()); };
  uiCmd["closetab"] = [&](const QStringList & a) { closeTab(a.value(0).toInt()); };
  uiCmd["tabs"] = [&](const QStringList &) {
    QString lost;
    for (int i = 0; i < tabBar->count(); ++i) if (!tabBar->tabIcon(i).isNull()) lost += QString(lost.isEmpty() ? "%1" : ",%1").arg(i);
    fprintf(stdout, "[tabs] count=%d current=%d engine-active=%d lost=<%s>\n", tabBar->count(), tabBar->currentIndex(), engine::activeSession(), lost.toUtf8().constData()); fflush(stdout);
  };
  uiCmd["find"] = [&](const QStringList & a) {          // find|left|*.txt
    (a.value(0) == "right" ? right : left)->onActivated(); doFind(a.value(1, "*"));
  };
  uiCmd["dirsizes"] = [&](const QStringList & a) {
    auto *pane=a.value(0)=="right" ? right : left;
    pane->onActivated();
    doCalcSizes();
    while (pane->history->measurement) uiCmd.at("wait")({"20"});
  };
  uiCmd["comparedirs"] = [&](const QStringList & a) {   // comparedirs[|time|size]
    if (a.size() >= 1 && !a.value(0).isEmpty()) { gCompareByTime = a.contains("time"); gCompareBySize = a.contains("size"); }
    doCompareDirs();
  };
  uiCmd["comparefiles"] = [&](const QStringList & a) {  // comparefiles|left  (uses that panel's selection)
    (a.value(0) == "right" ? right : left)->onActivated();
    QString r = doCompareFiles();
    fprintf(stdout, "[compare] %s\n", r.toUtf8().constData()); fflush(stdout);
  };
  uiCmd["checkupdate"] = [&](const QStringList &) { updates::check(&window, true); };   // Help > Check for Updates
  uiCmd["prefs"] = [&](const QStringList &) { if (actPrefs) actPrefs->trigger(); };
  uiCmd["xfersettings"] = [&](const QStringList &) { editTransferSettings(&window); };   // the dialog (render / accept)
  uiCmd["printxfer"] = [&](const QStringList &) {
    fprintf(stdout, "[xfer] %s\n", transferSummary(engine::transferSettings()).toUtf8().constData()); fflush(stdout);
  };
  uiCmd["setxfer"] = [&](const QStringList & a) {   // setxfer|mode=text|speed=300|... (persisted, like the dialog)
    engine::TransferSettings x = engine::transferSettings();
    for (const QString & kv : a) {
      const QString k = kv.section('=', 0, 0), v = kv.section('=', 1);
      if (k == "mode") x.mode = v == "text" ? 1 : v == "auto" ? 2 : 0;
      else if (k == "textmask") x.textMask = s8(v);
      else if (k == "time") x.preserveTime = v != "0";
      else if (k == "rights") { x.setRights = !v.isEmpty(); if (!v.isEmpty()) x.rightsOctal = s8(v); }
      else if (k == "case") x.fileNameCase = v == "upper" ? 1 : v == "lower" ? 2 : 0;
      else if (k == "resume") x.resume = v == "on" ? 0 : v == "off" ? 2 : 1;
      else if (k == "threshold") x.resumeThresholdKB = v.toLongLong();
      else if (k == "speed") x.speedLimitKB = v.toInt();
      else if (k == "mask") x.fileMask = s8(QString(v).replace('^', '|'));
      else if (k == "newer") x.newerOnly = v != "0";
      else if (k == "hidden") x.excludeHidden = v == "exclude";
      else if (k == "defaults") x = engine::TransferSettings();
    }
    QString err;
    if (!validateTransferSettings(x, &err)) { fprintf(stderr, "[uitest] invalid transfer settings: %s\n", err.toUtf8().constData()); return; }
    applyTransferSettings(x);
  };
  // xfer|right|left : transfer the source panel's selection to the other panel (no dialog)
  uiCmd["xfer"] = [&](const QStringList & a) {
    FilePanel * from = (a.value(0) == "right" ? right : left), * to = (from == right ? left : right);
    startTransfer(from, to, from->selectedItems(), false);
  };
  uiCmd["copy"] = [&](const QStringList & a) { (a.value(0) == "right" ? right : left)->onActivated(); doCopy(); };   // F5 with its dialog
  // The Login dialog pre-filled from the WINSCP_AUTOCONNECT / WINSCP_AC_* variables; connects if accepted.
  uiCmd["loginpreset"] = [&](const QStringList &) {
    engine::ConnectOptions o; optionsFromEnv(o);
    LoginParams lp = showLoginDialog(&window, &o, siteStatus());
    if (lp.ok && !lp.sites.isEmpty()) connectSites(lp.sites);
    else if (lp.ok) connectWith(lp.o);
  };
  // --- panels: layout, status, filter, selection ---
  auto side = [&](const QString & n) -> FilePanel * { return n == "right" ? right : left; };
  uiCmd["columns"] = [&](const QStringList & a) {     // columns|left : captions + every cell as shown
    fprintf(stdout, "[columns %s]\n", a.value(0).toUtf8().constData());
    for (const QString & line : side(a.value(0))->dumpColumns()) fprintf(stdout, "  %s\n", line.toUtf8().constData());
    fflush(stdout);
  };
  uiCmd["fit"] = [&](const QStringList & a) {         // fit|left : do the columns fit in the panel (no horizontal scrolling)?
    FilePanel * pn = side(a.value(0));
    fprintf(stdout, "[fit %s] window=%d columns=%d viewport=%d overflow=%d\n", a.value(0).toUtf8().constData(),
            window.width(), pn->columnsWidth(), pn->viewportWidth(), pn->horizontalOverflow());
    fflush(stdout);
  };
  uiCmd["status"] = [&](const QStringList & a) {      // status|left : the panel's status line
    FilePanel * pn = side(a.value(0));
    fprintf(stdout, "[status %s] %s || %s\n", a.value(0).toUtf8().constData(), pn->statusText().toUtf8().constData(), pn->statusRightText().toUtf8().constData());
    fflush(stdout);
  };
  uiCmd["mainstatus"] = [&](const QStringList &) {    // the main status bar's session part
    fprintf(stdout, "[mainstatus] protocol='%s' encrypted=%d time='%s'\n", sbProto->text().toUtf8().constData(), sessEncrypted ? 1 : 0, sbTime->text().toUtf8().constData());
    fflush(stdout);
  };
  uiCmd["filter"] = [&](const QStringList & a) {      // filter|left|*.txt  (no mask = remove; "dialog" = through the dialog)
    FilePanel * pn = side(a.value(0)); pn->onActivated();
    if (a.value(1) == "dialog") { doFilter(); return; }
    QString err;
    if (!pn->setFilter(QString(a.value(1)).replace('^', '|'), &err)) { fprintf(stdout, "[filter] invalid: %s\n", err.toUtf8().constData()); fflush(stdout); }
  };
  uiCmd["hidden"] = [&](const QStringList & a) { actHidden->setChecked(a.value(0) != "0"); };   // hidden|0  /  hidden|1
  uiCmd["selectall"] = [&](const QStringList & a) { side(a.value(0))->selectAll(); };
  uiCmd["invert"] = [&](const QStringList & a) { side(a.value(0))->invertSelection(); };
  uiCmd["clearsel"] = [&](const QStringList & a) { side(a.value(0))->clearSelection(); };
  uiCmd["selectmask"] = [&](const QStringList & a) {  // selectmask|left|*.txt|dirs   (mask semantics of the Select dialog)
    FilePanel * pn = side(a.value(0));
    const bool ok = pn->selectByMask(QString(a.value(1)).replace('^', '|'), true, a.value(2) == "dirs");
    if (!ok) { fprintf(stdout, "[selectmask] invalid mask\n"); fflush(stdout); }
  };
  uiCmd["selectdialog"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); doSelectMask(a.value(1) != "unselect"); };
  uiCmd["sort"] = [&](const QStringList & a) { side(a.value(0))->sortByColumn(a.value(1).toInt()); };   // sort|left|<column index>
  uiCmd["recent"] = [&](const QStringList & a) {      // recent|left : recent directories + the drop-down's paths
    FilePanel * pn = side(a.value(0));
    fprintf(stdout, "[recent %s] %s\n[dircombo %s] %s\n", a.value(0).toUtf8().constData(), pn->recentDirs().join(" , ").toUtf8().constData(),
            a.value(0).toUtf8().constData(), pn->dirComboItems().join(" , ").toUtf8().constData());
    fflush(stdout);
  };
  uiCmd["up"] = [&](const QStringList & a) { side(a.value(0))->goUp(); };
  uiCmd["back"] = [&](const QStringList & a) { side(a.value(0))->goBack(); };
  uiCmd["forward"] = [&](const QStringList & a) { side(a.value(0))->goForward(); };
  uiCmd["opendir"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); doOpenDir(); };
  uiCmd["bookmark"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); addBookmark(); };
  uiCmd["bookmarks"] = [&](const QStringList &) { fprintf(stdout, "[bookmarks] %s\n", bookmarkList().join(" , ").toUtf8().constData()); fflush(stdout); };
  // --- operations ---
  uiCmd["props"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); doProps(); };          // the Properties dialog
  uiCmd["newlink"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); doNewLink(); };      // the Add Link dialog
  uiCmd["mklink"] = [&](const QStringList & a) {      // mklink|right|name|target[|hard]
    createLink(side(a.value(0)), a.value(1), a.value(2), a.value(3) != "hard");
  };
  uiCmd["duplicate"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); doCopyOrMoveWithin(false); };   // the dialogs
  uiCmd["rename"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); scriptedRename = a.value(1); doRename();
                                                  std::fprintf(stderr, "[rename] %s\n", qPrintable(window.statusBar()->currentMessage())); };
  uiCmd["moveto"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); doCopyOrMoveWithin(true); };
  uiCmd["sessioninfo"] = [&](const QStringList & a) {  // sessioninfo[|dialog]
    if (a.value(0) == "dialog") { doSessionInfo(); return; }
    fprintf(stdout, "[sessioninfo]\n%s\n", sessionInfoText(engine::sessionInformation()).toUtf8().constData()); fflush(stdout);
  };
  uiCmd["mkdir"] = [&](const QStringList & a) {       // mkdir|right|name   (no dialog)
    FilePanel * pn = side(a.value(0)); std::string err;
    const bool ok = pn->isRemote() ? engine::remoteMakeDir(s8(a.value(1)), &err) : engine::localMakeDir(s8(pn->path()), s8(a.value(1)), &err);
    pn->refresh();
    fprintf(stdout, "[mkdir] %s %s\n", ok ? "ok" : "FAILED", err.c_str()); fflush(stdout);
  };
  uiCmd["delete"] = [&](const QStringList & a) {      // delete|right : F8 on the selection, confirmed
    side(a.value(0))->onActivated();
    const bool confirm = gConfirmDelete; gConfirmDelete = false; doDelete(); gConfirmDelete = confirm;
  };
  uiCmd["icons"] = [&](const QStringList & a) {       // icons|file.png : every own icon on one sheet, for review
    const QStringList names = appIconNames();
    const int cols = 8, cell = 112;
    QPixmap sheet(cols * cell, ((names.size() + cols - 1) / cols) * 64); sheet.fill(Qt::white);
    QPainter p(&sheet);
    for (int i = 0; i < names.size(); ++i)
    {
      const int x = (i % cols) * cell, y = (i / cols) * 64;
      appIcon(names[i]).paint(&p, QRect(x + 8, y + 6, 32, 32));
      appIcon(names[i]).paint(&p, QRect(x + 48, y + 14, 16, 16));
      p.setPen(Qt::black); p.drawText(QRect(x + 2, y + 42, cell - 4, 16), Qt::AlignLeft, names[i]);
    }
    p.end(); sheet.save(a.value(0));
    int blank = 0;      // an icon that draws nothing at toolbar size
    for (const QString & n : names)
    {
      const QImage im = appIcon(n).pixmap(16, 16).toImage().convertToFormat(QImage::Format_ARGB32);
      bool any = false;
      for (int y = 0; y < im.height() && !any; ++y) for (int x = 0; x < im.width(); ++x) if (qAlpha(im.pixel(x, y)) > 40) { any = true; break; }
      if (!any) ++blank;
    }
    fprintf(stdout, "[icons] %d blank=%d\n", (int)names.size(), blank); fflush(stdout);
  };
  // --- internal editor: edit|left opens the selected file; the others act on the last editor opened ---
  auto lastEditor = [&]() -> EditorWindow * { if (editorTabs->current()) return editorTabs->current(); for (int i = editors.size() - 1; i >= 0; --i) if (editors[i]) return editors[i]; return nullptr; };
  uiCmd["edit"] = [&](const QStringList & a) { side(a.value(0))->onActivated(); doEdit(); };
  uiCmd["editinfo"] = [&](const QStringList &) {
    EditorWindow * e = lastEditor();
    fprintf(stdout, "[editor] %s\n", e ? e->info().toUtf8().constData() : "none"); fflush(stdout);
  };
  uiCmd["editappend"] = [&](const QStringList & a) {   // editappend|text   ("\n" = a new line, "\t" = a tab)
    if (EditorWindow * e = lastEditor()) e->setText(e->text() + QString(a.join("|")).replace("\\n", "\n").replace("\\t", "\t"));
  };
  uiCmd["editreplace"] = [&](const QStringList & a) {  // editreplace|what|with[|case]
    EditorWindow * e = lastEditor();
    const int n = e ? e->replaceAll(a.value(0), a.value(1), a.value(2) == "case") : -1;
    fprintf(stdout, "[editor] replaced=%d\n", n); fflush(stdout);
  };
  uiCmd["editfind"] = [&](const QStringList & a) {     // editfind|what[|case]
    EditorWindow * e = lastEditor();
    const bool found = e && e->findNext(a.value(0), a.value(1) == "case");
    fprintf(stdout, "[editor] found=%d %s\n", found ? 1 : 0, e ? e->info().toUtf8().constData() : ""); fflush(stdout);
  };
  uiCmd["editgoto"] = [&](const QStringList & a) { if (EditorWindow * e = lastEditor()) e->goToLine(a.value(0).toInt()); };
  uiCmd["editsave"] = [&](const QStringList &) {
    EditorWindow * e = lastEditor();
    fprintf(stdout, "[editor] saved=%d\n", (e && e->save()) ? 1 : 0); fflush(stdout);
  };
  uiCmd["editreload"] = [&](const QStringList &) {
    EditorWindow * e = lastEditor();
    fprintf(stdout, "[editor] reloaded=%d\n", (e && e->reload()) ? 1 : 0); fflush(stdout);
  };
  uiCmd["editshot"] = [&](const QStringList & a) { if (EditorWindow * e = lastEditor()) { e->showFindBar(true); QApplication::processEvents(); e->grab().save(a.value(0)); } };
  uiCmd["closewindow"] = [&](const QStringList &) { window.close(); QApplication::processEvents(); };   // as the window's close button / F10
  uiCmd["editclose"] = [&](const QStringList &) { if (EditorWindow * e = lastEditor()) { e->close(); QApplication::processEvents(); } };
  // --- master password ---
  uiCmd["master"] = [&](const QStringList & a) {      // master|set|<new>[|<current>]  master|remove|<current>  master|dialog  master|lock  master|state
    QString err; bool ok = true;
    if (a.value(0) == "set") ok = secrets::setMaster(a.value(2), a.value(1), &err);
    else if (a.value(0) == "remove") ok = secrets::removeMaster(a.value(1), &err);
    else if (a.value(0) == "dialog") ok = secrets::showMasterPasswordDialog(&window);
    else if (a.value(0) == "lock") secrets::lock();
    fprintf(stdout, "[master] %s ok=%d enabled=%d unlocked=%d %s\n", a.value(0).toUtf8().constData(), ok ? 1 : 0,
            secrets::masterEnabled() ? 1 : 0, secrets::unlocked() ? 1 : 0, err.toUtf8().constData());
    fflush(stdout);
  };
  uiCmd["keychain"] = [&](const QStringList & a) {    // keychain|on  keychain|off  keychain|state
    QString err; bool ok = true;
    if (a.value(0) == "on" || a.value(0) == "off") ok = secrets::setUseKeychain(a.value(0) == "on", &err);
    fprintf(stdout, "[keychain] %s ok=%d available=%d wanted=%d enabled=%d master=%d unlocked=%d %s\n", a.value(0).toUtf8().constData(), ok ? 1 : 0,
            secrets::keychainAvailable() ? 1 : 0, secrets::keychainWanted() ? 1 : 0, secrets::keychainEnabled() ? 1 : 0,
            secrets::masterEnabled() ? 1 : 0, secrets::unlocked() ? 1 : 0, err.toUtf8().constData());
    fflush(stdout);
  };
  uiCmd["savesite"] = [&](const QStringList & a) {    // savesite|<name>|host:port:user:pass[|proxypass|tunnelpass|keyfile|remotedir|localdir]
    const QStringList p = a.value(1).split(':');
    engine::ConnectOptions o; o.host = s8(p.value(0)); o.port = p.value(1).toInt(); o.user = s8(p.value(2)); o.password = s8(p.mid(3).join(':'));
    o.proxyPassword = s8(a.value(2)); o.tunnelPassword = s8(a.value(3));
    o.keyFile = s8(a.value(4)); o.remoteDir = s8(a.value(5)); o.localDir = s8(a.value(6));
    const bool ok = saveSite(a.value(0), o);
    fprintf(stdout, "[savesite] %s ok=%d\n", a.value(0).toUtf8().constData(), ok ? 1 : 0); fflush(stdout);
  };
  uiCmd["renamesite"] = [&](const QStringList & a) {  // renamesite|<old>|<new> : as Login > Manage > Rename
    const bool ok = renameSite(a.value(0), a.value(1));
    fprintf(stdout, "[renamesite] %s -> %s ok=%d\n", a.value(0).toUtf8().constData(), a.value(1).toUtf8().constData(), ok ? 1 : 0); fflush(stdout);
  };
  uiCmd["deletesite"] = [&](const QStringList & a) {  // deletesite|<name> : as Login > Manage > Delete
    deleteSite(a.value(0));
    fprintf(stdout, "[deletesite] %s\n", a.value(0).toUtf8().constData()); fflush(stdout);
  };
  uiCmd["siteinfo"] = [&](const QStringList & a) {    // siteinfo|<name> : what loading the site gives (test data only)
    engine::ConnectOptions o; const bool ok = loadSite(a.value(0), o);
#ifdef Q_OS_LINUX
    if (secrets::keychainAvailable()) { o.password.clear(); o.proxyPassword.clear(); o.tunnelPassword.clear(); }
#endif
    fprintf(stdout, "[site] %s ok=%d user=%s pass=<%s> proxypass=<%s> tunnelpass=<%s> remotedir=<%s> localdir=<%s> timeout=%d ping=%d/%d ftpping=%d/%d agent=%d\n", a.value(0).toUtf8().constData(), ok ? 1 : 0,
            o.user.c_str(), o.password.c_str(), o.proxyPassword.c_str(), o.tunnelPassword.c_str(), o.remoteDir.c_str(), o.localDir.c_str(),
            o.timeout, o.pingType, o.pingInterval, o.ftpPingType, o.ftpPingInterval, o.useAgent ? 1 : 0);
    fflush(stdout);
  };
  uiCmd["kerberos-info"] = [&](const QStringList &) {
    fprintf(stderr, "[kerberos] available=%d\n", int(engine::kerberosAvailable()));
  };
  uiCmd["agentinfo"] = [&](const QStringList &) {     // agentinfo : the SSH agent socket in effect
    fprintf(stdout, "[agent] socket=<%s> available=%d\n", engine::agentSocket().c_str(), engine::agentAvailable() ? 1 : 0); fflush(stdout);
  };
  uiCmd["connectsite"] = [&](const QStringList & a) { // connectsite|<name> : as Tabs > Sites
    engine::ConnectOptions o; if (loadSite(a.value(0), o)) connectWith(o);
  };
#ifdef FREESCP_SYNC_TEST
#include "tests/recoverydriver.h"
#include "tests/presetdriver.h"
#include "tests/parentdropdriver.h"
#include "tests/profiledriver.h"
#include "tests/clipboarddriver.h"
#include "tests/historydriver.h"
#include "tests/servercopydriver.h"
#include "tests/servermovedriver.h"
#include "tests/serversyncdriver.h"
#include "tests/syncprofiledriver.h"
#include "tests/syncfilterdriver.h"
#include "tests/existingdriver.h"
#include "tests/scheduledriver.h"
#include "tests/maintenancedriver.h"
#include "tests/commanddriver.h"
#include "tests/installkeydriver.h"
#include "tests/rclonedriver.h"
#include "tests/fileencryptiondriver.h"
#include "tests/workflowdriver.h"
#include "tests/ftprestartdriver.h"
#include "tests/externaloptionsdriver.h"
#include "tests/sessionlogdriver.h"
#include "tests/namesdriver.h"
#include "tests/systemtypedriver.h"
#include "tests/credentialdriver.h"
#include "tests/appenddriver.h"
#include "tests/paneldriver.h"
#include "tests/folderdriver.h"
#include "tests/spacedriver.h"
#include "tests/bookmarkdriver.h"
#include "tests/historyinput.h"
#include "tests/listnames.h"
#include "tests/storagedriver.h"
#include "tests/terminaldriver.h"
#include "tests/resourcesdriver.h"
#include "tests/serverviewsdriver.h"
#include "tests/archivedriver.h"
#include "tests/duplicatedriver.h"
#include "tests/trashdriver.h"
#include "tests/previewdriver.h"
#include "tests/searchdriver.h"
#include "tests/editordriver.h"
#include "tests/appearancedriver.h"
#include "tests/toolbardriver.h"
#include "tests/shortcutdriver.h"
#include "tests/quicksearchdriver.h"
#include "tests/accessdriver.h"
#include "tests/loadpaneldriver.h"
#include "tests/connectiontestdriver.h"
#include "tests/explorerdriver.h"
#include "tests/preferencesdriver.h"
#include "tests/germandriver.h"
#include "tests/editguarddriver.h"
#include "tests/versiondriver.h"
#include "tests/comparetoolsdriver.h"
#include "tests/diffmergedriver.h"
#include "tests/checksumdriver.h"
#ifdef __APPLE__
#include "tests/localtrashdriver.h"
#include "tests/quicklookdriver.h"
#endif
#include "tests/fileopsdriver.h"
#include "tests/openrulesdriver.h"
#ifdef Q_OS_MACOS
#include "tests/finderdriver.h"
#include "tests/dragdriver.h"
#include "tests/macmenudriver.h"
#include "tests/dockmenudriver.h"
#include "tests/servicedriver.h"
#include "tests/sharedriver.h"
#include "tests/intentdriver.h"
#include "tests/folderservicedriver.h"
#include "tests/linkdriver.h"
#include "tests/dockdriver.h"
#endif
#include "tests/agentdriver.h"
#include "tests/inactivedriver.h"
#include "tests/hostdriver.h"
#include "tests/s3driver.h"
#include "tests/acldriver.h"
#include "tests/proxydriver.h"
#include "tests/timedriver.h"
#include "tests/conflictdriver.h"
#include "tests/limitsdriver.h"
  uiCmd["tab-test"] = [&](const QStringList & a) { tabTest::run(a.value(0), tabBar, left, right, logView, addLocalTab, doConnect, closeTab, connectWith, idleTimer,
      [&] { startTransfer(right, left, {"probe.bin"}, false); });
    if (a.value(0) == "ssh") gEndurance.reopenAuto = 300;
    if (a.value(0) == "jobs" || a.value(0) == "ssh")
      tabTest::jobs(a.value(0) == "ssh", tabBar, left, right, queueModel, btnClear, submit, doDelete,[&](bool offline){
        networkState.update(offline);
        if (!offline) {
          for (int i=1;i<=4;++i) networkState.sample(i*60000,false);
          syncTest::require(networkState.waiting(),"settling after wake");
        }
      });
  };
  uiCmd["sync-test"] = [&](const QStringList &) {
    syncTest::run(left, right, connectWith, doSync);
  };
#endif
  uiCmd["keepuptodate"] = [&](const QStringList &) { doKeepUpToDate(); };   // with WINSCP_KEEP_MS: watch for that long
  uiCmd["dropsession"] = [&](const QStringList &) { engine::debugDropConnection(); };   // the connection is gone, the tab stays
  uiCmd["nav"] = [&](const QStringList & a) { (a.value(0) == "right" ? right : left)->navigate(a.value(1)); };
  uiCmd["activate"] = [&](const QStringList & a) { (a.value(0) == "right" ? right : left)->onActivated(); };
  uiCmd["select"] = [&](const QStringList & a) {   // select|left|*.txt  (replaces the selection)
    FilePanel * pn = (a.value(0) == "right" ? right : left);
    pn->view()->clearSelection(); pn->selectByMask(a.value(1, "*"), true);
  };
  uiCmd["print"] = [&](const QStringList & a) {    // print|left : the panel's listing, for assertions
    FilePanel * pn = (a.value(0) == "right" ? right : left);
    fprintf(stdout, "[panel %s] %s\n", a.value(0).toUtf8().constData(), pn->path().toUtf8().constData());
    for (const QString & line : pn->dump()) fprintf(stdout, "  %s\n", line.toUtf8().constData());
    fflush(stdout);
  };
  const QStringList uiTest = qEnvironmentVariable("WINSCP_UITEST").split(';', Qt::SkipEmptyParts);
  if (!uiTest.isEmpty())
    QMetaObject::invokeMethod(&window, [&, uiTest]{
      autoConnectFromEnv();
      for (const QString & step : uiTest)
      {
        QStringList parts = step.split('|');
        const QString name = parts.takeFirst().trimmed();
        if (name == "quit") break;
        auto it = uiCmd.find(name);
        if (it == uiCmd.end()) { fprintf(stderr, "[uitest] unknown command: %s\n", name.toUtf8().constData()); continue; }
        fprintf(stderr, "[uitest] %s\n", name.toUtf8().constData());
        it->second(parts);
        QApplication::processEvents();
      }
#ifdef FREESCP_SYNC_TEST
      if (uiTest==QStringList{"shortcut-test"}) return;
      // Recovery fixtures intentionally leave paused jobs on disk. Their
      // explicit close actions exercise the guard, teardown must not ask twice.
      app.exit(0);
#else
      app.quit();
#endif
    }, Qt::QueuedConnection);
  // WINSCP_SHOT=path renders the main window to a PNG and quits (UI verification).
  else if (!qEnvironmentVariableIsEmpty("WINSCP_SHOT"))
    QMetaObject::invokeMethod(&window, [&]{
      autoConnectFromEnv();
      // Grab after a delay so background transfers (detached worker) complete first.
      QTimer::singleShot(qEnvironmentVariableIsEmpty("WINSCP_AUTOXFER") ? 100 : 3000, [&]{
        window.grab().save(qEnvironmentVariable("WINSCP_SHOT"));
        app.quit();
      });
    }, Qt::QueuedConnection);

  // First launch: say once that the app is free / open source / telemetry-free and how to support it.
  // Never in headless or scripted runs (offscreen platform, render hooks, smoke tests).
  const bool scripted = uiScripted() || !qEnvironmentVariableIsEmpty("WINSCP_NO_AUTOLOGIN");
  const bool welcomeDue = !qEnvironmentVariableIsEmpty("WINSCP_WELCOME_SHOT")
                          || (!scripted && !QSettings().value("ui/welcomeShown", false).toBool());

  // Offer the Login dialog on startup (like WinSCP), unless launched headless for a smoke test.
  auto startSession = [&, welcomeDue]{
    if (reviewing && !scripted) {restoreCheckpoint();return;}
    if (!scripted && !captureReady) appMessage(&window,FscText::tr("Crash reports"),FscText::tr("Cannot record crash reports."));
    if (!scripted && crashes::enabled() && !crashes::pending().text.isEmpty())
      crashes::show(&window,crashCapture);
#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    if (externalLaunch) return;
#endif
    if (welcomeDue)
    {
      showWelcome(true);
      if (!qEnvironmentVariableIsEmpty("WINSCP_WELCOME_SHOT")) { app.quit(); return; }
      QSettings().setValue("ui/welcomeShown", true);
    }
    if (!qEnvironmentVariableIsEmpty("WINSCP_NO_AUTOLOGIN") || !qEnvironmentVariableIsEmpty("WINSCP_UITEST")) return;
    if (engine::credentialsLocked) {if (normalSession) resumeDocuments();return;}
    if (normalSession && workspace::restoreEnabled()) {
      QSettings settings;
      const auto layout = workspace::decode(settings.value("lastSession/layout").toByteArray());
      const int skipped = settings.value("lastSession/skipped").toInt();
      if (skipped > 0)
        appMessage(&window, FscText::tr("Restore Session"), FscText::tr("Skipped %1 unsaved connection(s). Save a profile to restore them.").arg(skipped));
      if (!layout.isEmpty()) {
        QProgressDialog progress("Restoring tabs…", "Stop restoring", 0, int(layout.size()), &window);
        progress.setWindowModality(Qt::WindowModal);
        progress.setMinimumDuration(0);
        progress.setAutoReset(false);
        progress.show();
        restoreLayout(layout, &progress);
        if (progress.wasCanceled()) return;
        if (tabBar->count()) {resumeDocuments();return;}
      }
    }
    if (normalSession) {
      resumeDocuments();
      if (!editors.isEmpty()) return;
    }
#ifdef Q_OS_MACOS
    if (startMinimized || sidebarCold) return;
#endif
    doConnect();
  };
  QMetaObject::invokeMethod(&window, [&] {
#ifdef FREESCP_SYNC_TEST
    if (qEnvironmentVariableIsSet("TEST_STARTUP")) {
      tabTest::startup(&window, tabBar, left, right, startSession, addLocalTab, connectWith, closeTab);
      app.quit();
      return;
    }
#endif
#ifdef Q_OS_MACOS
    if (!scripted) { QTimer::singleShot(450,&window,startSession); return; }
#endif
    startSession();
  }, Qt::QueuedConnection);

  // A newer version? (at most once a day, optional - see updatecheck.h). After the first-launch note.
  if (!welcomeDue) QTimer::singleShot(1200, &window, [&]{ updates::check(&window, false); });

  int rc = app.exec();
  qDeleteAll(companions);
  companions.clear();
  updates::setQuitHandler({});
#ifdef Q_OS_MACOS
  freeScpSetShortcutHandler(nullptr);
  shortcuts::handle={};
  incomingLinks.notify={};
#endif
  if (attempt) {
    attempt->cancelled=true;
    if (opening.wait_for(std::chrono::seconds(3))!=std::future_status::ready) std::_Exit(rc);
    try { opening.get(); } catch (...) {}
    attempt.reset();
  }
#ifdef __APPLE__
  endQuick();
#endif
  // Close sessions while the engine is alive (see engine::shutdown). If a transfer is still running
  // on the worker thread, skip all destructors rather than pull the engine from under it.
  // A background job (transfer, size calculation, search) still running holds references to the
  // window: leave without running destructors rather than let it touch freed objects.
  if (gTransferRunning.load()) { fflush(nullptr); std::_Exit(rc); }
  for (auto job:analyses) job->progress->cancel();
  for (auto job:analyses) if (job->task.valid() && job->task.wait_for(std::chrono::seconds(3))!=std::future_status::ready)
    { fflush(nullptr); std::_Exit(rc); }
  if (!FilePanel::spaceWorkers().waitForDone(3000)) { fflush(nullptr); std::_Exit(rc); }
  if (!engine::shutdown(3000)) { fflush(nullptr); std::_Exit(rc); }
  if (updates::safeToInstall(rc,safeUpdateExit,openJobs().isEmpty())) updates::applyOnExit();
  return rc;
}
