//---------------------------------------------------------------------------
// filepanel.h — one file panel of the Commander, laid out like WinSCP's:
//
//   [ directory v ] [open] [filter] | [back] [forward] | [parent] [root] [home] [refresh] | [find] [tree]
//   [ Upload v ] [Edit] [X] [Properties] [New v] | [+] [-] [all]
//   /full/path/of/the/directory                      <- caption, highlighted in the active panel
//   Name | Size | Type | Changed                     (local)    Name | Size | Changed | Rights | Owner | Group   (remote)
//   ...
//   0 B of 12.3 KiB in 0 of 7                                   3 hidden
//
// Local or remote, both through enginebridge. Header-only (no Q_OBJECT), included by main.cpp.
//---------------------------------------------------------------------------
#ifndef WINSCP_UIQT_FILEPANEL_H
#define WINSCP_UIQT_FILEPANEL_H

#include "gitstatus.h"
#include "translations.h"
#include "filemarks.h"
#include "filecolors.h"
#include "protectedpaths.h"
#include <QPushButton>
#include <QCheckBox>
#include "propsdialog.h"
#include <QCryptographicHash>
#include "shortcuts.h"
#include "toolbars.h"
#include "iconsizes.h"
#include <QApplication>
#include <QScrollBar>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QDrag>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFileIconProvider>
#include "systemtype.h"
#include <QFileInfo>
#include <sys/stat.h>
#include <QHBoxLayout>
#include <QHash>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMenu>
#include <QPainter>
#include <QStyledItemDelegate>
#include <QMimeData>
#include <QMimeDatabase>
#include <QMouseEvent>
#include <QRegularExpression>
#include <QSettings>
#include <QStorageInfo>
#include <QThreadPool>
#include <QTimer>
#include <future>
#include <QSplitter>
#include <QStackedWidget>
#include <QStandardItemModel>
#include <QCache>
#include <optional>
#include <QStyle>
#include <QTableView>
#include <QTimeZone>
#include <QToolButton>
#include <QTreeView>
#include <QUrl>
#include <QVBoxLayout>
#include <algorithm>
#include <atomic>
#include <functional>
#include <vector>

#include "enginebridge.h"
#include "storagehistory.h"
#include "uicommon.h"
#include "icons.h"
#include "panellogic.h"
#include "localops.h"

// Flat toolbar buttons (WinSCP's toolbars are flat; the platform styles frame every button).
inline const char * const kFlatButtons =
  "QToolButton { border:1px solid transparent; border-radius:3px; padding:2px 3px; background:transparent; }"
  "QToolButton:hover { background:palette(midlight); border-color:palette(mid); }"
  "QToolButton:pressed, QToolButton:checked { background:palette(mid); border-color:palette(dark); }"
  "QToolButton::menu-indicator { image:none; width:0px; }";

// The font of the file lists and other dense views: a notch smaller than the platform's default on
// macOS (13 pt there; WinSCP's lists are compact).
inline QFont denseFont(const QFont & base)
{
  QFont f = base;
#ifdef Q_OS_MACOS
  if (f.pointSizeF() > 12.0) f.setPointSizeF(12.0);
#endif
  return f;
}

inline bool gShowHidden = true;                         // WinSCP "Show hidden files" toggle (dotfiles)
inline bool queueNavigation = false; // GUI thread only, worker owns a separate connection
inline std::atomic<bool> gTransferRunning{false};       // a background transfer batch is in flight

// A timestamp of a listing, the way WinSCP shows it: the system's short date (four-digit year) and
// time, the same in both panels. `engineSecs` = DirEntry::mtimeSecs; 0 = unknown -> empty.
inline QString formatPanelTime(std::int64_t engineSecs, bool hasSeconds)
{
  if (engineSecs <= 0) return QString();
  static const QString datePattern = u8(panellogic::fourDigitYear(s8(QLocale::system().dateFormat(QLocale::ShortFormat))));
  static const QString timeShort = QLocale::system().timeFormat(QLocale::ShortFormat);
  static const QString timeLong = u8(panellogic::withSeconds(s8(timeShort)));
  const QDateTime dt = QDateTime::fromSecsSinceEpoch(panellogic::wallSecondsSince1970(engineSecs), QTimeZone::utc());
  return QLocale::system().toString(dt.date(), datePattern) + " " + QLocale::system().toString(dt.time(), hasSeconds ? timeLong : timeShort);
}

// The width the Changed column needs to show a whole timestamp (with seconds) in the application's
// font and the system's date format: "10 Dec 2026 10:53:24" is wider than "10/12/2026 10:53:24".
inline int panelTimeWidth()
{
  const QString datePattern = u8(panellogic::fourDigitYear(s8(QLocale::system().dateFormat(QLocale::ShortFormat))));
  const QString timeLong = u8(panellogic::withSeconds(s8(QLocale::system().timeFormat(QLocale::ShortFormat))));
  const QDateTime dt(QDate(2028, 9, 28), QTime(20, 58, 58));
  const QString sample = QLocale::system().toString(dt.date(), datePattern) + " " + QLocale::system().toString(dt.time(), timeLong);
  return QFontMetrics(QApplication::font()).horizontalAdvance(sample) + 16;     // + the cell's margins
}

#include "pathcaption.h"

#ifdef Q_OS_MACOS
#include "localartwork.h"
#endif
class FileNameDelegate final : public QStyledItemDelegate {
public:
  using QStyledItemDelegate::QStyledItemDelegate;
#ifdef Q_OS_MACOS
  localArtwork::Loader *artwork=nullptr;
  void initStyleOption(QStyleOptionViewItem *option,const QModelIndex &index) const override {
    QStyledItemDelegate::initStyleOption(option,index);
    if (artwork) {
      const auto icon=artwork->icon(index);
      if (!icon.isNull()) option->icon=icon;
    }
  }
#endif
  static constexpr int Rule=Qt::UserRole+180;
  static QStyleOptionViewItem ruleStyle(const QStyleOptionViewItem &option,const QModelIndex &index) {
    auto styled=option;
    const auto rule=index.data(Rule).toInt();
    if (rule && !(option.state & QStyle::State_Selected)) {
      const auto bg=option.features & QStyleOptionViewItem::Alternate ? QPalette::AlternateBase : QPalette::Base;
      styled.palette.setColor(QPalette::Text,fileColors::ink(rule,option.palette.color(bg)));
    }
    return styled;
  }
  static constexpr int Note=Qt::UserRole+146;
  static constexpr int Mark=Qt::UserRole+145;
  static constexpr int Hidden = Qt::UserRole + 81;
  void paint(QPainter * painter, const QStyleOptionViewItem & option, const QModelIndex & index) const override {
    const bool dim = index.data(Hidden).toBool() && !index.data(Rule).toInt() &&
        !(option.state & (QStyle::State_Selected | QStyle::State_HasFocus));
    if (dim) {
      painter->save();
      painter->setOpacity(painter->opacity() * 0.64);
    }
    auto styled=ruleStyle(option,index);
    QStyledItemDelegate::paint(painter,styled,index);
    if (dim) painter->restore();
    if (index.data(Note).toBool()) {
      painter->save();
      const auto corner=option.rect.topLeft()+QPoint(2,1);
      painter->setPen(QColor("#664c0b"));
      painter->setBrush(QColor("#ffdf73"));
      painter->drawRect(QRect(corner,QSize(10,9)));
      for (int y:{3,6}) painter->drawLine(corner+QPoint(2,y),corner+QPoint(7,y));
      painter->restore();
    }
    const int id=index.data(Mark).toInt();
    if (id) {
      painter->save();
      painter->setRenderHint(QPainter::Antialiasing);
      painter->setPen(QPen(option.palette.color(option.state & QStyle::State_Selected ?
                         QPalette::HighlightedText:QPalette::Text),1));
      painter->setBrush(fileMarks::color(id));
      painter->drawEllipse(QPoint(option.rect.left()+6,option.rect.bottom()-6),4,4);
      painter->restore();
    }
  }
};

class FilePanel : public QWidget
{
public:
  enum Column { ColName, ColSize, ColType, ColChanged, ColRights, ColOwner, ColGroup, ColUsage, ColGit };

  std::function<void(bool)> onClipboardCopy;
  std::function<void()> onClipboardPaste;
  std::function<bool(const QString &)> cutItem;
  void markCutItems() { FModel->refreshColumn(0); }
  std::function<std::vector<engine::DirEntry>(const QString &, std::string *)> sessionList;
  std::function<void(const QString &,qint64,qint64,QString)> spaceMeasured;
  // A tab handoff reuses the listing session. Defer the separate free-space
  // connection until an ordinary refresh or navigation.
  inline static bool movingTab=false;
  int spaceSession = 0; // paired panel, otherwise use the active session at navigation
  static QThreadPool & spaceWorkers() {
    static QThreadPool pool;
    return pool;
  }
  std::vector<engine::DirEntry> listRemote(const QString & path, std::string * error = nullptr) {
    return sessionList ? sessionList(path, error) : engine::listRemoteDir(s8(path), error);
  }
  std::function<void(const QString &)> onDirectoryChange;
  std::function<void(int,const QString &,const std::vector<engine::DirEntry> &)> onListing;
  std::function<void()> onActivated, onRename;
  std::function<void()> onStatusChanged;
  std::function<void()> onHome;
  std::function<void()> onFileOpen;   // file (not dir) activated
  std::function<void(const QString &)> onEnterDir;  // user entered a subdir (for sync browsing)
  std::function<void()> onLeaveDir;                 // user went up (for sync browsing)
  std::function<void()> onSwitchPanel;              // Tab pressed -> focus the other panel
  std::function<void(FilePanel *, const QStringList &)> onDropFiles;  // files dropped from another panel
  std::function<void(FilePanel *, const QStringList &)> onDropExternal; // local files dropped from Finder
  std::function<void(const QString &)> onListError;   // a remote directory could not be opened/read
  // A panel toolbar button: "transfer", "edit", "delete", "props", "newfile", "newdir", "newlink",
  // "selectmask", "unselectmask", "find", "filter", "opendir". The panel is active when it fires.
  std::function<void(const QString &)> onCommand;
  std::function<bool(const QStringList &, std::function<void()>)> onPromiseDrag, onLocalDrag;
#ifdef FREESCP_SYNC_TEST
  std::function<void()> testDrag,testHoverRead;
#endif
  using DropCheck=std::function<bool()>;
  std::function<void(FilePanel*,QStringList,QString,bool,DropCheck)> dropAt;
  quint64 dragStartVersion=0;
  bool accessibleFolder(const QString &dir) {
    if (!FRemote) return QFileInfo(dir).isDir() && QDir(dir).isReadable();
    std::string error;
    if (sessionList) sessionList(dir,&error);
    else engine::listRemoteDir(s8(dir),&error,true);
    return error.empty();
  }
  std::function<bool(QString,bool,bool)> tabDrop;
  void continueDrag(const QStringList &names) {
    FDragItems=names;
    dragStartVersion=listingRequest;
  }
  bool dragCurrent() const {return dragStartVersion==listingRequest && !FDragItems.isEmpty();}
  QStringList dragItems() const { return FDragItems; }
  std::function<void(bool)> onDragging;
  static inline FilePanel * s_dragSource = nullptr;  // panel a drag originated from

  // Mirror operations (used by synchronized browsing; navigate directly, no callbacks -> no loop).
  void enterSubdir(const QString & name)
  {
    for (const auto & e : FEntries)
      if (e.isDir && !e.isParent && u8(e.name) == name) { navigate(u8(engine::joinPath(s8(FPath), e.name))); return; }
  }
  void upOne() { navigate(u8(engine::parentDir(s8(FPath)))); }

  //--- directory tree (lazy, click-to-navigate) ---
  // The Explorer tree follows the listing without issuing extra requests for
  // every ancestor. Existing subfolders load lazily when the user expands one.
  void followListing() {
    if (!explorerTree || FPath.isEmpty()) return;
    FTreePopulating=true;
    FTreeModel->clear();
    auto *node=FTreeModel->invisibleRootItem();
    for (const auto &step : panellogic::pathHierarchy(s8(FPath))) {
      auto *child=makeTreeNode(u8(step.label),u8(step.path));
      child->setData(true,Qt::UserRole+2);
      node->appendRow(child);
      node=child;
    }
    for (const auto &entry : FAll) {
      if (!entry.isDir || entry.isParent || entry.name.empty() ||
          (!gShowHidden && entry.name[0]=='.')) continue;
      auto *child=makeTreeNode(u8(entry.name),u8(engine::joinPath(s8(FPath),entry.name)));
      child->appendRow(new QStandardItem);
      node->appendRow(child);
    }
    for (auto *item=node;item;item=item->parent()) FTree->expand(item->index());
    FTree->setCurrentIndex(node->index());
    FTree->scrollTo(node->index());
    FTreePopulating=false;
  }
  void setExplorerTree(bool enabled) {
    if (enabled==explorerTree) return;
    explorerTree=enabled;
    FTreeBtn->setEnabled(!enabled);
    if (enabled) {
      previousTree=treeVisible();
      followListing();
      FTree->show();
      FTreeBtn->setChecked(true);
    } else {
      FTreeModel->clear();
      setTreeVisible(previousTree);
    }
  }
  void setTreeVisible(bool v) { if (explorerTree) return; FTree->setVisible(v); FTreeBtn->setChecked(v); if (v && FTreeModel->rowCount() == 0) treeReload(); }
  bool treeVisible() const { return !FTree->isHidden(); }
  void treeReload() {
    FTreePopulating = true;
    FTreeModel->clear();
    auto * root = makeTreeNode("/", "/");
    FTreeModel->appendRow(root);
    populateTreeNode(root);
    FTree->expand(root->index());
    FTreePopulating = false;
  }
  QStandardItem * makeTreeNode(const QString & label, const QString & path) {
    auto * it = new QStandardItem(folderIcon(), label);
    it->setData(path, Qt::UserRole + 1);     // full path
    it->setData(false, Qt::UserRole + 2);    // populated?
    return it;
  }
  void populateTreeNode(QStandardItem * node) {
    if (node->data(Qt::UserRole + 2).toBool()) return;
    node->setData(true, Qt::UserRole + 2);
    node->removeRows(0, node->rowCount());   // drop the placeholder
    QString path = node->data(Qt::UserRole + 1).toString();
    for (const QString & name : subdirsOf(path)) {
      auto * child = makeTreeNode(name, u8(engine::joinPath(s8(path), s8(name))));
      child->appendRow(new QStandardItem());  // placeholder -> shows the expand arrow
      node->appendRow(child);
    }
  }
  void treeExpand(const QModelIndex & ix) { if (auto * n = FTreeModel->itemFromIndex(ix)) populateTreeNode(n); }
  QStringList subdirsOf(const QString & path) {
    QStringList dirs;
    if (FRemote && gTransferRunning.load() && !queueNavigation) return dirs;   // don't disturb the session mid-transfer
    auto entries = FRemote ? listRemote(path) : engine::listLocalDir(s8(path));
    for (const auto & e : entries) if (e.isDir && !e.isParent && (gShowHidden || e.name.empty() || e.name[0] != '.')) dirs << u8(e.name);
    if (FRemote && path != FPath) listRemote(FPath);  // restore session CWD + the panel's listing
    return dirs;
  }

  QWidget *otherPane = nullptr;
  ToolbarLayout *navigation;
  explicit FilePanel(QWidget * parent = nullptr, bool pair = false, QString side = "left") : QWidget(parent)
  {
    auto * layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto toolBtn = [this](const QString & icon, const QString & tip, const QString & text = QString()) {
      QToolButton *b = new iconsizes::PanelButton;
      b->setIcon(appIcon(icon)); b->setToolTip(tip); b->setAutoRaise(true); b->setFocusPolicy(Qt::TabFocus); b->setAccessibleName(tip);
      b->setProperty("panelTool",true);
      b->setIconSize(iconsizes::tools());
      if (!text.isEmpty()) { b->setText(text); b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); }
      return b;
    };
    auto sep = [] { auto * f = new QFrame; f->setFrameShape(QFrame::VLine); f->setFrameShadow(QFrame::Sunken); f->setFixedHeight(18); return f; };
    auto command = [this](QToolButton * b, const QString & cmd) {
      QObject::connect(b, &QToolButton::clicked, [this, cmd] { activateSelf(); if (onCommand) onCommand(cmd); });
    };

    // --- navigation bar: directory drop-down + the navigation buttons ---
    auto * nav = new QWidget;
    auto * navLay = new QHBoxLayout(nav);
    navLay->setContentsMargins(2, 2, 2, 1); navLay->setSpacing(1);
    nav->setStyleSheet(kFlatButtons);
    FDirCombo = new QComboBox;
    FDirCombo->setAccessibleName(FscText::tr("Directory history"));
    FDirCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    FDirCombo->setMinimumContentsLength(14);
    FDirCombo->setMaximumWidth(230);
    FDirCombo->setToolTip(FscText::tr("Current directory: its parent directories and the directories visited recently"));
    auto * openBtn = toolBtn("opendir", FscText::tr("Open directory / bookmark (Ctrl+O)"));
    FFilterBtn = toolBtn("filter", FscText::tr("Filter: show only the files matching a mask")); FFilterBtn->setCheckable(true);
    FBackBtn = toolBtn("back", FscText::tr("Back (Alt+Left)"));
    FFwdBtn = toolBtn("forward", FscText::tr("Forward (Alt+Right)"));
    auto * upBtn = toolBtn("parent", FscText::tr("Parent directory (Backspace)"));
    auto * rootBtn = toolBtn("root", FscText::tr("Root directory (Ctrl+\\)"));
    auto * homeBtn = toolBtn("home", FscText::tr("Home directory"));
    auto * rfBtn = toolBtn("refresh", FscText::tr("Refresh (Ctrl+R)"));
    auto * findBtn = toolBtn("find", FscText::tr("Find files (Ctrl+Alt+F)"));
    FTreeBtn = toolBtn("tree", FscText::tr("Directory tree")); FTreeBtn->setCheckable(true);
    navLay->addWidget(FDirCombo, 1);
    FBackBtn->setObjectName("historyBack");
    FFwdBtn->setObjectName("historyForward");
    for (auto * button : {FBackBtn,FFwdBtn}) {
      button->setContextMenuPolicy(Qt::CustomContextMenu);
      connect(button,&QToolButton::customContextMenuRequested,this,[this,button](QPoint pos) {
        auto * menu = new QMenu(button);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        const int step = button==FBackBtn ? -1 : 1;
        const auto current = history;
        const auto revision = current->revision;
        for (int i=current->index+step; i>=0 && i<current->paths.size(); i+=step) {
          const auto target = current->paths[i];
          auto * action = menu->addAction(QString(target).replace("&","&&"),this,[this,current,revision,i] {
            if (history==current && revision==current->revision) {
              activateSelf();
              historyGo(i);
            }
          });
          action->setData(target);
        }
        if (menu->isEmpty()) menu->deleteLater();
        else menu->popup(button->mapToGlobal(pos));
      });
    }
    auto *buttons=new QToolBar;
    buttons->setStyleSheet("QToolBar { spacing: 2px; }");
    buttons->setIconSize(iconsizes::tools());
    buttons->setSizePolicy(QSizePolicy::Preferred,QSizePolicy::Fixed);
    navLay->addWidget(buttons);
    for (auto *button : {openBtn,FFilterBtn,FBackBtn,FFwdBtn,upBtn,rootBtn,homeBtn,rfBtn,findBtn,FTreeBtn}) {
      buttons->addWidget(button);
      if (button==FFilterBtn || button==FFwdBtn || button==rfBtn) buttons->addSeparator();
    }
    navigation=new ToolbarLayout(buttons,side,{"open","filter","back","forward","parent","root","home","refresh","find","tree"});
    auto *more=new QToolButton;
    more->setText("…");more->setProperty("panelTool",true);
    more->setToolTip(FscText::tr("Navigation commands and toolbar settings"));
    more->setAccessibleName(more->toolTip());
    auto *popup=new QMenu(more);
    more->setMenu(popup);
    more->setPopupMode(QToolButton::InstantPopup);
    connect(popup,&QMenu::aboutToShow,this,[this,popup]{ navigation->populate(popup); });
    navLay->addWidget(more);

    // --- operations bar ---
    auto * ops = FOperations = new QWidget;
    ops->setObjectName("panelOperations");
    auto * opsLay = new QHBoxLayout(ops);
    opsLay->setContentsMargins(2, 0, 2, 2); opsLay->setSpacing(1);
    ops->setStyleSheet(QString(kFlatButtons)+"QToolButton:enabled { color:palette(button-text); }");
    FTransferBtn = toolBtn("upload", FscText::tr("Copy the selected files to the other panel (F5)"), FscText::tr("Upload"));
    auto * editBtn = toolBtn("edit", FscText::tr("Edit the selected file (F4)"), FscText::tr("Edit"));
    auto * delBtn = toolBtn("delete", FscText::tr("Delete the selected files (F8)"));
    auto * propsBtn = toolBtn("properties", FscText::tr("Properties of the selected files (F9)"), FscText::tr("Properties"));
    auto create = [&](QString id,QString icon,QString label) {
      auto button=toolBtn(icon,label);
      button->setObjectName(id);
      command(button,id);
      return button;
    };
    auto *fileBtn=create("newfile","newfile",FscText::tr("New file"));
    auto *folderBtn=create("newdir","newdir",FscText::tr("New folder"));
    FNewLinkBtn=create("newlink","link",FscText::tr("New link"));
    auto * selBtn = toolBtn("select", FscText::tr("Select files by mask (Ctrl++)"));
    auto * unselBtn = toolBtn("unselect", FscText::tr("Unselect files by mask (Ctrl+-)"));
    auto * allBtn = toolBtn("selectall", FscText::tr("Select all (Ctrl+A)"));
    auto group=[&](QList<QWidget*> widgets){
      auto row=new QHBoxLayout;
      row->setSpacing(1);
      for(auto w:widgets) row->addWidget(w);
      row->addStretch(1);opsLay->addLayout(row);
    };
    group({FTransferBtn,editBtn,delBtn,propsBtn});
    group({fileBtn,folderBtn,FNewLinkBtn,sep(),selBtn,unselBtn,allBtn});
    opsLay->setSizeConstraint(QLayout::SetNoConstraint);
    ops->installEventFilter(this);

    if (pair) {
      for (auto * button : {editBtn, delBtn, propsBtn, fileBtn, folderBtn, FNewLinkBtn, selBtn, unselBtn, openBtn, findBtn, FFilterBtn})
        button->hide();
    }
    // --- path caption ---
    FCaption = new PathCaption;
    FCaption->dropFolder=[this](QString dest,bool move,bool commit) {
      auto *src=s_dragSource;
      if (tabDrop) return tabDrop(dest,move,commit);
      if (!dropAt || !src || src->window()!=window() || gTransferRunning.load() ||
          src->dragStartVersion!=src->listingRequest || src->FDragItems.isEmpty() ||
          (sessionList && (src==this || spaceSession==src->spaceSession))) return false;
      const bool same=src==this || (!src->isRemote() && !isRemote());
      if (same && dest==src->path()) return false;
      for (const auto &name:src->FDragItems) {
        const auto *entry=src->dragEntry(name);
        if (!entry || entry->isParent || name==".." || name=="." || name.contains('/')) return false;
        if (same) {
          const auto path=QDir(src->path()).filePath(name);
          const auto target=QDir(dest).filePath(name);
          if (dest==path || dest.startsWith(path+"/") || path.startsWith(target+"/")) return false;
          if (!FRemote) {
            const auto real=QFileInfo(path).canonicalFilePath();
            const auto parent=QFileInfo(dest).canonicalFilePath();
            struct stat from{},to{};
            if (::stat(QFile::encodeName(path),&from)==0 && ::stat(QFile::encodeName(target),&to)==0 &&
                from.st_dev==to.st_dev && from.st_ino==to.st_ino) return false;
            if (real.isEmpty() || parent.isEmpty() || real==parent || parent.startsWith(real+"/") ||
                QFileInfo(dest)==QFileInfo(src->path())) return false;
          }
        }
      }
      if (commit) {
        QPointer<FilePanel> source(src);
        auto valid=[this,source,from=src->listingRequest,to=listingRequest,dest,rows=rowRevision,byRow=folderHover!=-1] {
          auto current=[&]{ return source && source->isVisible() && isVisible() &&
            !gTransferRunning.load() && from==source->listingRequest && to==listingRequest && (!byRow || rows==rowRevision); };
          return current() && accessibleFolder(dest) && current();
        };
        QTimer::singleShot(0,this,[this,source,names=src->FDragItems,dest,move,valid] {
          if (valid()) dropAt(source,names,dest,move,valid);
        });
      }
      return true;
    };
    FCaption->onNavigate = [this](const QString & p) { navigate(p); FView->setFocus(); };
    FCaption->onError = [this](const QString & message) { if (onListError) onListError(message); };
    FCaption->onChildren = [this](const QString & path,bool & ok) {
      std::string error;
      if (FRemote && (engine::insideEngine() || (gTransferRunning.load() && !queueNavigation))) return QStringList{};
      const auto entries = path==FPath ? FAll : FRemote ? (sessionList ? sessionList(path,&error) : engine::listRemoteDir(s8(path),&error,true))
                                   : engine::listLocalDir(s8(path));
      ok = error.empty() && (FRemote || (QFileInfo(path).isDir() && QFileInfo(path).isReadable()));
      QStringList names;
      for (const auto & entry : entries) {
        const auto name = u8(entry.name);
        if (entry.isDir && !entry.isParent && !name.isEmpty() && !name.contains('/') && name!="." && name!=".." &&
            (gShowHidden || !hiddenEntry(entry))) names.append(name);
      }
      names.sort(Qt::CaseInsensitive);
      return names;
    };
    FCaption->onClicked = [this] { activateSelf(); };

    FView = new QTableView;
    FView->setAccessibleName(side=="left"?FscText::tr("Left file list"):FscText::tr("Right file list"));
    FView->setTabKeyNavigation(false);
    auto *names=new FileNameDelegate(FView);
    FView->setItemDelegateForColumn(0,names);
#ifdef Q_OS_MACOS
    artwork.attach(FView);
    names->artwork=&artwork;
#endif
    FModel = new Listing(this);
    FView->setModel(FModel);
    connect(FModel,&QAbstractItemModel::rowsAboutToBeRemoved,this,[this]{ cancelName(); });
    connect(FModel,&QAbstractItemModel::modelAboutToBeReset,this,[this]{ cancelName(); });
    auto reposition=[this] { positionName(); };
    connect(FView->horizontalScrollBar(),&QScrollBar::valueChanged,this,reposition);
    connect(FView->verticalScrollBar(),&QScrollBar::valueChanged,this,reposition);
    connect(FView->horizontalHeader(),&QHeaderView::sectionResized,this,reposition);
    FView->setFont(denseFont(FView->font()));
    FView->setSelectionBehavior(QAbstractItemView::SelectRows);
    FView->setSelectionMode(QAbstractItemView::ExtendedSelection);
    FView->setEditTriggers(QAbstractItemView::NoEditTriggers);
    FView->setSortingEnabled(false);
    FView->setShowGrid(false);
    FView->setWordWrap(false);
    FView->setAlternatingRowColors(true);
    FView->setFrameShape(QFrame::NoFrame);
    FView->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
    FView->verticalHeader()->setVisible(false);
    FView->verticalHeader()->setMinimumSectionSize(1);
    FView->verticalHeader()->setDefaultSectionSize(qMax(18, FView->fontMetrics().height() + 4));   // compact rows, like WinSCP
    FView->setIconSize(iconsizes::lists());
    FView->installEventFilter(this);
    FView->viewport()->installEventFilter(this);     // drag start + drop target
    FView->viewport()->setAcceptDrops(true);
    connect(FView->verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{clearFolderDrop();});

    // --- status line: "0 B of 12.3 KiB in 0 of 7" on the left, hidden/filtered counts on the right ---
    auto * status = new QWidget;
    auto * stLay = new QHBoxLayout(status);
    stLay->setContentsMargins(6, 2, 6, 2); stLay->setSpacing(10);
    FStatus = new QLabel; FStatusRight = new QLabel;
    FStatus->setObjectName("selectionSummary");
    FStatus->setTextFormat(Qt::PlainText);
    FStatusRight->setTextFormat(Qt::PlainText);
    FStatusRight->setMinimumWidth(0);
    FStatusRight->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    FStatus->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    stLay->addWidget(FStatus, 4); stLay->addWidget(FStatusRight, 1);
    FSpace = new QLabel;
    FSpace->setObjectName("availableSpace");
    FSpace->setTextFormat(Qt::PlainText);
    stLay->addWidget(FSpace);
    spaceWorkers().setMaxThreadCount(2);
    status->setStyleSheet("QWidget { border-top:1px solid palette(mid); } QLabel { border:none; }");

    // Optional directory tree (WinSCP-style), hidden by default; lazy-loaded, click navigates.
    FTree = new QTreeView; FTreeModel = new QStandardItemModel(this);
    FTree->setAccessibleName(FscText::tr("Directory tree"));
    FTree->setModel(FTreeModel); FTree->setHeaderHidden(true); FTree->setEditTriggers(QAbstractItemView::NoEditTriggers);
    FTree->setFrameShape(QFrame::NoFrame);
    FTree->setFont(denseFont(FTree->font()));
    FTree->hide();
    QObject::connect(FTree, &QTreeView::expanded, this, [this](const QModelIndex & ix){ treeExpand(ix); });
    QObject::connect(FTree, &QTreeView::clicked, this, [this](const QModelIndex & ix){
      if (FTreePopulating) return;
      QString p = ix.data(Qt::UserRole + 1).toString();
      if (!p.isEmpty() && p != FPath && !navigate(p)) followListing();
    });
    auto * split = new QSplitter(Qt::Horizontal);
    split->addWidget(FTree); split->addWidget(FView);
    split->setStretchFactor(0, 0); split->setStretchFactor(1, 1);
    split->setSizes({ 200, 600 });

    layout->addWidget(nav);
    layout->addWidget(ops);
    productionButton=new QPushButton;
    productionButton->setObjectName("productionAccess");
    productionButton->hide();
    layout->addWidget(productionButton);
    layout->addWidget(FCaption);
    protection=new QLabel(FscText::tr("Directory protected against changes"));
    protection->setObjectName("directoryProtection");
    protection->hide();
    layout->addWidget(protection);
    auto *filterRow=new QHBoxLayout;
    quick->setObjectName("quickFilter");
    quick->setPlaceholderText(FscText::tr("Filter files and folders"));
    quick->setAccessibleName(quick->placeholderText());
    quick->setClearButtonEnabled(true);
    quick->installEventFilter(this);
    hits->setObjectName("quickHits");
    filterRow->addWidget(quick,1);
    filterRow->addWidget(hits);
    layout->addLayout(filterRow);
    layout->addWidget(split, 1);
    QWidget::setTabOrder(quick,FView);
    connect(quick,&QLineEdit::returnPressed,this,[this]{FView->setFocus();});
    connect(quick,&QLineEdit::textChanged,this,[this](const QString &value){
      const auto selected=selectedItems();
      history->quick=value;
      history->quickPath=FPath;
      applyFilters();
      selectNames(selected);
      updateStatus();
      if (onStatusChanged) onStatusChanged();
    });
    linkSlot=new QVBoxLayout;
    layout->addLayout(linkSlot);
    layout->addWidget(status);

    QObject::connect(FView, &QTableView::doubleClicked,
                     [this](const QModelIndex & ix) { activate(ix.row()); });
    QObject::connect(upBtn, &QToolButton::clicked, [this] { activateSelf(); goUp(); });
    QObject::connect(rootBtn, &QToolButton::clicked, [this] { activateSelf(); navigate("/"); });
    QObject::connect(rfBtn, &QToolButton::clicked, [this] { activateSelf(); refresh(); });
    QObject::connect(FBackBtn, &QToolButton::clicked, [this] { activateSelf(); goBack(); });
    QObject::connect(FFwdBtn, &QToolButton::clicked, [this] { activateSelf(); goForward(); });
    QObject::connect(homeBtn, &QToolButton::clicked, [this] { activateSelf(); if (onHome) onHome(); });
    QObject::connect(FTreeBtn, &QToolButton::clicked, [this](bool on) { activateSelf(); setTreeVisible(on); });
    QObject::connect(allBtn, &QToolButton::clicked, [this] { activateSelf(); selectAll(); });
    // the filter button: asks for a mask; a click while a filter is on clears it
    QObject::connect(FFilterBtn, &QToolButton::clicked, [this] {
      activateSelf();
      FFilterBtn->setChecked(!FFilter.isEmpty());
      if (!FFilter.isEmpty()) setFilter(QString());
      else if (onCommand) onCommand("filter");
    });
    command(openBtn, "opendir"); command(findBtn, "find");
    command(FTransferBtn, "transfer"); command(editBtn, "edit"); command(delBtn, "delete"); command(propsBtn, "props");
    command(selBtn, "selectmask"); command(unselBtn, "unselectmask");
    QObject::connect(FDirCombo, QOverload<int>::of(&QComboBox::activated), [this](int i) {
      const QString p = FDirCombo->itemData(i).toString();
      activateSelf();
      if (!p.isEmpty() && p != FPath) navigate(p); else fillDirCombo();
    });
    QObject::connect(FView->selectionModel(), &QItemSelectionModel::selectionChanged,
                     [this] { renameClick={}; updateStatus(); if (onStatusChanged) onStatusChanged(); });

    auto * hh = FView->horizontalHeader();
    hh->setContextMenuPolicy(Qt::CustomContextMenu);
    // Replace Qt's sampled resize with a bounded measurement of all filtered rows.
    QObject::disconnect(hh,&QHeaderView::sectionHandleDoubleClicked,FView,nullptr);
    connect(hh,&QHeaderView::sectionHandleDoubleClicked,this,[this](int col){fitColumn(col);});
    connect(hh,&QHeaderView::customContextMenuRequested,this,[this,hh](QPoint pos) {
      auto * menu = new QMenu(hh);
      menu->setAttribute(Qt::WA_DeleteOnClose);
      for (int i=0; i<int(FColumns.size()); ++i) {
        auto * action = menu->addAction(columnTitle(FColumns[i]));
        action->setCheckable(true);
        action->setChecked(!hh->isSectionHidden(i));
        action->setEnabled(FColumns[i] != ColName);
        connect(action,&QAction::triggered,this,[this,i](bool visible) {
          if (i >= int(FColumns.size()) || FColumns[i] == ColName) return;
          QSettings().setValue(columnKey(FColumns[i]),visible);
          applyVisibility();
        });
      }
      menu->addSeparator();
      menu->addAction(FscText::tr("Reset column order and widths"),this,[this] {
        QSettings settings;
        settings.remove(layoutPrefix()+"order");
        for (auto c : FColumns) settings.remove(layoutPrefix()+"width"+QString::number(c));
        restoreLayout();
      });
      menu->addAction(FscText::tr("Save view for this folder"),this,[this]{saveView();})
          ->setEnabled(!viewScope.isEmpty() && !FPath.isEmpty());
      menu->addAction(FscText::tr("Use general view for this folder"),this,[this]{
        if (customLayout.isEmpty() || customLayout!=folderPrefix()) return;
        QSettings().remove(customLayout);
        customLayout.clear();
        loadView();
        changeSort(FSortCol,FSortAsc);
      })->setEnabled(!customLayout.isEmpty());
      menu->addAction(FscText::tr("Restore default columns"),this,[this] {
        for (auto column : FColumns) QSettings().remove(columnKey(column));
        applyVisibility();
      })->setObjectName("restoreColumns");
      menu->addAction(FscText::tr("Fit visible columns to contents"),this,[this,hh] {
        for (int i=0;i<hh->count();++i) if (!hh->isSectionHidden(i)) fitColumn(i);
      })->setObjectName("fitColumns");
      menu->popup(hh->viewport()->mapToGlobal(pos));
    });
    hh->setSectionsClickable(true);
    hh->setSectionsMovable(true);
    hh->setFirstSectionMovable(true);
    hh->setMaximumSectionSize(1200);
    connect(hh,&QHeaderView::sectionMoved,this,[this,hh] {
      if (FConfiguring || hh->count()!=int(FColumns.size())) return;
      QStringList order;
      for (int v=0; v<hh->count(); ++v) order << QString::number(FColumns[hh->logicalIndex(v)]);
      QSettings().setValue(layoutPrefix()+"order",order);
    });
    hh->setHighlightSections(false);
    hh->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);   // WinSCP: plain, left-aligned captions
    hh->setMinimumSectionSize(30);
    { QFont f = denseFont(hh->font()); f.setBold(false); hh->setFont(f); }
    hh->setFixedHeight(qMax(20, hh->fontMetrics().height() + 6));
    QObject::connect(hh, &QHeaderView::sectionClicked, [this](int col) { sortByColumn(col); });
    QObject::connect(hh, &QHeaderView::sectionResized, [this](int col, int, int w) {
      if (FConfiguring || col < 0 || col >= (int)FColumns.size() || w < 30) return;
      QSettings().setValue(layoutPrefix()+"width"+QString::number(FColumns[col]), w);
    });
    FRemote = true;      // force the first configuration
    setLocal();
    updateNavButtons();
  }

  QString path() const { return FPath; }
  QPushButton *productionButton=nullptr;
  QString markScope() const { return viewScope; }
  void refreshNotes() {
    notes=fileMarks::notes(viewScope);
    FModel->repaintNames();
  }
  void reloadColors() {
    ruleColors=fileColors::match(FPath,FEntries);
    FModel->repaintNames();
  }
  void setMark(int id) {
    fileMarks::set(viewScope,FPath,selectedItems(),id);
    marks=fileMarks::read(viewScope);
    FModel->repaintNames();
  }
  void markMenu(QMenu *parent) {
    auto *colors=parent->addMenu(FscText::tr("Color label"));
    colors->setEnabled(!viewScope.isEmpty() && !selectedItems().isEmpty());
    for (int i:{1,2,3,4,5,0}) {
      QPixmap swatch(14,14);
      swatch.fill(i?fileMarks::color(i):QColor(Qt::transparent));
      colors->addAction(QIcon(swatch),fileMarks::label(i),this,[this,i]{setMark(i);});
    }
  }
  void updateIconSizes(QSize tools,QSize lists) {
    FView->setIconSize(lists);
    FTree->setIconSize(lists);
    FDirCombo->setIconSize(lists);
    const auto font=iconsizes::toolbarFont(iconsizes::fontIndex());
    FDirCombo->setFont(font);
    for (auto *button : findChildren<QToolButton*>())
      if (button->property("panelTool").toBool()) iconsizes::fit(button,tools,font);
    navigation->resizeIcons(tools);
    auto *rows=FView->verticalHeader();
    rows->setDefaultSectionSize(qMax(lists.height()+2,FView->fontMetrics().height()+4));
  }
#ifdef Q_OS_MACOS
  localArtwork::Loader artwork;
#endif
  QTableView * view() const { return FView; }
  void pickLink(QString name,QString initial,bool canSym,bool canHard,std::function<bool()> valid,
                std::function<void(QString,bool)> create) {
    cancelName();
    cancelLink();
    resetRenameClick();
    linkBar=new QWidget(this);
    linkBar->setObjectName("linkBar");
    auto *box=new QVBoxLayout(linkBar);
    box->setContentsMargins(4,4,4,4);
    auto *hint=new QLabel(FscText::tr("Click a target in the file list")+" · "+name);
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    box->addWidget(hint);
    auto *row=new QHBoxLayout;
    box->addLayout(row);
    linkPath=new QLineEdit(initial);
    linkPath->setObjectName("target");
    linkPath->setAccessibleName(FscText::tr("&Point link to:"));
    row->addWidget(linkPath,1);
    auto *browse=new QPushButton(FscText::tr("Browse…"));
    browse->setObjectName("browseLink");
    row->addWidget(browse);
    row=new QHBoxLayout;
    box->addLayout(row);
    linkHard=new QCheckBox(FscText::tr("&Hard link"));
    linkHard->setObjectName("hard");
    linkHard->setChecked(!canSym);
    linkHard->setEnabled(canSym && canHard);
    row->addWidget(linkHard);
    row->addStretch();
    auto *cancel=new QPushButton(FscText::tr("Cancel"));
    row->addWidget(cancel);
    linkCreate=new QPushButton(FscText::tr("Create"));
    linkCreate->setObjectName("createLink");
    row->addWidget(linkCreate);
    linkSlot->addWidget(linkBar);
    for (auto *child:linkBar->findChildren<QWidget*>()) child->installEventFilter(this);
    connect(cancel,&QPushButton::clicked,linkBar,[this]{ cancelLink(); FView->setFocus(); });
    connect(browse,&QPushButton::clicked,linkBar,[this,valid,bar=linkBar] {
      const auto path=browseLinkTarget(window(),FPath,FRemote,linkHard->isChecked(),valid);
      if (bar==linkBar && valid() && !path.isEmpty()) linkPath->setText(path);
    });
    auto update=[this] {
      const auto path=linkPath->text();
      const auto *item=entryNamed(QFileInfo(path).fileName());
      const bool listed=QDir::cleanPath(QDir(FPath).absoluteFilePath(path))==QDir(FPath).filePath(QFileInfo(path).fileName());
      linkCreate->setEnabled(!path.trimmed().isEmpty() && !path.contains(QChar::Null) &&
          !(linkHard->isChecked() && listed && item && (item->isDir || item->isLink)));
    };
    connect(linkPath,&QLineEdit::textChanged,linkBar,update);
    connect(linkHard,&QCheckBox::toggled,linkBar,update);
    connect(linkCreate,&QPushButton::clicked,linkBar,[this,valid,create] {
      const auto path=linkPath->text();
      const bool symbolic=!linkHard->isChecked();
      cancelLink();
      FView->setFocus();
      if (valid()) create(path,symbolic);
    });
    update();
    linkBar->show();
    linkPath->setFocus();
    linkPath->selectAll();
  }
  void returnRenameFocus() {
    // A refresh removes the editor. Move focus before Qt chooses the next widget.
    if (nameField && nameField->hasFocus()) FView->setFocus(Qt::OtherFocusReason);
  }
  bool editingName() const { return nameField!=nullptr; }
  QLineEdit *draftField() const { return nameField; }
  using FileRename=std::function<QString(QString,QString)>;
  static int stemLength(const QString &name) {
    const int dot=name.lastIndexOf('.');
    return dot>0 && dot+1<name.size()?dot:name.size();
  }
  void editFileName(int row,FileRename rename) {
    auto name=u8(FEntries[row].name);
    editName(row,name,stemLength(name),[this,rename](QString next) {
      return rename(u8(FEntries.at(nameIndex.row()).name),next);
    });
    renamingFile=true;
  }
  using NameCommit=std::function<QString(QString)>;
  void editName(int row,QString text,int length,NameCommit commit,QIcon icon={}) {
    cancelLink();
    cancelName();
    if (row<0) {
      row=FModel->rowCount();
      FModel->setDraft(true);
    }
    const int col=int(std::find(FColumns.begin(),FColumns.end(),ColName)-FColumns.begin());
    const auto index=FModel->index(row,col);
    if (!index.isValid()) return;
    FView->scrollTo(index);
    nameIndex=index;
    nameCommit=std::move(commit);
    nameField=new QLineEdit(text,FView->viewport());
    if (!icon.isNull()) nameField->addAction(icon,QLineEdit::LeadingPosition);
    nameField->setObjectName("listName");
    nameField->setAccessibleName(FscText::tr("File name"));
    nameField->installEventFilter(this);
    positionName();
    nameField->show();
    nameField->setFocus();
    nameField->setSelection(0,length);
  }
  bool isRemote() const { return FRemote; }
  // Size (bytes) of a listed entry by name, for the transfer queue; 0 if unknown/dir.
  const storage::Node *folderMeasurement(const QString &name,bool *disk=nullptr) const {
    const auto path=storage::child(FPath,name);
    const auto &nodes=history->analysis.entries;
    auto it=nodes.constFind(path);
    const auto &sizes=history->browse.entries;
    auto value=sizes.constFind(path);
    if (value!=sizes.cend() && value->folder && value->complete && !value->stale &&
        (it==nodes.cend() || it->historical || it->stale || !it->complete || value->measured>it->measured)) {
      if (disk) *disk=false;
      return &value.value();
    }
    if (disk) *disk=history->analysis.blocks;
    return it!=nodes.cend() && it->folder && (it->complete || it->partialValue || it->historical)
        ? &it.value() : nullptr;
  }
  qint64 directoryBytes(const QString &name,bool display=false) const {
    bool disk=false;
    if (auto node=folderMeasurement(name,&disk)) {
      if (display || (!disk && !node->historical && node->complete && !node->stale))
        return node->total;
      return -1;
    }
    return -1;
  }
  qint64 sizeOf(const QString & name) const {
    std::string n = s8(name);
    for (const auto & e : FEntries) if (e.name == n) return e.isDir ? qMax(qint64(0),directoryBytes(name)) : (qint64)e.size;
    return 0;
  }
  const std::vector<engine::DirEntry> & unfilteredEntries() const { return FAll; }
  // The current listing (for Compare Directories).
  const std::vector<engine::DirEntry> & entries() const { return FEntries; }
  bool hasDirSize(const QString & name) const { return directoryBytes(name)>=0; }
  // Select contiguous ranges in one notification, even for a full directory.
  template<class Match>
  int selectRanges(Match match,QItemSelectionModel::SelectionFlags flags) {
    QItemSelection selection;
    int first=-1, start=-1;
    for (int r=0;r<=int(FEntries.size());++r) {
      if (r<int(FEntries.size()) && !FEntries[r].isParent && match(r)) {
        if (first<0) first=r;
        if (start<0) start=r;
      } else if (start>=0) {
        selection.select(FModel->index(start,0),FModel->index(r-1,FModel->columnCount()-1));
        start=-1;
      }
    }
    FView->selectionModel()->select(selection,flags);
    return first;
  }

  void selectNames(const QStringList &names) {
    auto *sm=FView->selectionModel();
    const QSet<QString> wanted(names.begin(),names.end());
    const auto first=selectRanges([&](int r) { return wanted.contains(u8(FEntries[r].name)); },
                                  QItemSelectionModel::ClearAndSelect);
    if (first >= 0) { sm->setCurrentIndex(FModel->index(first, 0), QItemSelectionModel::NoUpdate); FView->scrollTo(FModel->index(first, 0)); }
    updateStatus();
    if (onStatusChanged) onStatusChanged();
  }
  // Entry metadata by name (nullptr if not in the current listing).
  const engine::DirEntry * entryNamed(const QString & name) const {
    std::string n = s8(name);
    for (const auto & e : FEntries) if (e.name == n) return &e;
    return nullptr;
  }
  // Does the current listing already contain this name (for overwrite confirmation)?
  bool contains(const QString & name) const {
    std::string n = s8(name);
    for (const auto & e : FEntries) if (!e.isParent && e.name == n) return true;
    return false;
  }
  void setLocal()
  {
    restoreHover();
    cancelLink();
    ++listingRequest;
    const bool changed = FRemote;
    FRemote = false; FLabel.clear(); viewScope="local";
    if (changed) customLayout.clear();
    FCaption->invalidate();
    requestSpace(false);
    FTransferBtn->setText(FscText::tr("Upload")); FTransferBtn->setIcon(appIcon("upload"));
    FTransferBtn->setToolTip(FscText::tr("Upload / copy the selected files to the other panel (F5)"));
    FTransferBtn->setAccessibleName(FTransferBtn->text());
    if (changed) { configureColumns(); loadRecent(); }
  }
  void setRemote(const QString & label,QString scope={})
  {
    restoreHover();
    cancelLink();
    ++listingRequest;
    const bool changed = !FRemote || FLabel != label;
#ifdef Q_OS_MACOS
    artwork.reset({});
#endif
    FRemote = true; FLabel = label; viewScope=scope;
    if (changed) customLayout.clear();
    FCaption->invalidate();
    requestSpace(false);
    FTransferBtn->setText(FscText::tr("Download")); FTransferBtn->setIcon(appIcon("download"));
    FTransferBtn->setToolTip(FscText::tr("Download the selected files to the other panel (F5)"));
    FTransferBtn->setAccessibleName(FTransferBtn->text());
    if (changed) { configureColumns(); loadRecent(); }
  }
  // "user@host - SFTP" of a remote panel, empty for a local one.
  QString label() const { return FLabel; }
  // The other panel is remote: this (local) panel's transfer button uploads; otherwise it copies.
  void setTransferCaption(const QString & text, const QString & icon) { FTransferBtn->setText(text); FTransferBtn->setIcon(appIcon(icon)); }
  void setLinkEnabled(bool on) { FNewLinkBtn->setEnabled(on); }

  void setActive(bool a) { FActive = a; FCaption->setActive(a); }
  bool isActive() const { return FActive; }
  void editPath() { FCaption->startEdit(); }

  struct Navigation {
    storage::Scan analysis, browse;
    std::shared_ptr<storage::Progress> browsing;
    QString origin;
    bool preferBlocks=false;
    QString fixedStorageRoot;
    storage::History storageHistory;
    std::shared_ptr<storage::Progress> measurement;
    QStringList paths;
    QString quick,quickPath,lastListed;
    struct Selection {
      QStringList names;
      QString focus,anchor;
      int top=-1;
    };
    QHash<QString,Selection> selections;
    int index = -1;
    quint64 revision = 0;
  };
  std::function<void()> onBrowse;
  using History = std::shared_ptr<Navigation>;
  History history = std::make_shared<Navigation>();
  QString selectionKey() const {
    return QString::number(FListedSession)+(listedRemote?"R":"L")+FListedPath;
  }
  void saveSelection() {
    auto owner=listedHistory.lock();
    if (!owner || owner!=history || FListedPath.isEmpty()) return;
    const int row=FView->currentIndex().row();
    const QString focus=row>=0 && row<int(FEntries.size())?u8(FEntries[row].name):QString();
    const int top=FView->rowAt(0);
    const QString anchor=top>=0 && top<int(FEntries.size())?u8(FEntries[top].name):QString();
    owner->selections.insert(selectionKey(),{selectedItems(),focus,anchor,top});
  }
  void restoreSelection() {
    const auto saved=history->selections.constFind(selectionKey());
    if (saved==history->selections.cend()) return;
    const auto state=saved.value();
    auto *sm=FView->selectionModel();
    sm->clear();
    if (!state.names.isEmpty()) selectNames(state.names);
    const auto name=s8(state.focus),anchor=s8(state.anchor);
    int top=-1,focus=-1;
    for (int i=0;i<int(FEntries.size());++i) {
      if (FEntries[i].name==name) focus=i;
      if (FEntries[i].name==anchor) top=i;
      if (top>=0 && (focus>=0 || name.empty())) break;
    }
    if (focus>=0) sm->setCurrentIndex(FModel->index(focus,0),QItemSelectionModel::NoUpdate);
    if (top<0) top=qMin(state.top,int(FEntries.size())-1);
    // Restore once, synchronously. A subsequent user scroll or explicit target wins.
    if (top>=0) FView->scrollTo(FModel->index(top,0),QAbstractItemView::PositionAtTop);
  }
  void useHistory(History next) {
    restoreHover();
    saveSelection();
    ++listingRequest;
    FCaption->invalidate();
    if (history->browsing) history->browsing->cancel();
    history = next;
    ++history->revision;
    updateNavButtons();
  }
  void goBack()    { if (history->index > 0) historyGo(history->index - 1); }
  void goForward() { if (history->index + 1 < history->paths.size()) historyGo(history->index + 1); }
  // Move to another entry of the history; the position only changes if the directory really opened.
  void historyGo(int index)
  {
    if (index < 0 || index >= history->paths.size()) return;
    const auto current = history;
    const auto target = current->paths[index];
    FNav = true;
    const bool opened = navigate(target);
    FNav = false;
    if (opened && current==history) { history->index=index; ++history->revision; }
    updateNavButtons();
  }

  bool navigate(const QString & pathIn,QString *problem=nullptr)
  {
    restoreHover();
    if (FRemote && gTransferRunning.load() && !queueNavigation) return false;
    const QString path = (pathIn.size() > 1 && pathIn.startsWith('/')) ? u8(panellogic::normalizePath(s8(pathIn))) : pathIn;
    const auto request=++listingRequest;
    std::string listError;
    std::vector<engine::DirEntry> entries = FRemote ? listRemote(path, &listError) : engine::listLocalDir(s8(path));
    // Remote callbacks can reenter navigation. Never publish a superseded listing.
    if (request!=listingRequest) return false;
    if (!FRemote && (!QFileInfo(path).isDir() || !QDir(path).isReadable())) listError = s8(QString("Directory \"%1\" does not exist or cannot be read.").arg(path));
    if (!listError.empty())
    {
      // Restore the session CWD without changing the visible list or history.
      // On first navigation FPath still belongs to the previous tab.
      if (FRemote && !FPath.isEmpty() && FPath != path && listedHistory.lock()==history && listedRemote)
        listRemote(FPath);
      if (problem) *problem=u8(listError);
      else if (onListError) onListError(u8(listError));
      if (!FPath.isEmpty()) return false;
    }
    if (listError.empty() && !FNav && (history->index<0 || history->paths.value(history->index)!=path))   // record history (truncate any forward entries)
    {
      ++history->revision;
      while (history->paths.size() > history->index + 1) history->paths.removeLast();
      if (history->paths.isEmpty() || history->paths.last() != path) { history->paths.append(path); history->index = history->paths.size() - 1; }
    }
    saveSelection();
    const bool changedPath=FPath!=path;
    if (FPath!=path) cancelLink();
    FPath = path;
    if (history->quickPath!=path) history->quick.clear();
    {
      const QSignalBlocker block(quick);
      quick->setText(history->quick);
    }
    requestSpace(listError.empty());
    if (listError.empty()) history->lastListed=FPath;
    FCaption->setPath(FPath);
    protection->setVisible(protectedPaths::covers(QSettings().value(protectedPaths::key(FRemote)).toMap(),FPath,false));
    listedHistory=history;
    listedRemote=FRemote;
    FListedSession = spaceOwner;
    FListedPath = FPath;
    marks=fileMarks::read(viewScope);
    notes=fileMarks::notes(viewScope);
    const auto prefix=folderPrefix();
    const auto wanted=QSettings().value(prefix+"saved",false).toBool()?prefix:QString();
    if (customLayout!=wanted) {
      customLayout=wanted;
      loadView();
    }
    auto &scan=history->analysis;
    if (listError.empty() && !history->origin.isEmpty() && !history->measurement &&
        !storage::under(scan.root,path) && (scan.root.isEmpty() || history->fixedStorageRoot.isEmpty())) {
      const auto target=FRemote ? history->origin : QStringLiteral("local");
      const auto &store=history->storageHistory;
      const bool fixed=!history->fixedStorageRoot.isEmpty();
      const auto lookup=fixed?history->fixedStorageRoot:path;
      auto saved=store.restore(target,history->origin,lookup,history->preferBlocks,fixed);
      if (history->preferBlocks && saved.root.isEmpty() && store.enabledTarget.isEmpty())
        saved=store.restore(target,history->origin,path,false);
      if (!saved.root.isEmpty()) scan=std::move(saved);
    }
    if (storage::under(scan.root,path) && (scan.entries.value(scan.root).historical ||
        !history->storageHistory.enabledTarget.isEmpty())) revealUsage();
    if (listError.empty()) history->browse.verify(path,entries);
    if (listError.empty()) history->analysis.verify(path,entries);
    else history->analysis.invalidate(path);
    if (FAll.size()>=10000 && entries.size()<FAll.size()/4) {
      std::vector<engine::DirEntry>().swap(FEntries);
      std::vector<size_t>().swap(visibleOrder);
    }
    clearFolderDrop();
    FAll = std::move(entries);
    if (FRemote && listError.empty() && onListing) onListing(spaceOwner,FPath,FAll);
    refreshGit();
    followListing();
    applyFilters();
    if (listError.empty()) { restoreSelection(); addRecent(FPath); }
    fillDirCombo();
    updateNavButtons();
    updateStatus();
    if (onStatusChanged) onStatusChanged();
    if (changedPath && listError.empty() && onDirectoryChange) onDirectoryChange(FPath);
    return listError.empty();
  }

  //--- filter (file mask) ---
  QString filter() const { return FFilter; }
  // Show only the entries matching `mask` (empty = everything). Returns false + message for a bad mask.
  QString partialName() const {return quick->text();}
  void setPartialName(const QString &value) {quick->setText(value);}
  bool setFilter(const QString & mask, QString * error = nullptr)
  {
    std::string err;
    if (!mask.isEmpty() && !engine::validateFileMask(s8(mask), &err)) { if (error) *error = u8(err); FFilterBtn->setChecked(!FFilter.isEmpty()); return false; }
    FFilter = mask.trimmed();
    FFilterBtn->setChecked(!FFilter.isEmpty());
    FFilterBtn->setToolTip(FFilter.isEmpty() ? "Filter: show only the files matching a mask"
                                             : "Filter: " + FFilter + " (click to show all files)");
    const auto selection=selectedItems();
    applyFilters();
    if (!selection.isEmpty()) selectNames(selection);
    updateStatus();
    if (onStatusChanged) onStatusChanged();
    return true;
  }
  int hiddenCount() const { return FHiddenCount; }
  int filteredCount() const { return FFilteredCount; }

  // Compare decimal runs without conversion to a bounded integer. Leading
  // zeros only break ties once all subsequent text and numbers agree.
  static int compareNames(QStringView left,QStringView right) {
    int padding=0;
    while (!left.isEmpty() && !right.isEmpty()) {
      qsizetype common=0;
      while (common<left.size() && common<right.size() &&
             !left[common].isDigit() && !right[common].isDigit()) ++common;
      if (common) {
        const int text=left.first(common).compare(right.first(common),Qt::CaseInsensitive);
        if (text) return text;
        left=left.sliced(common);
        right=right.sliced(common);
        continue;
      }
      if (!left.front().isDigit() || !right.front().isDigit()) {
        // Treat all decimal digits as occupying the same range as ASCII digits.
        return left.front().isDigit() ? (right.front()<u'0'?1:-1) : (left.front()<u'0'?-1:1);
      }
      auto number=[](QStringView &rest) {
        qsizetype end=0;
        while (end<rest.size() && rest[end].isDigit()) ++end;
        qsizetype start=0;
        while (start<end && rest[start].digitValue()==0) ++start;
        const auto digits=rest.sliced(start,end-start);
        rest=rest.sliced(end);
        return digits;
      };
      const auto before=left.size()-right.size();
      const auto a=number(left),b=number(right);
      if (a.size()!=b.size()) return a.size()<b.size()?-1:1;
      for (qsizetype i=0;i<a.size();++i) {
        const int difference=a[i].digitValue()-b[i].digitValue();
        if (difference) return difference;
      }
      const auto extra=before-(left.size()-right.size());
      if (!padding && extra) padding=extra<0?-1:1;
    }
    if (left.isEmpty()!=right.isEmpty()) return left.isEmpty()?-1:1;
    return padding;
  }

  // Sort FEntries by the active column (".." always first), then dirs-first within the
  // chosen key (WinSCP groups folders), respecting ascending/descending.
  void sortEntries()
  {
    clearFolderDrop();
    ++rowRevision;
    const Column key = (FSortCol >= 0 && FSortCol < (int)FColumns.size()) ? FColumns[FSortCol] : ColName;
    const bool foldersByName=key!=ColName && QSettings().value("prefs/foldersByName",false).toBool();
    // Convert each name once and sort small indices instead of moving
    // the full metadata record for every comparison.
    std::vector<QString> names(FAll.size());
    for (auto i:visibleOrder) names[i]=u8(FAll[i].name);
    std::stable_sort(visibleOrder.begin(),visibleOrder.end(),[&](size_t i,size_t j) {
      const auto &a=FAll[i], &b=FAll[j];
      if (a.isParent != b.isParent) return a.isParent > b.isParent;     // ".." first
      if (foldersByName && (a.isDir || b.isDir)) {
        if (a.isDir!=b.isDir) return a.isDir;
        const int order=compareNames(names[i],names[j]);
        return order?order<0:names[i]<names[j];
      }
      if (key==ColUsage) {
        auto score = [&](const auto & e) -> qint64 {
          const auto & nodes=history->analysis.entries;
          auto it=nodes.constFind(storage::child(FPath,u8(e.name)));
          return it==nodes.cend() || it->stale || !it->complete ? -1 : it->total;
        };
        auto x=score(a),y=score(b);
        if ((x<0)!=(y<0)) return x>=0;
        if (x!=y) return FSortAsc ? x<y : x>y;
      } else if (a.isDir != b.isDir) return a.isDir > b.isDir;                 // dirs before files
      int c = 0;
      switch (key)
      {
        case ColSize: { qint64 sa = a.isDir ? directoryBytes(u8(a.name),true) : (qint64)a.size,   // Size (calculated, for directories)
                               sb = b.isDir ? directoryBytes(u8(b.name),true) : (qint64)b.size;
                        c = (sa < sb) ? -1 : (sa > sb) ? 1 : 0; break; }
        case ColChanged: c = (a.mtimeSecs < b.mtimeSecs) ? -1 : (a.mtimeSecs > b.mtimeSecs) ? 1 : 0; break;
        case ColRights: c = QString::compare(u8(a.rights), u8(b.rights)); break;
        case ColOwner: c = QString::compare(ownerOf(a), ownerOf(b)); break;
        case ColGit: c = git.states.value(u8(a.name)).xy.compare(git.states.value(u8(b.name)).xy); break;
        case ColGroup: c = QString::compare(u8(a.groupName), u8(b.groupName)); break;
        case ColType: c = QString::compare(typeOf(a), typeOf(b), Qt::CaseInsensitive); break;
        default: break;
      }
      if (c == 0) c = compareNames(names[i],names[j]);   // Name, and the tie-break
      if (c == 0) c = QString::compare(names[i], names[j]);
      return FSortAsc ? (c < 0) : (c > 0);
    });
    FEntries.clear();
    FEntries.reserve(visibleOrder.size());
    for (auto i:visibleOrder) FEntries.push_back(FAll[i]);
    ruleColors=fileColors::match(FPath,FEntries);
  }

  // Indexes represent the whole listing. Keep presentation data only for
  // recently queried cells, including accessibility and export requests.
  class Listing final : public QAbstractTableModel {
    FilePanel *owner;
    int rows=0;
    bool draft=false;
    QStandardItemModel headers;
    mutable QCache<quint64,QStandardItem> cells{2048};
  public:
    explicit Listing(FilePanel *panel):QAbstractTableModel(panel),owner(panel) {}
    int rowCount(const QModelIndex &parent={}) const override { return parent.isValid()?0:rows+int(draft); }
    // Never expose the temporary editor as an entry to file operations.
    void setDraft(bool show) {
      if (draft==show) return;
      if (show) beginInsertRows({},rows,rows);
      else beginRemoveRows({},rows,rows);
      draft=show;
      if (show) endInsertRows(); else endRemoveRows();
    }
    Qt::ItemFlags flags(const QModelIndex &idx) const override {
      return draft && idx.row()==rows ? Qt::NoItemFlags : QAbstractTableModel::flags(idx);
    }
    int columnCount(const QModelIndex &parent={}) const override { return parent.isValid()?0:headers.columnCount(); }
    void setColumnCount(int count) {
      if (columnCount()==count) return;
      owner->cancelName();
      beginResetModel();
      headers.setColumnCount(count);
      cells.clear();
      endResetModel();
    }
    void repaintNames() {
      cells.clear();
      if (rows) emit dataChanged(index(0,0),index(rows-1,0));
    }
    void replace(int count) {
      owner->cancelName();
      cells.clear();
      if (rows) {
        beginRemoveRows({},0,rows-1);
        rows=0;
        endRemoveRows();
      }
      if (count) {
        beginInsertRows({},0,count-1);
        rows=count;
        endInsertRows();
      }
    }
    void refreshColumn(int column) {
      cells.clear();
      if (rows && column<columnCount()) emit dataChanged(index(0,column),index(rows-1,column));
    }
    QVariant headerData(int section,Qt::Orientation axis,int role=Qt::DisplayRole) const override {
      return headers.headerData(section,axis,role);
    }
    bool setHeaderData(int section,Qt::Orientation axis,const QVariant &value,int role=Qt::EditRole) override {
      if (!headers.setHeaderData(section,axis,value,role)) return false;
      emit headerDataChanged(axis,section,section);
      return true;
    }
    QVariant data(const QModelIndex &idx,int role) const override {
      if (!idx.isValid() || idx.row()>=rows || idx.row()>=int(owner->FEntries.size()) ||
          idx.column()>=int(owner->FColumns.size())) return {};
      if (idx.row()==owner->folderHover && role==Qt::BackgroundRole) {
        // The source selection remains solid, even when directly adjacent.
        auto tint=owner->FView->palette().highlight().color();
        tint.setAlpha(68);
        return QBrush(tint);
      }
      const auto key=quint64(idx.row())*columnCount()+idx.column();
      auto *item=cells.object(key);
      if (!item) {
        item=owner->makeCell(owner->FEntries[idx.row()],owner->FColumns[idx.column()],idx.row());
        cells.insert(key,item);
      }
      return item->data(role);
    }
  };

  localGit::Reader git{[this] {
    auto pos=std::find(FColumns.begin(),FColumns.end(),ColGit);
    if (FRemote || pos==FColumns.end()) return;
    int index=int(pos-FColumns.begin());
    if (FSortCol==index) {
      const auto selected=selectedItems();
      sortEntries();
      renderEntries();
      if (!selected.isEmpty()) selectNames(selected);
    } else FModel->refreshColumn(index);
  }};
  void refreshGit() {
    auto pos=std::find(FColumns.begin(),FColumns.end(),ColGit);
    git.clear();
    if (FRemote || FPath.isEmpty() || pos==FColumns.end() || FView->isColumnHidden(int(pos-FColumns.begin()))) return;
    git.read(FPath);
    FModel->refreshColumn(int(pos-FColumns.begin()));
  }
  QVariantMap marks,notes;
  std::vector<int> ruleColors;
  QStandardItem *makeCell(const engine::DirEntry &e,Column c,int row) {
    QStandardItem * it = nullptr;
    switch (c)
    {
      case ColName:
        it = new QStandardItem(u8(e.name)); it->setIcon(iconFor(e));
#ifdef Q_OS_MACOS
        if (!FRemote && !e.isLink && !e.isParent && !e.isDir)
          it->setData(u8(e.name),localArtwork::Loader::PathRole);
#endif
        if (hiddenEntry(e)) it->setData(true,FileNameDelegate::Hidden);
        if (!e.isParent && (!marks.isEmpty() || !notes.isEmpty() || !ruleColors.empty())) {
          const auto name=u8(e.name);
          const auto path=QDir(FPath).filePath(name);
          const int manual=marks.value(path).toInt();
          const int rule=row<int(ruleColors.size())?ruleColors[row]:0;
          const int id=manual?manual:rule;
          if (!manual && rule) it->setData(rule,FileNameDelegate::Rule);
          QStringList hints;
          if (id>=1 && id<=5) {
            it->setData(id,FileNameDelegate::Mark);
            hints<<fileMarks::label(id);
          }
          if (notes.contains(path)) {
            it->setData(true,FileNameDelegate::Note);
            hints<<FscText::tr("Local note");
          }
          if (!hints.isEmpty()) {
            it->setData(name+" · "+hints.join(" · "),Qt::AccessibleTextRole);
            it->setToolTip(hints.join(" · "));
          }
        }
        if (e.isLink && !e.linkTarget.empty()) it->setToolTip((it->toolTip().isEmpty()?QString():it->toolTip()+" · ")+u8(e.name) + " \xE2\x86\x92 " + u8(e.linkTarget));
        break;
      case ColSize: {
        const auto name=u8(e.name);
        const auto bytes=e.isDir ? (e.isParent || e.isLink ? -1 : directoryBytes(name,true)) : qint64(e.size);
        it=new QStandardItem(bytes>=0 ? u8(engine::formatSize(bytes)) : QString());
        bool disk=false;
        if (e.isDir && bytes>=0) if (auto node=folderMeasurement(name,&disk)) {
          const bool warning=node->stale || !node->complete;
          auto info=(disk?FscText::tr("Disk usage"):FscText::tr("File size"))+" · "+node->measured.toString(Qt::ISODate);
          if (node->historical) info=FscText::tr("Earlier session")+" · "+info;
          if (warning) info=(node->stale?FscText::tr("Stale"):FscText::tr("Incomplete"))+" · "+info;
          it->setToolTip(info);
          if (warning || node->historical) it->setForeground(QColor(warning?"#d67818":"#358bea"));
          it->setText((warning?"~ ":node->historical?"◷ ":"")+it->text()+(disk?" *":""));
        }
        it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        break;
      }
      case ColType: it = new QStandardItem(typeOf(e)); break;
      case ColChanged: it = new QStandardItem(e.isParent ? QString() : formatPanelTime(e.mtimeSecs, e.mtimeHasSeconds)); break;
      case ColRights: it = new QStandardItem(u8(e.rights)); break;
      case ColOwner: it = new QStandardItem(ownerOf(e)); break;
      case ColGit: {
        const auto text=e.isParent || e.isDir?QString():git.pending()?QString("…"):git.states.value(u8(e.name)).text();
        it=new QStandardItem(text);
        it->setToolTip(text=="—"?FscText::tr("Git status unavailable"):text);
        break;
      }
      case ColGroup: it = new QStandardItem(u8(e.groupName)); break;
      case ColUsage: {
        it = new QStandardItem;
        const auto & scan=history->analysis;
        if (e.isParent || !storage::under(scan.root,FPath)) break;
        const auto node=scan.entries.constFind(storage::child(FPath,u8(e.name)));
        const auto base=scan.entries.constFind(FPath);
        const auto unit=scan.blocks ? FscText::tr("Disk usage") : FscText::tr("File size");
        it->setToolTip(unit+" · "+(node==scan.entries.cend()?scan.measured:node->measured).toString(Qt::ISODate));
        if (scan.summaries && !e.isDir) break;
        const bool known=node!=scan.entries.cend();
        const bool old=known && node->historical;
        const auto source=old ? FscText::tr("Earlier session")+" "+node->measured.toString("yyyy-MM-dd HH:mm")+" · " : QString();
        const auto amount=known ? u8(engine::formatSize(node->total)) : QString();
        if (old) it->setToolTip(source+it->toolTip());
        const bool warning=known && (node->stale || !node->complete);
        it->setData(QColor(warning?"#ea8928":old?"#358bea":"#32ad65"),storage::Bar::Tint);
        if (warning && (node->partialValue || node->stale || old)) {
          const auto state=node->stale?FscText::tr("Stale"):FscText::tr("Incomplete");
          it->setText(state+" · "+source+amount);
          if (base!=scan.entries.cend() && base->total>0 && base->total>=node->total)
            it->setData(double(node->total)/base->total,storage::Bar::WarningShare);
          it->setForeground(QColor("#d67818"));
          break;
        }
        if (scan.running && (node==scan.entries.cend() || !node->complete)) {
          it->setText(FscText::tr("Pending"));
          break;
        }
        if (node==scan.entries.cend() || !node->complete || node->stale) {
          it->setText(FscText::tr("Incomplete"));
          it->setForeground(QColor("#d67818"));
          break;
        }
        if (base==scan.entries.cend() || base->stale || !base->complete || base->historical!=old) {
          it->setText(source+amount);
          const auto scale=base!=scan.entries.cend() && base->total>0 ? base->total : scan.peak;
          if (scale>=node->total && scale) it->setData(double(node->total)/scale,storage::Bar::Ratio);
          break;
        }
        const double ratio=base->total ? double(node->total)/base->total : 0;
        it->setData(ratio,storage::Bar::Ratio);
        it->setText(source+amount+" · "+QString::number(100*ratio,'f',1)+" %");
        break;
      }
    }
    if (c==ColName && cutItem && cutItem(u8(e.name))) {
      auto font=it->font();
      font.setStrikeOut(true);
      it->setFont(font);
    }
    return it;
  }

  void renderEntries()
  {
#ifdef Q_OS_MACOS
    artwork.reset(FRemote?QString():FPath);
#endif
    // Remove only the rows (NOT clear()) so the columns, header sections and the user's column
    // widths survive a navigation. Sort arrow goes on the header text via setHeaderData.
    if (FModel->rowCount() > 0) FModel->replace(0);
    for (int i = 0; i < (int)FColumns.size(); ++i) {
      QString h = columnTitle(FColumns[i]); if (i == FSortCol) h += FSortAsc ? "  \xE2\x96\xB4" : "  \xE2\x96\xBE";
      if (FColumns[i]==ColSize)
        FModel->setHeaderData(i,Qt::Horizontal,history->analysis.blocks ?
                              "* "+FscText::tr("Disk usage") : FscText::tr("File size"),Qt::ToolTipRole);
      if (FColumns[i]==ColUsage && storage::under(history->analysis.root,FPath)) {
        h += history->analysis.blocks ? FscText::tr(" · Disk usage") : FscText::tr(" · File size");
        FModel->setHeaderData(i,Qt::Horizontal,history->analysis.measured.toString(Qt::ISODate),Qt::ToolTipRole);
      }
      FModel->setHeaderData(i, Qt::Horizontal, h);
      FModel->setHeaderData(i, Qt::Horizontal, QVariant(int((FColumns[i] == ColSize ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter)), Qt::TextAlignmentRole);
    }
    FModel->replace(int(FEntries.size()));
    if (FModel->rowCount() > 0) FView->selectRow(0);
  }

  // Keep explicit column preferences and the current selection on automatic scans.
  void revealUsage() {
    const auto col=std::find(FColumns.begin(),FColumns.end(),ColUsage);
    if (col==FColumns.end() || !QSettings().value(columnKey(ColUsage),true).toBool()) return;
    const int i=int(col-FColumns.begin());
    FView->setColumnHidden(i,false);
    if (FView->columnWidth(i)<390) FView->setColumnWidth(i,390);
  }
  void updateUsage() {
    visibleCounts.reset();
    FModel->refreshColumn(1);
    FModel->setHeaderData(1,Qt::Horizontal,history->analysis.blocks ?
                          "* "+FscText::tr("Disk usage") : FscText::tr("File size"),Qt::ToolTipRole);
    updateStatus();
    if (onStatusChanged) onStatusChanged();
    const auto column=std::find(FColumns.begin(),FColumns.end(),ColUsage);
    if (column!=FColumns.end()) FModel->refreshColumn(int(column-FColumns.begin()));
  }
  void displayUsage(bool show) {
    const auto selected=selectedItems();
    QSettings().setValue(columnKey(ColUsage),show);
    applyVisibility();
    if (show) changeSort(int(FColumns.size())-1,false);
    else { sortEntries(); renderEntries(); }
    if (!selected.isEmpty()) selectNames(selected);
  }

  void sortByColumn(int col)
  {
    if (col < 0 || col >= int(FColumns.size()) || FView->isColumnHidden(col)) return;
    changeSort(col, col != FSortCol || !FSortAsc);
  }

  void changeSort(int col, bool ascending)
  {
    const auto names = selectedItems();
    FSortCol = col;
    FSortAsc = ascending;
    QSettings settings;
    settings.setValue(layoutPrefix()+"sortColumn",int(FColumns[col]));
    settings.setValue(layoutPrefix()+"ascending",ascending);
    sortEntries();
    renderEntries();
    if (!names.isEmpty()) selectNames(names);
    updateStatus();
    if (onStatusChanged) onStatusChanged();
  }

  struct Counts {
    qint64 bytes = 0;
    int files = 0, folders = 0, unknown = 0;
    QString amount() const {
      const auto known = u8(engine::formatSize(bytes));
      if (unknown==1) return FscText::tr("%1 + 1 unknown folder").arg(known);
      return unknown ? FscText::tr("%1 + %2 unknown folders").arg(known).arg(unknown) : known;
    }
  };
  mutable std::optional<Counts> visibleCounts;
  QString statusText() const
  {
    auto add=[this](Counts &c,const engine::DirEntry &e) {
      if (e.isParent) return;
      const auto size=e.isDir?directoryBytes(u8(e.name)):qint64(e.size);
      if (e.isDir) ++c.folders; else ++c.files;
      if (size>=0) c.bytes+=size;
      else if (e.isDir) ++c.unknown;
    };
    if (!visibleCounts) {
      visibleCounts=Counts{};
      for (const auto &e:FEntries) add(*visibleCounts,e);
    }
    const auto &visible=*visibleCounts;
    Counts selected;
    if (auto *selection=FView->selectionModel())
      for (const auto &row:selection->selectedRows())
        if (row.row()>=0 && row.row()<int(FEntries.size())) add(selected,FEntries[row.row()]);
    return FscText::tr("Files %1/%2 · Folders %3/%4 · %5 of %6")
        .arg(selected.files).arg(visible.files).arg(selected.folders).arg(visible.folders)
        .arg(selected.amount(),visible.amount());
  }
  QString statusRightText() const
  {
    QStringList parts;
    if (!FFilter.isEmpty()) parts << FscText::tr("%1 filtered (%2)").arg(FFilteredCount).arg(FFilter);
    if (FHiddenCount > 0) parts << FscText::tr("%1 hidden").arg(FHiddenCount);
    return parts.join("   ");
  }
  void updateStatus() {
    FStatus->setText(statusText());
    FStatus->setToolTip(FStatus->text());
    FView->setAccessibleDescription(FStatus->text());
    FStatusRight->setText(statusRightText());
    FStatusRight->setToolTip(FStatusRight->text());
    FStatusRight->setVisible(!FStatusRight->text().isEmpty());
  }

  // Selected real files only (excludes dirs + "..").
  QStringList selectedFiles() const { return selected(false); }
  // Selected items including directories (excludes ".."); used by copy/move/delete which the
  // engine handles recursively for folders.
  QStringList selectedItems() const { return selected(true); }

  QStringList selected(bool includeDirs) const
  {
    QStringList out;
    if (!FView->selectionModel()) return out;
    const auto rows = FView->selectionModel()->selectedRows();
    for (const auto & ix : rows)
    {
      int r = ix.row();
      if (r < 0 || r >= (int)FEntries.size() || FEntries[r].isParent) continue;
      if (FEntries[r].isDir && !includeDirs) continue;
      out << u8(FEntries[r].name);
    }
    return out;
  }

  // Select (or deselect) the entries matching a WinSCP file mask (e.g. "*.txt; *.log") — Ctrl+Num+/-.
  // Directories are matched by name too when `applyToDirs` (the dialog's "Apply to directories").
  // An invalid mask selects nothing and returns false.
  bool selectByMask(const QString & mask, bool sel, bool applyToDirs = true) {
    QItemSelectionModel * sm = FView->selectionModel(); if (!sm) return false;
    std::vector<engine::DirEntry> asFiles = FEntries;     // a directory matches by its name, like a file
    for (auto & e : asFiles) e.isDir = false;
    std::vector<bool> match;
    if (!engine::matchFileMask(s8(mask), asFiles, match)) return false;
    selectRanges([&](int r){ return match[r] && (applyToDirs || !FEntries[r].isDir); },
                 sel ? QItemSelectionModel::Select : QItemSelectionModel::Deselect);
    updateStatus();
    if (onStatusChanged) onStatusChanged();
    return true;
  }
  void selectAll() {
    selectRanges([](int){return true;},QItemSelectionModel::Select);
  }
  void clearSelection() { if (FView->selectionModel()) FView->selectionModel()->clearSelection(); }
  void invertSelection() {
    selectRanges([](int){return true;},QItemSelectionModel::Toggle);
  }
  void setStatusLine(const QString & s) { FStatus->setText(s); }
  // The listing as text (name, size column, selected mark) - for scripted UI checks.
  QStringList dump() const {
    QStringList out;
    QItemSelectionModel * sm = FView->selectionModel();
    for (int r = 0; r < (int)FEntries.size(); ++r) {
      if (FEntries[r].isParent) continue;
      out << QString("%1 %2%3 | %4 | %5").arg(sm && sm->isRowSelected(r, QModelIndex()) ? "*" : " ")
               .arg(u8(FEntries[r].name), FEntries[r].isDir ? "/" : "")
               .arg(FModel->index(r, 1).data().toString())
               .arg(u8(FEntries[r].modified));
    }
    return out;
  }
  // Do the columns fit in the panel? (the last one stretches, so it counts with its default width)
  int columnsWidth() const { return FView->horizontalHeader()->length(); }
  int viewportWidth() const { return FView->viewport()->width(); }
  int horizontalOverflow() const { return FView->horizontalScrollBar()->maximum(); }
  // Column captions and every cell as shown (for scripted UI checks of the layout).
  QStringList dumpColumns() const {
    QStringList out;
    QStringList heads; for (Column c : FColumns) heads << columnTitle(c);
    out << heads.join(" | ");
    for (int r = 0; r < FModel->rowCount(); ++r) {
      QStringList cells; for (int c = 0; c < FModel->columnCount(); ++c) cells << (FModel->index(r, c).data().toString());
      out << cells.join(" | ");
    }
    return out;
  }
  QStringList recentDirs() const { return FRecent; }
  QStringList dirComboItems() const { QStringList out; for (int i = 0; i < FDirCombo->count(); ++i) out << FDirCombo->itemData(i).toString(); return out; }

  static QIcon folderIcon() {
    static QIcon ic = [] { QIcon i = QFileIconProvider().icon(QFileIconProvider::Folder); return usable(i) ? i : appIcon("folder"); }();
    return ic;
  }
  static bool usable(const QIcon & ic) { return !ic.isNull() && !ic.pixmap(16, 16).isNull(); }
  // Icon for an entry: folder for dirs, folder-with-arrow for "..", file-type icon (by extension) for
  // files, with a link mark for symbolic links. Cached per extension so listing stays fast. The
  // platform's icons are used where it has them (some Linux themes have none: own icons then).
  QIcon iconFor(const engine::DirEntry & e) const {
    static QFileIconProvider prov;
    static QIcon upIcon = appIcon("folderup");
    static QIcon genericFile = [] { QIcon i = prov.icon(QFileIconProvider::File); return usable(i) ? i : appIcon("file"); }();
    static QIcon folderLink = linkOverlayIcon(folderIcon()), fileLink = linkOverlayIcon(genericFile);
    if (e.isParent) return upIcon;
    if (e.isDir) return e.isLink ? folderLink : folderIcon();
    if (e.isLink) return fileLink;
    const auto icon=systemType::lookup(u8(e.name),FRemote).icon;
    return usable(icon)?icon:genericFile;
  }
  QString typeOf(const engine::DirEntry & e) const {
    if (e.isParent) return FscText::tr("Parent directory");
    if (e.isLink) return e.isDir ? FscText::tr("Link to folder") : FscText::tr("Symbolic link");
    if (e.isDir) return FscText::tr("File folder");
    return systemType::lookup(u8(e.name),FRemote).label;
  }
  void refresh() { FNav = true; navigate(FPath); FNav = false; }
  // Norton-style: toggle selection of the current row, then move down one.
  void toggleSelectAndAdvance() {
    int row = FView->currentIndex().row();
    if (row < 0) return;
    QItemSelectionModel * sm = FView->selectionModel();
    sm->select(QItemSelection(FModel->index(row, 0), FModel->index(row, FModel->columnCount() - 1)),
               QItemSelectionModel::Toggle);
    int next = (row + 1 < FModel->rowCount()) ? row + 1 : row;
    sm->setCurrentIndex(FModel->index(next, 0), QItemSelectionModel::NoUpdate);
    FView->scrollTo(FModel->index(next, 0));
  }
  // (the other panel follows - synchronized browsing - only if this one really moved)
  void goUp() { if (FPath == "/") return; const QString before = FPath; navigate(u8(engine::parentDir(s8(FPath)))); if (FPath != before && onLeaveDir) onLeaveDir(); }

protected:
  void changeEvent(QEvent *event) override {
    QWidget::changeEvent(event);
    if(FOperations && event->type()==QEvent::PaletteChange){
      FOperations->setPalette(palette());
      FOperations->setStyleSheet(FOperations->styleSheet());
    }
  }
  bool eventFilter(QObject * obj, QEvent * ev) override
  {
    if (linkBar && obj==FView && ev->type()==QEvent::Hide) cancelLink();
    if (linkBar && (obj==FView || linkBar->isAncestorOf(qobject_cast<QWidget*>(obj))) &&
        (ev->type()==QEvent::ShortcutOverride || ev->type()==QEvent::KeyPress)) {
      const auto key=static_cast<QKeyEvent*>(ev)->key();
      if (key==Qt::Key_Escape || key==Qt::Key_Return || key==Qt::Key_Enter) {
        if (ev->type()==QEvent::ShortcutOverride) { ev->accept(); return true; }
        if (key==Qt::Key_Escape) { cancelLink(); FView->setFocus(); }
        else linkCreate->click();
        return true;
      }
    }
    if (linkBar && obj==FView->viewport() && (ev->type()==QEvent::MouseButtonPress ||
        ev->type()==QEvent::MouseButtonRelease || ev->type()==QEvent::MouseButtonDblClick)) {
      auto *mouse=static_cast<QMouseEvent*>(ev);
      if (mouse->button()==Qt::LeftButton) {
        if (ev->type()==QEvent::MouseButtonPress) {
          const int row=FView->rowAt(mouse->pos().y());
          if (row>=0 && row<int(FEntries.size())) {
            const auto &entry=FEntries[row];
            if (!entry.isParent && !(linkHard->isChecked() && (entry.isDir || entry.isLink))) {
              const auto name=u8(entry.name);
              FView->setFocus();
              selectNames({name});
              linkPath->setText(QDir(FPath).filePath(name));
            }
          }
        }
        return true;
      }
    }
    if (linkBar && obj==FView->viewport() && ev->type()==QEvent::MouseMove &&
        static_cast<QMouseEvent*>(ev)->buttons().testFlag(Qt::LeftButton)) return true;
    if (obj==nameField) {
      if (ev->type()==QEvent::FocusOut && nameField->property("editingPermissions").toBool()) return false;
      if (ev->type()==QEvent::FocusOut || ev->type()==QEvent::Hide) finishName(false);
      else if (ev->type()==QEvent::KeyPress || ev->type()==QEvent::ShortcutOverride) {
        auto *key=static_cast<QKeyEvent*>(ev);
        if (ev->type()==QEvent::ShortcutOverride) { ev->accept(); return true; }
        if (key->key()==Qt::Key_Escape) { finishName(true); return true; }
        if (renamingFile && (key->key()==Qt::Key_Tab || key->key()==Qt::Key_Backtab) &&
            !(key->modifiers() & ~Qt::ShiftModifier)) {
          if (!key->isAutoRepeat()) confirmName(key->key()==Qt::Key_Backtab || key->modifiers().testFlag(Qt::ShiftModifier)?-1:1);
          return true;
        }
        if (key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter) {
          if (!key->isAutoRepeat()) confirmName();
          return true;
        }
      }
      return false;
    }
    if (obj==FView && (ev->type()==QEvent::FocusOut || ev->type()==QEvent::KeyPress))
      resetRenameClick();
    if (obj==FView->viewport() && (ev->type()==QEvent::MouseButtonPress ||
        ev->type()==QEvent::MouseButtonRelease || ev->type()==QEvent::MouseButtonDblClick)) {
      auto *mouse=static_cast<QMouseEvent*>(ev);
      trackRenameClick(mouse);
      if (mouse->button()==Qt::BackButton || mouse->button()==Qt::ForwardButton) {
        if (ev->type()!=QEvent::MouseButtonRelease) {
          if (mouse->button()==Qt::BackButton) goBack(); else goForward();
        }
        return true;
      }
    }
    if(obj==FOperations && (ev->type()==QEvent::Resize || ev->type()==QEvent::LayoutRequest || ev->type()==QEvent::Show)){
      auto layout=static_cast<QHBoxLayout*>(FOperations->layout());
      const auto a=layout->itemAt(0)->sizeHint(),b=layout->itemAt(1)->sizeHint();
      const bool wrap=FOperations->width()<a.width()+b.width()+5;
      layout->setDirection(wrap?QBoxLayout::TopToBottom:QBoxLayout::LeftToRight);
      int height=wrap?a.height()+b.height()+3:qMax(a.height(),b.height())+2;
      if(FOperations->minimumHeight()!=height) FOperations->setFixedHeight(height);
      FOperations->setMinimumWidth(qMax(a.width(),b.width())+4);
    }
    if (obj==quick) {
      if (ev->type()==QEvent::FocusIn) activateSelf();
      if (ev->type()==QEvent::KeyPress && static_cast<QKeyEvent*>(ev)->key()==Qt::Key_Escape) {
        quick->clear();
        FView->setFocus();
        return true;
      }
      return false;
    }
    if (ev->type() == QEvent::FocusIn && onActivated) onActivated();
    if (ev->type() == QEvent::KeyPress)
    {
      auto * ke = static_cast<QKeyEvent *>(ev);
      if (obj == FView && FView->hasFocus()) {
        if (ke->key()==Qt::Key_Escape && !quick->text().isEmpty()) { quick->clear(); return true; }
        if (onClipboardCopy && (shortcuts::matches("copyFiles",ke,QKeySequence::Copy) || shortcuts::matches("cutFiles",ke,QKeySequence::Cut))) {
          if (!ke->isAutoRepeat()) onClipboardCopy(shortcuts::matches("cutFiles",ke,QKeySequence::Cut));
          return true;
        }
        if (onClipboardPaste && shortcuts::matches("pasteFiles",ke,QKeySequence::Paste)) {
          if (!ke->isAutoRepeat()) onClipboardPaste();
          return true;
        }
      }
      if (shortcuts::saved.contains("parent") ? shortcuts::keys("parent",shortcuts::saved).contains(QKeySequence(ke->keyCombination())) : ke->key() == Qt::Key_Backspace) { goUp(); return true; }
      if (ke->key() == Qt::Key_Tab && !ke->modifiers() && onSwitchPanel && (!otherPane || otherPane->isVisible())) { onSwitchPanel(); return true; }
      if (ke->key() == Qt::Key_Return || ke->key() == Qt::Key_Enter)
      { activate(FView->currentIndex().row()); return true; }
      if (shortcuts::matches("selectAll",ke,QKeySequence::SelectAll)) { selectAll(); return true; }   // never the ".." row
    }
    // --- drag & drop between panels ---
    if (obj == FView->viewport())
    {
      static const char * kFmt = "application/x-winscp-files";
      if (ev->type()==QEvent::DragLeave) restoreHover();
      if (s_dragSource && s_dragSource->window()==window() &&
          (ev->type()==QEvent::DragEnter || ev->type()==QEvent::DragMove || ev->type()==QEvent::Drop)) {
        auto *drop=static_cast<QDropEvent*>(ev);
        const bool handled=folderRowDrop(drop);
        // Keep receiving moves across the source list until the pointer reaches a folder.
        if (ev->type()==QEvent::DragEnter && (handled ? !drop->isAccepted() : s_dragSource==this)) {
          drop->setDropAction(Qt::IgnoreAction);
          drop->accept();
          return true;
        }
        if (handled || s_dragSource==this) {
          if (!handled) drop->ignore();
          return true;
        }
      }
      if (ev->type() == QEvent::MouseButtonPress)
      {
        auto * me = static_cast<QMouseEvent *>(ev);
        if (me->button() == Qt::LeftButton)
        {
          FDragStart = me->pos();
          const auto index = FView->indexAt(FDragStart);
          // Snapshot before QTableView handles the press and changes the selection.
          FDragItems.clear();
          if (index.isValid() && me->modifiers() == Qt::NoModifier &&
              FView->selectionModel()->isSelected(index))
            FDragItems = selectedItems();
        }
      }
      else if (ev->type() == QEvent::MouseButtonRelease && !s_dragSource) FDragItems.clear();
      else if (ev->type() == QEvent::MouseMove)
      {
        auto * me = static_cast<QMouseEvent *>(ev);
        if ((me->buttons() & Qt::LeftButton) &&
            (me->pos() - FDragStart).manhattanLength() >= QApplication::startDragDistance() &&
            FView->indexAt(FDragStart).isValid())
        {
          resetRenameClick();
          const int row=FView->rowAt(FDragStart.y());
          if (row<0 || row>=int(FEntries.size()) || FEntries[row].isParent) return false;
          if (FDragItems.isEmpty()) FDragItems = selectedItems();
          if (FDragItems.isEmpty()) return false;
          selectNames(FDragItems);
          dragStartVersion=listingRequest;
          s_dragSource = this;
          if (onDragging) onDragging(true);
#ifdef FREESCP_SYNC_TEST
          if (testDrag) {
            testDrag();
            finishHover();
            s_dragSource = nullptr;
            FDragItems.clear();
            if (onDragging) onDragging(false);
            return true;
          }
#endif
          auto &nativeDrag=FRemote ? onPromiseDrag : onLocalDrag;
          if (nativeDrag) {
            auto end = [self=QPointer<FilePanel>(this)] {
              finishHover();
              s_dragSource = nullptr;
              if (!self) return;
              self->FDragItems.clear();
              if (self->onDragging) self->onDragging(false);
            };
            if (!nativeDrag(FDragItems, end)) end();
            return true;
          }
          auto * mime = new QMimeData; mime->setData(kFmt, "1");   // inter-panel marker
          // Also expose the files as URLs so they can be dropped on Finder/Nautilus (drag OUT).
          // Local: real paths (free). Remote: download the selected files to a temp dir first.
          QList<QUrl> urls;
          QStringList selFiles = FRemote ? selectedFiles() : FDragItems;
          if (!FRemote) {
            for (const QString & f : selFiles) urls << QUrl::fromLocalFile(FPath + "/" + f);
          } else if (!sessionList && !selFiles.isEmpty() && !gTransferRunning.load()) {
            QString tmp = privateTempDir("dragout");
            QGuiApplication::setOverrideCursor(Qt::BusyCursor);
            for (const QString & f : selFiles) {
              std::string err;
              if (engine::downloadFromRemote(engine::joinPath(s8(FPath), s8(f)), s8(tmp), &err, true))
                urls << QUrl::fromLocalFile(tmp + "/" + f);
            }
            QGuiApplication::restoreOverrideCursor();
          }
          if (!urls.isEmpty()) mime->setUrls(urls);
          auto * drag = new QDrag(this); drag->setMimeData(mime);
          drag->exec(Qt::CopyAction | Qt::MoveAction,Qt::CopyAction);
          finishHover();
          s_dragSource = nullptr;
          if (onDragging) onDragging(false);
          FDragItems.clear();
          drag->deleteLater();
          return true;
        }
      }
      else if (ev->type() == QEvent::DragEnter || ev->type() == QEvent::DragMove)
      {
        auto * de = static_cast<QDragMoveEvent *>(ev);
        bool internal = s_dragSource && s_dragSource->window() == window() && s_dragSource != this && (s_dragSource->onPromiseDrag || s_dragSource->onLocalDrag || de->mimeData()->hasFormat(kFmt));
        bool external = !sessionList && !s_dragSource && de->mimeData()->hasUrls();
        if (internal || external) { de->setDropAction(Qt::CopyAction); de->accept(); return true; }
      }
      else if (ev->type() == QEvent::Drop)
      {
        auto * de = static_cast<QDropEvent *>(ev);
        if (s_dragSource && s_dragSource->window() == window() && s_dragSource != this && (s_dragSource->onPromiseDrag || s_dragSource->onLocalDrag || de->mimeData()->hasFormat(kFmt)))
        { FilePanel * src = s_dragSource; if (onDropFiles) onDropFiles(src, src->FDragItems); de->setDropAction(Qt::CopyAction); de->accept(); return true; }
        if (!sessionList && !s_dragSource && de->mimeData()->hasUrls())   // external (Finder) -> import the local files into this panel
        {
          QStringList paths;
          for (const QUrl & u : de->mimeData()->urls()) if (u.isLocalFile() && !u.toLocalFile().isEmpty()) paths << QDir::cleanPath(u.toLocalFile());
          if (!paths.isEmpty() && onDropExternal && de->possibleActions().testFlag(Qt::CopyAction)) { onDropExternal(this, paths); de->setDropAction(Qt::CopyAction); de->accept(); return true; }
        }
      }
    }
    return false;
  }

private:
  QVBoxLayout *linkSlot=nullptr;
  QWidget *linkBar=nullptr;
  QLineEdit *linkPath=nullptr;
  QCheckBox *linkHard=nullptr;
  QPushButton *linkCreate=nullptr;
  void cancelLink() {
    if (!linkBar) return;
    auto *bar=linkBar;
    linkBar=nullptr;
    bar->hide();
    bar->deleteLater();
  }
  QLineEdit *nameField=nullptr;
  QPersistentModelIndex nameIndex;
  NameCommit nameCommit;
  bool renamingFile=false, pendingSort=false;
  void finishName(bool focus) {
    const bool reorder=pendingSort && nameIndex.isValid();
    const auto last=reorder?u8(FEntries.at(nameIndex.row()).name):QString();
    cancelName();
    if (focus) FView->setFocus();
    if (reorder) {
      if (focus) refresh();
      else applyFilters();
      selectNames({last});
    }
  }
  void positionName() {
    if (!nameField || !nameIndex.isValid()) return;
    auto rect=FView->visualRect(nameIndex);
    rect.setWidth(qMax(rect.width(),120));
    nameField->setGeometry(rect);
  }
  void cancelName() {
    if (!nameField) return;
    auto *field=nameField;
    nameField=nullptr;
    nameCommit={};
    renamingFile=pendingSort=false;
    field->removeEventFilter(this);
    field->hide();
    field->deleteLater();
    FModel->setDraft(false);
  }
  void confirmName(int step=0) {
    if (!nameIndex.isValid() || !nameCommit) { cancelName(); return; }
    auto *field=nameField;
    const auto text=field->text();
    const auto commit=nameCommit; // refreshing the model may destroy the active callback
    const auto error=text.trimmed().isEmpty() || text=="." || text==".." || text.contains('/') || text.contains(QChar::Null)
      ? FscText::tr("Invalid name") : commit(text);
    if (field!=nameField || !nameIndex.isValid()) return;
    if (!error.isEmpty()) {
      QToolTip::showText(field->mapToGlobal(field->rect().bottomLeft()),error.toHtmlEscaped(),field);
      field->selectAll();
      return;
    }
    if (!renamingFile) { finishName(true); return; }
    int row=nameIndex.row();
    // Keep the current projection stable until the sequence ends.
    if (u8(FEntries[row].name)!=text) {
      FAll[visibleOrder[row]].name=FEntries[row].name=s8(text);
      pendingSort=true;
      FModel->repaintNames();
    }
    if (!step) { finishName(true); return; }
    do {
      row+=step;
      if (row<0 || row>=int(FEntries.size())) { finishName(true); return; }
    } while (FEntries[row].isDir || FEntries[row].isParent);
    const auto next=u8(FEntries[row].name);
    const auto path=QDir(FPath).filePath(next);
    const auto request=listingRequest;
    const bool present=FRemote ? engine::remoteFilePresent(s8(path)) :
      (QFileInfo(path).isFile() || QFileInfo(path).isSymLink());
    if (field!=nameField || !nameIndex.isValid() || request!=listingRequest || !field->hasFocus()) return;
    if (!present) { pendingSort=true; finishName(true); return; }
    nameIndex=FModel->index(row,nameIndex.column());
    selectNames({next});
    positionName();
    field->setText(next);
    field->setSelection(0,stemLength(next));
  }
  struct NameClick {
    QPersistentModelIndex index;
    quint64 time=0;
  } renameClick, renamePress;

  void resetRenameClick() { renameClick={}; renamePress={}; }
  void trackRenameClick(QMouseEvent *event) {
    const auto index=FView->indexAt(event->pos());
    if (!onRename || event->button()!=Qt::LeftButton || event->modifiers()!=Qt::NoModifier ||
        event->type()==QEvent::MouseButtonDblClick || !index.isValid() ||
        index.row()>=int(FEntries.size()) || FColumns[index.column()]!=ColName || FEntries[index.row()].isParent) {
      resetRenameClick();
      return;
    }
    auto *selection=FView->selectionModel();
    if (event->type()==QEvent::MouseButtonPress) {
      if (selection->selectedRows().size()>1) { resetRenameClick(); return; }
      renamePress={QPersistentModelIndex(index),event->timestamp()};
      return;
    }
    const auto press=renamePress;
    renamePress={};
    if (press.index!=index || !selection->isSelected(index) || selection->selectedRows().size()!=1 ||
        (event->pos()-FDragStart).manhattanLength()>=QApplication::startDragDistance()) {
      resetRenameClick();
      return;
    }
    const auto interval=quint64(QApplication::doubleClickInterval());
    const auto elapsed=press.time-renameClick.time;
    if (renameClick.index==index && elapsed>interval && elapsed<=interval+1000) {
      renameClick={};
      // Let the view finish its release before opening the editor.
      QTimer::singleShot(0,this,[this,press] {
        if (press.index.isValid() && FView->hasFocus() && FView->selectionModel()->isSelected(press.index) &&
            FView->selectionModel()->selectedRows().size()==1 && onRename) onRename();
      });
    } else renameClick=press;
  }

  static constexpr int CurrentDirectoryDrop=-2; // preview without highlighting a row
  static inline QPointer<FilePanel> hoverOwner;
  std::vector<engine::DirEntry> hoverOriginal;
  QString hoverPath;
  quint64 hoverTicket=0;
  const engine::DirEntry *dragEntry(const QString &name) const {
    if (hoverPath.isEmpty()) return entryNamed(name);
    for (const auto &item:hoverOriginal) if (u8(item.name)==name) return &item;
    return nullptr;
  }
  void restoreHover() {
    clearFolderDrop();
    if (hoverOwner==this) hoverOwner=nullptr;
    if (hoverPath.isEmpty()) return;
    hoverPath.clear();
    FAll=std::move(hoverOriginal);
    FCaption->setPath(FPath);
    applyFilters();
    restoreSelection();
  }
  static void finishHover() {
    if (hoverOwner) hoverOwner->restoreHover();
  }
  void watchFolder(QString dir,int row) {
    if (!QSettings().value("drag/openFolders",true).toBool()) return;
    if (hoverOwner!=this) finishHover();
    hoverOwner=this;
    const auto token=++hoverTicket;
    const QPointer<FilePanel> src=s_dragSource;
    auto current=[this,src,token,row,session=spaceSession] {
      return src && src==s_dragSource && hoverOwner==this && hoverTicket==token &&
        isVisible() && src->isVisible() && !gTransferRunning.load() && row==folderHover &&
        dragRows==rowRevision && dragListing==listingRequest && session==spaceSession &&
        src->dragStartVersion==src->listingRequest;
    };
    QTimer::singleShot(700,Qt::PreciseTimer,this,[this,current,dir] {
      if (!current() || engine::insideEngine() || !FCaption->dropFolder(dir,false,false)) return;
      std::string error;
      if (!FRemote && (!QFileInfo(dir).isDir() || QFileInfo(dir).isSymLink() || !QDir(dir).isReadable())) return;
      auto listing=FRemote?(sessionList?sessionList(dir,&error):engine::listRemoteDir(s8(dir),&error,true)):
        engine::listLocalDir(s8(dir));
#ifdef FREESCP_SYNC_TEST
      if (testHoverRead) testHoverRead();
#endif
      if (!error.empty() || !current()) return;
      // Give pending leave, drop and cancellation events priority over a late listing.
      QTimer::singleShot(0,this,[this,current,dir,listing=std::move(listing)]() mutable {
        if (!current()) return;
        if (hoverPath.isEmpty()) {
          saveSelection();
          hoverOriginal=std::move(FAll);
        }
        hoverPath=dir;
        FAll=std::move(listing);
        FCaption->setPath(dir);
        applyFilters();
        FView->scrollToTop();
        dragRows=rowRevision;
        folderHover=CurrentDirectoryDrop;
      });
    });
  }
  void clearFolderDrop() {
    ++hoverTicket;
    if (folderHover==-1) return;
    const int row=folderHover;
    folderHover=-1;
    if (row>=0) FView->viewport()->repaint(0,FView->rowViewportPosition(row),FView->viewport()->width(),FView->rowHeight(row));
    QToolTip::hideText();
  }

  bool folderRowDrop(QDropEvent *event) {
    const bool commit=event->type()==QEvent::Drop;
    const auto pos=event->position().toPoint();
    const int row=FView->rowAt(pos.y());
    if (event->type()==QEvent::DragEnter) {
      dragListing=listingRequest;
      dragRows=rowRevision;
    }
    // Consume a stale drop, even if a refresh has turned the row into empty space.
    if (s_dragSource->dragStartVersion!=s_dragSource->listingRequest ||
        dragListing!=listingRequest || dragRows!=rowRevision ||
        (commit && folderHover>=0 && folderHover!=row)) {
      clearFolderDrop();
      event->ignore();
      return true;
    }
    const auto *entry=row>=0 && row<int(FEntries.size()) ? &FEntries[row] : nullptr;
    const bool current=(commit && !hoverPath.isEmpty() && folderHover==CurrentDirectoryDrop) ||
      ((tabDrop || s_dragSource!=this || !hoverPath.isEmpty()) && (!entry || (!entry->isDir && !entry->isParent && !entry->isLink)));
    if (!entry && !current) {
      clearFolderDrop();
      return false;
    }
    const auto action=folderDrag::action(event);
    const auto name=entry ? u8(entry->name) : QString();
    const bool folder=entry && entry->isDir && !entry->isLink && !name.isEmpty() &&
                      name!="." && name!=".." && !name.contains('/');
    const auto base=hoverPath.isEmpty()?FPath:hoverPath;
    const auto dest=current ? base : entry->isParent ? u8(engine::parentDir(s8(base))) :
                    folder ? QDir(base).filePath(name) : QString();
    const int hover=current ? CurrentDirectoryDrop : row;
    if (commit && !hoverPath.isEmpty() && folderHover==hover) {
      restoreHover();
      folderHover=CurrentDirectoryDrop;
    }
    if (dest.isEmpty() || (!current && dest==base) || action==Qt::IgnoreAction ||
        (commit && folderHover!=hover && !(base!=FPath && folderHover==CurrentDirectoryDrop)) || !FCaption->dropFolder(dest,action==Qt::MoveAction,commit)) {
      clearFolderDrop();
      event->ignore();
    } else {
      event->setDropAction(action);
      event->accept();
      if (commit) clearFolderDrop();
      else {
        if (folderHover!=hover) {
          clearFolderDrop();
          folderHover=hover;
          if (folder && !current) watchFolder(dest,row);
          // AppKit runs a nested tracking loop during a native drag.
          if (!current) FView->viewport()->repaint(0,FView->rowViewportPosition(row),FView->viewport()->width(),FView->rowHeight(row));
        }
        folderDrag::hint(FView->viewport(),pos,dest,action);
      }
    }
    return true;
  }

  void activateSelf() { if (onActivated) onActivated(); }

  void activate(int row)
  {
    if (row < 0 || row >= static_cast<int>(FEntries.size())) return;
    const auto & e = FEntries[static_cast<size_t>(row)];
    if (!e.isDir) { if (onFileOpen) onFileOpen(); return; }
    if (e.isParent) { goUp(); }
    else { QString nm = u8(e.name); const QString before = FPath; navigate(u8(engine::joinPath(s8(FPath), e.name))); if (FPath != before && onEnterDir) onEnterDir(nm); }
  }

  // The Owner column: the owner alone (the group has its own column, as in WinSCP's uvOwner / uvGroup).
  static QString ownerOf(const engine::DirEntry & e) { return u8(e.ownerName.empty() ? e.owner : e.ownerName); }

  static QString columnTitle(Column c)
  {
    switch (c) { case ColName: return FscText::tr("Name"); case ColSize: return FscText::tr("Size"); case ColType: return FscText::tr("Type");
                 case ColChanged: return FscText::tr("Changed"); case ColRights: return FscText::tr("Rights"); case ColOwner: return FscText::tr("Owner"); case ColGroup: return FscText::tr("Group"); case ColUsage: return FscText::tr("Storage share"); case ColGit: return "Git"; }
    return QString();
  }
  static int defaultWidth(Column c)
  {
    switch (c) { case ColName: return 180; case ColSize: return 72; case ColType: return 118;
                 case ColChanged: return qMax(132, panelTimeWidth()); case ColRights: return 80; case ColOwner: return 66; case ColGroup: return 60; case ColUsage: return 178; case ColGit: return 210; }
    return 80;
  }
  void fitColumn(int col) {
    auto *header=FView->horizontalHeader();
    if (FConfiguring || col<0 || col>=int(FColumns.size()) || header->isSectionHidden(col)) return;
    const auto kind=FColumns[col];
    const auto label=FModel->headerData(col,Qt::Horizontal).toString();
    const int heading=qMax(header->sectionSizeHint(col),header->fontMetrics().horizontalAdvance(label)+24);
    const int limit=qMin(header->maximumSectionSize(),qMax(heading,FView->viewport()->width()*7/10));
    int width=heading;
    const auto fm=FView->fontMetrics();
    for (int row=0;row<int(FEntries.size()) && width<limit;++row) {
      const auto &entry=FEntries[row];
      int extra=12;
      QString value;
      if (kind==ColName) {
        value=u8(entry.name);
        extra+=FView->iconSize().width()+6;
        const auto path=QDir(FPath).filePath(value);
        if (marks.contains(path) || (row<int(ruleColors.size()) && ruleColors[row])) extra+=16;
        if (notes.contains(path)) extra+=16;
      } else {
        const auto index=FModel->index(row,col);
        value=index.data().toString();
        if (!index.data(Qt::DecorationRole).isNull()) extra+=FView->iconSize().width()+6;
      }
      width=qMax(width,fm.horizontalAdvance(value)+extra);
    }
    header->resizeSection(col,qMin(width,limit));
  }
  // WinSCP's default columns: local = Name, Size, Type, Changed; remote = Name, Size, Changed, Rights, Owner, Group.
  void configureColumns()
  {
    FConfiguring = true;
    FColumns = FRemote ? std::vector<Column>{ ColName, ColSize, ColChanged, ColRights, ColOwner, ColGroup }
                       : std::vector<Column>{ ColName, ColSize, ColType, ColChanged };
    FModel->replace(0);
    if (!usageBar) usageBar=new storage::Bar(FView);
    if (usageColumn>=0) FView->setItemDelegateForColumn(usageColumn,nullptr);
    if (!FRemote) FColumns.push_back(ColGit);
    usageColumn=int(FColumns.size());
    FColumns.push_back(ColUsage);
    FView->setItemDelegateForColumn(usageColumn,usageBar);
    FModel->setColumnCount((int)FColumns.size());
    for (int i=0; i<int(FColumns.size()); ++i) {
      FModel->setHeaderData(i, Qt::Horizontal, columnTitle(FColumns[i]));
      FView->horizontalHeader()->setSectionResizeMode(i, QHeaderView::Interactive);
    }
    loadView();
  }
  QString viewScope,customLayout;
  QString layoutPrefix() const {
    if (!customLayout.isEmpty()) return customLayout;
    return FRemote ? "panel/remote/" : "panel/local/";
  }
  QString folderPrefix() const {
    const auto id=QCryptographicHash::hash(viewScope.toUtf8()+'\0'+FPath.toUtf8(),QCryptographicHash::Sha256);
    return "folderViews/"+QString::fromLatin1(id.toHex())+"/";
  }
  void saveView() {
    if (viewScope.isEmpty() || FPath.isEmpty()) return;
    auto *header=FView->horizontalHeader();
    const auto previous=layoutPrefix();
    customLayout=folderPrefix();
    QSettings settings;
    QStringList order;
    for (int i=0;i<header->count();++i) {
      const auto col=FColumns[i];
      order<<QString::number(FColumns[header->logicalIndex(i)]);
      const auto width="width"+QString::number(col);
      const bool visible=!header->isSectionHidden(i);
      settings.setValue(customLayout+width,visible?header->sectionSize(i):
                        settings.value(previous+width,defaultWidth(col)).toInt());
      settings.setValue(columnKey(col),visible);
    }
    settings.setValue(customLayout+"order",order);
    settings.setValue(customLayout+"sortColumn",int(FColumns[FSortCol]));
    settings.setValue(customLayout+"ascending",FSortAsc);
    settings.setValue(customLayout+"saved",true);
  }
  void loadView() {
    QSettings settings;
    const auto column = settings.value(layoutPrefix()+"sortColumn",int(ColName)).toInt();
    auto pos = std::find(FColumns.begin(),FColumns.end(),column);
    FSortCol = pos == FColumns.end() ? 0 : int(pos-FColumns.begin());
    FSortAsc = pos == FColumns.end() || settings.value(layoutPrefix()+"ascending",true).toBool();
    restoreLayout();
  }

  void restoreLayout() {
    FConfiguring = true;
    auto * header = FView->horizontalHeader();
    QSettings settings;
    QStringList ids;
    for (auto c : FColumns) ids << QString::number(c);
    const auto order = settings.value(layoutPrefix()+"order").toStringList();
    QStringList restored;
    for (const auto & id : order) if (ids.contains(id) && !restored.contains(id)) restored << id;
    for (const auto & id : ids) if (!restored.contains(id)) restored << id;
    for (int v=0; v<restored.size(); ++v) {
      const int i = ids.indexOf(restored[v]);
      header->moveSection(header->visualIndex(i),v);
      const int w = settings.value(layoutPrefix()+"width"+ids[i],defaultWidth(FColumns[i])).toInt();
      header->showSection(i);
      header->resizeSection(i,qBound(30,w,1200));
    }
    applyVisibility();
  }

  QString columnKey(Column col) const {
    return layoutPrefix()+"visible"+QString::number(col);
  }

  void applyVisibility() {
    FConfiguring = true;
    QSettings settings;
    for (int i=0; i<int(FColumns.size()); ++i)
      FView->setColumnHidden(i,FColumns[i]!=ColName && !settings.value(columnKey(FColumns[i]),FColumns[i]!=ColUsage && FColumns[i]!=ColGit).toBool());
    refreshGit();
    FConfiguring = false;
    if (FView->isColumnHidden(FSortCol)) changeSort(0,true);
  }

  static bool hiddenEntry(const engine::DirEntry & e) {
    return !e.isParent && !e.name.empty() && e.name[0] == '.';
  }

  // FAll -> FEntries: drop hidden files (when not shown) and the entries the filter excludes.
  std::vector<size_t> visibleOrder;
  void applyFilters()
  {
    visibleCounts.reset();
    visibleOrder.clear(); visibleOrder.reserve(FAll.size()); FHiddenCount = 0; FFilteredCount = 0;
    std::vector<bool> match;
    engine::matchFileMask(s8(FFilter), FAll, match);
    for (size_t i = 0; i < FAll.size(); ++i)
    {
      const engine::DirEntry & e = FAll[i];
      if (hiddenEntry(e) && !gShowHidden) { ++FHiddenCount; continue; }
      if (!e.isParent && !match[i]) { ++FFilteredCount; continue; }
      if (!e.isParent && !history->quick.isEmpty() &&
          !u8(e.name).contains(history->quick,Qt::CaseInsensitive)) continue;
      visibleOrder.push_back(i);
    }
    sortEntries();
    FDirs = 0; FFiles = 0;
    for (const auto & e : FEntries) { if (e.isParent) continue; if (e.isDir) ++FDirs; else ++FFiles; }
    hits->setText(FscText::tr("Matches: %1").arg(FFiles+FDirs));
    renderEntries();
    if (onBrowse) onBrowse();
  }

  //--- recent directories (per local side / per remote session label; persisted) ---
  QString recentKey() const { return FRemote ? "recent/remote/" + QString(FLabel).replace('/', '_') : QString("recent/local"); }
  void loadRecent() { FRecent = QSettings().value(recentKey()).toStringList(); }
  void addRecent(const QString & p)
  {
    std::vector<std::string> v; for (const QString & r : FRecent) v.push_back(s8(r));
    panellogic::pushRecent(v, s8(p), 15);
    QStringList out; for (const std::string & r : v) out << u8(r);
    if (out == FRecent) return;
    FRecent = out;
    QSettings().setValue(recentKey(), FRecent);
  }
  // The drop-down: the path from the root down to the current directory, then the recent directories.
  void fillDirCombo()
  {
    FDirCombo->blockSignals(true);
    FDirCombo->clear();
    const std::vector<panellogic::PathStep> steps = panellogic::pathHierarchy(s8(FPath));
    for (size_t i = 0; i < steps.size(); ++i)
      FDirCombo->addItem(i + 1 == steps.size() ? appIcon("opendir") : folderIcon(), QString(int(i) * 2, ' ') + u8(steps[i].label), u8(steps[i].path));
    const int current = FDirCombo->count() - 1;
    bool first = true;
    for (const QString & r : FRecent)
    {
      if (r == FPath) continue;
      if (first) { FDirCombo->insertSeparator(FDirCombo->count()); first = false; }
      FDirCombo->addItem(appIcon("back"), r, r);
    }
    FDirCombo->setCurrentIndex(current);
    FDirCombo->blockSignals(false);
  }
  void updateNavButtons() { FBackBtn->setEnabled(history->index > 0); FFwdBtn->setEnabled(history->index + 1 < history->paths.size()); }

  QLineEdit *quick=new QLineEdit;
  QLabel *hits=new QLabel;
  QLabel *protection;
  PathCaption * FCaption;
  QComboBox * FDirCombo;
  QToolButton * FBackBtn, * FFwdBtn, * FFilterBtn, * FTreeBtn, * FTransferBtn;
  QToolButton * FNewLinkBtn = nullptr;
  QWidget * FOperations = nullptr;
  int folderHover=-1;
  quint64 rowRevision=0,dragRows=0,dragListing=0;
  QTableView * FView;
  Listing * FModel;
  QLabel * FStatus, * FStatusRight, * FSpace;
  std::weak_ptr<Navigation> listedHistory;
  bool listedRemote=false;
  int FListedSession = 0, spaceOwner = 0;
  unsigned long long spaceGeneration = 0;
  void requestSpace(bool readable) {
    const auto generation = ++spaceGeneration;
    const auto unavailable = FscText::tr("Not available");
    FSpace->setText(unavailable);
    if (!readable) return;
    const auto path = FPath;
    const int id = !FRemote ? 0 : spaceSession ? spaceSession : engine::activeSessionId();
    spaceOwner = id;
    if (FRemote && (!id || movingTab)) return;
    QTimer::singleShot(id ? 450 : 0,this,[this,generation,id,path,unavailable] {
      if (generation!=spaceGeneration) return;
      auto probe = id ? engine::spaceProbe(id,s8(path)) : engine::SpaceProbe();
      if (id && !probe) { if (spaceMeasured) spaceMeasured(path,-1,0,{}); return; }
      auto available=std::make_shared<qint64>(-1);
      struct Capacity { qint64 bytes=0; QString basis; };
      auto capacity=std::make_shared<Capacity>();
      auto task = std::make_shared<std::packaged_task<QString()>>([probe,path,unavailable,available,capacity] {
        qint64 free = -1, total = 0;
        if (probe) {
          engine::SpaceInfo info;
          if (!probe(info)) return unavailable;
          capacity->basis=info.totalForUser>0?"quota":"device";
          free = info.unusedForUser;
          total = info.totalForUser > 0 ? info.totalForUser : info.total;
        } else {
          QStorageInfo disk(path);
          if (!disk.isValid() || !disk.isReady()) return unavailable;
          capacity->basis=QCryptographicHash::hash(disk.device()+'\0'+disk.rootPath().toUtf8(),QCryptographicHash::Sha256).toHex();
          free = disk.bytesAvailable();
          total = disk.bytesTotal();
        }
        if (free < 0) return unavailable;
        capacity->bytes=total;
        *available=free;
        const auto amount = u8(engine::formatSize(free));
        return total > 0 ? FscText::tr("%1 free of %2").arg(amount,u8(engine::formatSize(total))) :
                           FscText::tr("%1 free").arg(amount);
      });
      auto result = task->get_future().share();
      if (!spaceWorkers().tryStart([task] { (*task)(); })) return;
      auto * poll = new QTimer(this);
      connect(poll,&QTimer::timeout,this,[this,generation,poll,result,available,capacity,path,attempts=0]() mutable {
        if (generation==spaceGeneration && ++attempts<100) {
          if (result.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
          try { FSpace->setText(result.get()); } catch (...) {}
          if (spaceMeasured) spaceMeasured(path,*available,capacity->bytes,capacity->basis);
        } else if (generation==spaceGeneration && spaceMeasured) {
          spaceMeasured(path,-1,0,{});
        }
        poll->stop();
        poll->deleteLater();
      });
      poll->start(50);
    });
  }
  QTreeView * FTree = nullptr;
  QStandardItemModel * FTreeModel = nullptr;
  bool FTreePopulating = false;
  bool explorerTree=false, previousTree=false;
  QString FPath, FLabel, FFilter;
  bool FRemote = false;
  bool FActive = false;
  quint64 listingRequest=0;
  bool FNav = false;
  bool FConfiguring = false;
  int FDirs = 0, FFiles = 0, FHiddenCount = 0, FFilteredCount = 0;
  int FSortCol = 0; bool FSortAsc = true;
  QPoint FDragStart;
  QStringList FDragItems;
  QStringList FRecent;
  storage::Bar * usageBar=nullptr;
  int usageColumn=-1;
  std::vector<Column> FColumns;
  std::vector<engine::DirEntry> FAll;       // the directory as listed
  std::vector<engine::DirEntry> FEntries;   // what the panel shows (after hidden files + filter), sorted
  QString FListedPath;
};

#endif
