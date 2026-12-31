//---------------------------------------------------------------------------
// logindialog.cpp — see logindialog.h.
//
// Login dialog, faithful to WinSCP: a sites tree on the left, a "Session" form on the right (File
// protocol, Encryption, Host name + Port, User name, Password, Private key) and an "Advanced..."
// dialog for what WinSCP keeps under Advanced Site Settings: Connection (FTP passive mode),
// Proxy and SSH Tunnel.
//---------------------------------------------------------------------------
#include "production.h"
#include "jumpeditor.h"
#include "handbook.h"
#include "portable.h"
#include <QScreen>
#include <QSplitter>
#include <QScrollArea>
#include <QScopedValueRollback>
#include "translations.h"
#include "shortcuts.h"
#include "logindialog.h"
#include "cloudstorage.h"
#include "folderstyle.h"
#include "smartfolders.h"
#include "sitesearch.h"
#include "sitebackup.h"
#include "sitemerge.h"
#include "folderdefaults.h"
#include "recentsites.h"
#include "connectiontest.h"
#include "remotefolderpicker.h"
#include "syncdialog.h"
#include "transferdialog.h"
#include "uicommon.h"
#include <QRadioButton>
#include "icons.h"
#include "iconsizes.h"
#include "secrets.h"
#include "keychain.h"

#include <QCheckBox>
#include <QCryptographicHash>
#include <QThread>
#include <QComboBox>
#include <QApplication>
#include <QAbstractItemView>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDropEvent>
#include <QDrag>
#include <QMimeData>
#include <QPointer>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHash>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMap>
#include <tuple>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <limits>
#include <QTabWidget>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QHeaderView>
#include <QPlainTextEdit>
#include <QUuid>
#include <QVBoxLayout>
#include <functional>

namespace {

constexpr int kSiteTypeRole = Qt::UserRole + 1;
constexpr int kHostRole = Qt::UserRole + 3;
constexpr int kExpandedRole = Qt::UserRole + 4;
constexpr int kSiteItem = 1;
constexpr int kFolderItem = 2;
constexpr int kFavorites = 3;

// Protocol <-> combo index (the index is also what saved sites store as "protocol").
const engine::Protocol kProtocols[] = { engine::Protocol::Sftp, engine::Protocol::Scp, engine::Protocol::Ftp,
                                        engine::Protocol::WebDav, engine::Protocol::S3, engine::Protocol::Rclone };
int protocolIndex(engine::Protocol p)
{
  for (int i = 0; i < 6; ++i) if (kProtocols[i] == p) return i;
  return 0;
}
bool isSsh(engine::Protocol p) { return p == engine::Protocol::Sftp || p == engine::Protocol::Scp; }

int defaultPort(engine::Protocol p, bool tls, bool ftpExplicit)
{
  switch (p)
  {
    case engine::Protocol::Ftp:    return (tls && !ftpExplicit) ? 990 : 21;
    case engine::Protocol::WebDav: return tls ? 443 : 80;
    case engine::Protocol::Rclone: return 0;
    case engine::Protocol::S3:     return tls ? 443 : 80;
    default:                       return 22;
  }
}
int defaultProxyPort(int method) { return (method == 3) ? 80 : 1080; }

// A small "file path + browse" row.
QWidget * keyRow(QWidget * dlg, QLineEdit * edit)
{
  auto * row = new QWidget;
  auto * lay = new QHBoxLayout(row);
  lay->setContentsMargins(0, 0, 0, 0);
  auto * btn = new QToolButton; btn->setAccessibleName(FscText::tr("Choose private key")); btn->setText(FscText::tr("\xE2\x80\xA6"));
  lay->addWidget(edit, 1); lay->addWidget(btn);
  QObject::connect(btn, &QToolButton::clicked, dlg, [dlg, edit] {
    QString f = QFileDialog::getOpenFileName(dlg, "Select SSH private key", QDir::homePath() + "/.ssh");
    if (!f.isEmpty()) edit->setText(f);
  });
  return row;
}

class SitesTree final : public QTreeWidget
{
  bool filtering = false;
  bool filteringSelection = false;

  QList<QTreeWidgetItem *> matches()
  {
    QList<QTreeWidgetItem *> result;
    QSet<QString> seen;
    for (QTreeWidgetItemIterator it(this); *it; ++it) {
      if ((*it)->isHidden() || (*it)->data(0, kSiteTypeRole).toInt() != kSiteItem) continue;
      const auto name = (*it)->data(0, Qt::UserRole).toString();
      if (!seen.contains(name)) result.append(*it);
      seen.insert(name);
    }
    return result;
  }

  void reveal(QTreeWidgetItem * item)
  {
    for (auto * p = item ? item->parent() : nullptr; p; p = p->parent()) p->setExpanded(true);
    setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect);
    if (item) scrollToItem(item);
  }

public:
  using QTreeWidget::QTreeWidget;
  std::function<void()> afterDrop;
  std::function<void(const QStringList &, QTreeWidgetItem *)> moveSites;
  std::function<void()> login;

  QStringList selectedSites() const
  {
    QStringList names;
    for (auto * item : selectedItems())
      if (item->data(0, kSiteTypeRole).toInt() == kSiteItem)
        names.append(item->data(0, Qt::UserRole).toString());
    names.removeDuplicates();
    return names;
  }

  void pruneSelection()
  {
    if (filteringSelection) return;
    filteringSelection = true;
    const auto items = selectedItems();
    for (auto * item : items)
    {
      bool visible = !item->isHidden();
      for (auto * p = item->parent(); p; p = p->parent())
        visible = visible && p->isExpanded() && !p->isHidden();
      if (!visible || (items.size() > 1 && item->data(0, kSiteTypeRole).toInt() != kSiteItem))
        item->setSelected(false);
    }
    const auto remaining = selectedItems();
    if (!remaining.isEmpty() && !remaining.contains(currentItem()))
      setCurrentItem(remaining.first(), 0, QItemSelectionModel::NoUpdate);
    filteringSelection = false;
  }

  QLabel *feedback=nullptr;
  void filterSites(const QString & text)
  {
    const QString query = text.trimmed();
    const bool active = !query.isEmpty();
    const siteSearch::Filter filter(query);
    if (!active && !filtering) return;
    const auto previous = selectedItems();
    filteringSelection = true;
    // Hide folders first, then reveal the full path of each match.
    for (QTreeWidgetItemIterator it(this); *it; ++it) {
      auto * item = *it;
      const int type = item->data(0, kSiteTypeRole).toInt();
      if (type == kFolderItem || type == kFavorites) {
        if (!filtering) item->setData(0, kExpandedRole, item->isExpanded());
        item->setHidden(active);
        if (!active) item->setExpanded(item->data(0, kExpandedRole).toBool());
        continue;
      }
      const bool match = type == kSiteItem && filter.accepts(item,item->data(0,kHostRole).toString());
      item->setHidden(active && !match);
      if (active && match) for (auto * p = item->parent(); p; p = p->parent()) {
        p->setHidden(false);
        p->setExpanded(true);
      }
    }
    if (feedback) {
      feedback->setText(filter.valid?FscText::tr("No matching connections"):FscText::tr("Invalid search filter"));
      feedback->setVisible(active && matches().isEmpty());
    }
    filtering = active;
    filteringSelection = false;
    for (auto * item : previous) if (item->isHidden()) item->setSelected(false);
    pruneSelection();
    if (previous.size() < 2 || selectedItems().isEmpty())
      reveal(active ? matches().value(0) : topLevelItem(0));
  }

protected:
  bool eventFilter(QObject * watched, QEvent * event) override
  {
    if (event->type() == QEvent::KeyPress && qobject_cast<QLineEdit *>(watched)) {
      const int key = static_cast<QKeyEvent *>(event)->key();
      if (filtering && key==Qt::Key_Escape) {
        qobject_cast<QLineEdit*>(watched)->clear();
        return true;
      }
      if (key == Qt::Key_Down || key == Qt::Key_Up) {
        const auto rows = matches();
        if (!rows.isEmpty()) {
          reveal(key == Qt::Key_Down ? rows.first() : rows.last());
          setFocus(Qt::OtherFocusReason);
        }
        return true;
      }
      if (filtering && (key == Qt::Key_Return || key == Qt::Key_Enter)) {
        if (currentItem() && currentItem()->data(0, kSiteTypeRole).toInt() == kSiteItem) login();
        return true;
      }
    }
    return QTreeWidget::eventFilter(watched, event);
  }

  void keyPressEvent(QKeyEvent * event) override
  {
    const int key = event->key();
    if (filtering && (key == Qt::Key_Up || key == Qt::Key_Down)) {
      const auto rows = matches();
      if (!rows.isEmpty()) {
        const int next = rows.indexOf(currentItem()) + (key == Qt::Key_Down ? 1 : -1);
        reveal(rows.at(qBound(0, next, int(rows.size()) - 1)));
      }
      return;
    }
    if (key == Qt::Key_Return || key == Qt::Key_Enter) {
      auto * item = currentItem();
      if (item && item->data(0, kSiteTypeRole).toInt() == kSiteItem) login();
      else if (item && item->data(0, kSiteTypeRole).toInt() == kFolderItem) item->setExpanded(!item->isExpanded());
      return;
    }
    QTreeWidget::keyPressEvent(event);
  }

  // A multi-site move updates only folder assignments. Keep Qt's default internal
  // move (including its source-row deletion) for single items and folders.
  mutable QPointer<QMimeData> batch;
  QMimeData * mimeData(const QList<QTreeWidgetItem *> & items) const override
  {
    if (items.size() < 2) return QTreeWidget::mimeData(items);
    batch = new QMimeData;
    batch->setData("application/x-freescp-sites", "internal");
    return batch;
  }

  void startDrag(Qt::DropActions actions) override
  {
    if (selectedItems().size() > 1 && selectedSites().size() == 1) return;
    if (selectedSites().size() < 2) return QTreeWidget::startDrag(actions);
    QDrag drag(this);
    drag.setMimeData(mimeData(selectedItems()));
    drag.exec(Qt::MoveAction);
  }

  bool batchDrop(QDropEvent * event)
  {
    if (!batch || (event->mimeData() != batch && event->source() != this)) return false;
    auto * target = itemAt(event->position().toPoint());
    if (!target || target->data(0, kSiteTypeRole).toInt() == kFolderItem || target == topLevelItem(0))
    {
      event->setDropAction(Qt::MoveAction);
      event->accept();
      if (event->type() == QEvent::Drop)
        moveSites(selectedSites(), target == topLevelItem(0) ? nullptr : target);
    }
    else event->ignore();
    return true;
  }

  void dragEnterEvent(QDragEnterEvent * event) override
  {
    if (batch && (event->mimeData() == batch || event->source() == this)) event->acceptProposedAction();
    else QTreeWidget::dragEnterEvent(event);
  }

  void dragMoveEvent(QDragMoveEvent * event) override
  {
    if (!batchDrop(event)) QTreeWidget::dragMoveEvent(event);
  }

  void dropEvent(QDropEvent * event) override
  {
    if (batchDrop(event)) return;
    QTreeWidget::dropEvent(event);
    if (afterDrop) afterDrop();
  }
};

// Grow only the outer editor. Spin boxes and editable combos own their inner line edits.
static void roomierFields(QWidget *page)
{
  for (auto *field:page->findChildren<QWidget*>()) {
    if (qobject_cast<QLineEdit*>(field)) {
      if (qobject_cast<QAbstractSpinBox*>(field->parentWidget()) ||
          qobject_cast<QComboBox*>(field->parentWidget())) continue;
    } else if (!qobject_cast<QAbstractSpinBox*>(field) && !qobject_cast<QComboBox*>(field)) continue;
    field->ensurePolished();
    field->setFixedHeight(field->sizeHint().height()+3);
    if (auto *line=qobject_cast<QLineEdit*>(field)) {
      if (!line->placeholderText().isEmpty())
        line->setMinimumWidth(line->fontMetrics().horizontalAdvance(line->placeholderText())+14);
    }
#ifdef Q_OS_MACOS
    // Cocoa paints a fixed-height bezel even when the combo itself grows.
    if (qobject_cast<QComboBox*>(field) && QApplication::platformName()=="cocoa") {
      field->setStyleSheet("QComboBox { margin:5px 2px; border:1px solid palette(mid);"
          "border-radius:5px; background:palette(button); padding:0 5px; }"
          "QComboBox:focus { border:2px solid palette(highlight); }");
    }
#endif
  }
}

// Advanced site settings. Edits the advanced members of `o` in place; returns true on OK.
bool validStorageRoot(const QString &path)
{
  return path.isEmpty() || (path.startsWith('/') && !path.contains(QChar::Null) &&
      !path.contains('\n') && !path.contains('\r') && !path.split('/').contains("..") &&
      path.toUtf8().size()<=8192);
}

bool showAdvancedDialog(QWidget * parent, engine::ConnectOptions & o,
                        std::function<bool(engine::ConnectOptions &)> credentials={})
{
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Advanced Site Settings"));
  d.resize(540, 520);
  auto * outer = new QVBoxLayout(&d);
  auto * tabs = new QTabWidget;
  outer->addWidget(tabs, 1);

  auto addPage=[&](QWidget *body,const QString &title) {
    auto *area=new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    for (auto *form:body->findChildren<QFormLayout*>()) {
      form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
      form->setRowWrapPolicy(QFormLayout::WrapLongRows);
    }
    area->setWidget(body);
    tabs->addTab(area,title);
    roomierFields(body);
  };

  //--- Connection ---
  auto * conTab = new QWidget; auto * conLay = new QVBoxLayout(conTab);
  auto * cbPassive = new QCheckBox(FscText::tr("&Passive mode (FTP)"));
  cbPassive->setChecked(o.ftpPassive);
  cbPassive->setEnabled(o.protocol == engine::Protocol::Ftp);
  auto * conHint = new QLabel(o.protocol == engine::Protocol::Ftp
    ? "In passive mode the client opens the data connections. Turn it off only for servers that "
      "require active mode (the server then connects back to this computer)."
    : "Passive mode applies to the FTP protocol only.");
  conHint->setWordWrap(true); conHint->setStyleSheet("color: gray;");
  auto * cbCrLf = new QCheckBox(FscText::tr("Server uses CR/&LF line endings (Windows server)"));
  cbCrLf->setChecked(o.serverCrLf);
  cbCrLf->setEnabled(isSsh(o.protocol));
  auto * crlfHint = new QLabel(FscText::tr("Used by text-mode transfers over SFTP and SCP to convert line endings. "
                               "Leave it off for Unix servers."));
  crlfHint->setWordWrap(true); crlfHint->setStyleSheet("color: gray;");
  auto * utfRow = new QHBoxLayout;
  auto * utfCombo = new QComboBox; utfCombo->addItems({ FscText::tr("Auto"), FscText::tr("On"), FscText::tr("Off") });
  utfCombo->setCurrentIndex(qBound(0, o.utf8Names, 2));
  auto * utfLabel = new QLabel(FscText::tr("&UTF-8 encoding for filenames:")); utfLabel->setBuddy(utfCombo);
  utfRow->addWidget(utfLabel); utfRow->addWidget(utfCombo); utfRow->addStretch(1);
  auto * utfHint = new QLabel(FscText::tr("Choose On if file names with accents or non-Latin characters look wrong or cannot "
                              "be transferred (typically SCP, or FTP servers that do not announce UTF-8)."));
  utfHint->setWordWrap(true); utfHint->setStyleSheet("color: gray;");
  conLay->addWidget(cbPassive); conLay->addWidget(conHint);
  conLay->addSpacing(8);
  conLay->addWidget(cbCrLf); conLay->addWidget(crlfHint);
  conLay->addSpacing(8);
  conLay->addLayout(utfRow); conLay->addWidget(utfHint);
  // Timeouts and keepalives, as on WinSCP's Connection page
  auto * toBox = new QGroupBox(FscText::tr("Timeouts"));
  auto * toRow = new QHBoxLayout(toBox);
  auto * toSpin = new QSpinBox; toSpin->setObjectName("timeout"); toSpin->setRange(5, 6000); toSpin->setValue(qBound(5, o.timeout, 6000));
  auto * toLabel = new QLabel(FscText::tr("Server &response timeout:")); toLabel->setBuddy(toSpin);
  toRow->addWidget(toLabel); toRow->addWidget(toSpin); toRow->addWidget(new QLabel(FscText::tr("seconds"))); toRow->addStretch(1);
  const bool ftp = (o.protocol == engine::Protocol::Ftp);
  const bool keepalives = ftp || isSsh(o.protocol);   // WinSCP has none for WebDAV / S3
  auto * kaBox = new QGroupBox(FscText::tr("Keepalives"));
  auto * kaLay = new QVBoxLayout(kaBox);
  auto * kaOff = new QRadioButton(FscText::tr("&Off")); kaOff->setObjectName("pingOff");
  auto * kaOne = new QRadioButton(ftp ? "Executing &dummy protocol commands" : "Sending of &null SSH packets");
  kaOne->setObjectName(ftp ? "pingDummy" : "pingNull");
  auto * kaTwo = new QRadioButton(ftp ? "&And additionally reading the current directory" : "Executing &dummy protocol commands");
  kaTwo->setObjectName(ftp ? "pingList" : "pingDummy");
  const int kaType = ftp ? o.ftpPingType : o.pingType;
  (kaType == 1 ? kaOne : kaType == 2 ? kaTwo : kaOff)->setChecked(true);
  auto * kaSpin = new QSpinBox; kaSpin->setObjectName("pingInterval"); kaSpin->setRange(1, 3600);
  kaSpin->setValue(qBound(1, ftp ? o.ftpPingInterval : o.pingInterval, 3600));
  auto * kaRow = new QHBoxLayout;
  auto * kaLabel = new QLabel(FscText::tr("Seconds &between keepalives:")); kaLabel->setBuddy(kaSpin);
  kaRow->addWidget(kaLabel); kaRow->addWidget(kaSpin); kaRow->addStretch(1);
  kaLay->addWidget(kaOff); kaLay->addWidget(kaOne); kaLay->addWidget(kaTwo); kaLay->addLayout(kaRow);
  auto syncKa = [=] { kaSpin->setEnabled(!kaOff->isChecked()); kaLabel->setEnabled(!kaOff->isChecked()); };
  syncKa();
  QObject::connect(kaOff, &QRadioButton::toggled, &d, syncKa);
  kaBox->setVisible(keepalives);
  conLay->addSpacing(8); conLay->addWidget(toBox); conLay->addWidget(kaBox); conLay->addStretch(1);
  addPage(conTab, FscText::tr("Connection"));

  // Only the engine interprets server timestamps. The panels and previews
  // consume the converted time without an additional per-view adjustment.
  const bool offset = ftp || o.protocol == engine::Protocol::Scp;
  auto * detect = new QCheckBox(FscText::tr("Detect the time difference automatically"));
  detect->setObjectName("detectTime");
  detect->setChecked(o.detectServerOffset);
  auto * sign = new QComboBox;
  sign->setObjectName("timeSign");
  sign->addItems({FscText::tr("Add"), FscText::tr("Subtract")});
  auto * hours = new QSpinBox;
  hours->setObjectName("timeHours");
  hours->setRange(0, 23);
  hours->setSuffix(FscText::tr(" h"));
  auto * minutes = new QSpinBox;
  minutes->setObjectName("timeMinutes");
  minutes->setRange(0, 59);
  minutes->setSuffix(FscText::tr(" min"));
  const int delta = qBound(-1439, o.serverOffsetMinutes, 1439);
  sign->setCurrentIndex(delta < 0);
  hours->setValue(qAbs(delta) / 60);
  minutes->setValue(qAbs(delta) % 60);
  auto * seasonal = new QCheckBox(FscText::tr("Adjust for daylight saving time at the file date"));
  seasonal->setObjectName("seasonalTime");
  seasonal->setChecked(o.adjustDst);
  auto * clockPage = new QWidget(tabs);
  auto * clockLayout = new QVBoxLayout(clockPage);
  auto * correction = new QWidget;
  auto * row = new QHBoxLayout(correction);
  row->setContentsMargins(0, 0, 0, 0);
  row->addWidget(sign);
  row->addWidget(hours);
  row->addWidget(minutes);
  row->addStretch();
  auto * note = new QLabel(ftp ? FscText::tr("Only local FTP listing times are corrected. UTC timestamps remain unchanged.")
      : o.protocol == engine::Protocol::Scp ? FscText::tr("Correct the server clock in SCP listings. The daylight saving option applies to Unix timestamps.")
      : FscText::tr("SFTP reports Unix timestamps. No manual clock offset is needed."));
  note->setWordWrap(true);
  clockLayout->addWidget(note);
  clockLayout->addWidget(detect);
  clockLayout->addWidget(correction);
  clockLayout->addWidget(seasonal);
  detect->setVisible(ftp);
  correction->setVisible(offset);
  seasonal->setVisible(isSsh(o.protocol));
  correction->setEnabled(!ftp || !detect->isChecked());
  QObject::connect(detect, &QCheckBox::toggled, correction, &QWidget::setDisabled);
  auto * resetTime = new QPushButton(FscText::tr("Reset time settings"));
  resetTime->setObjectName("resetTime");
  QObject::connect(resetTime, &QPushButton::clicked, clockPage, [=] {
    if (ftp) detect->setChecked(true);
    sign->setCurrentIndex(0);
    hours->setValue(0);
    minutes->setValue(0);
    seasonal->setChecked(true);
  });
  clockLayout->addWidget(resetTime, 0, Qt::AlignLeft);
  clockLayout->addStretch();
  //--- Proxy ---
  auto * pxTab = new QWidget; auto * pxForm = new QFormLayout(pxTab);
  auto * pxType = new QComboBox; pxType->addItems({ FscText::tr("None"), "SOCKS4", "SOCKS5", "HTTP" });
  pxType->setObjectName("proxyMethod");
  if (isSsh(o.protocol) || o.proxyMethod>=4)
    pxType->addItems({FscText::tr("Telnet proxy"),FscText::tr("Local program")});
  pxType->setCurrentIndex(o.proxyMethod);
  auto *pxExceptions=new QLineEdit(u8(o.proxyExceptions));
  pxExceptions->setObjectName("proxyExceptions");
  pxExceptions->setPlaceholderText(FscText::tr("Exact host names, separated by commas"));
  auto *pxLocal=new QCheckBox(FscText::tr("Use the proxy for local SSH targets"));
  pxLocal->setObjectName("proxyLocalhost");
  pxLocal->setChecked(o.proxyLocalhost);
  auto *program=new QLineEdit(u8(o.proxyProgram));
  program->setObjectName("proxyProgram");
  auto *approve=new QCheckBox(FscText::tr("Allow FreeSCP to run this program for this profile"));
  approve->setObjectName("approveProxy");
  approve->setChecked(o.proxyProgramApproved);
  QObject::connect(program,&QLineEdit::textChanged,approve,[approve]{ approve->setChecked(false); });
  auto * pxHost = new QLineEdit(u8(o.proxyHost)); pxHost->setPlaceholderText(FscText::tr("proxy host name"));
  auto * pxPort = new QSpinBox; pxPort->setRange(1, 65535);
  pxPort->setValue(o.proxyPort > 0 ? o.proxyPort : defaultProxyPort(o.proxyMethod));
  auto * pxUser = new QLineEdit(u8(o.proxyUser));
  auto * pxPass = new QLineEdit(u8(o.proxyPassword)); pxPass->setEchoMode(QLineEdit::Password);
  pxForm->addRow(FscText::tr("Proxy &type:"), pxType);
  pxForm->addRow(FscText::tr("Proxy &host name:"), pxHost);
  pxForm->addRow(FscText::tr("Po&rt number:"), pxPort);
  pxForm->addRow(FscText::tr("&User name:"), pxUser);
  pxForm->addRow(FscText::tr("Pass&word:"), pxPass);
  pxForm->addRow(FscText::tr("Connect directly to"),pxExceptions);
  pxForm->addRow(pxLocal);
  pxForm->addRow(FscText::tr("Absolute program path"),program);
  pxForm->addRow(approve);
  auto *pxHint=new QLabel;
  pxHint->setWordWrap(true);
  pxForm->addRow(pxHint);
  auto syncProxy = [=] {
    const int method=pxType->currentIndex();
    const bool remote=method>0 && method<5;
    pxHost->setEnabled(remote);
    pxPort->setEnabled(remote);
    pxUser->setEnabled(remote && method<4);
    pxPass->setEnabled(remote && method<4);
    pxExceptions->setEnabled(method>0);
    pxLocal->setEnabled(method>0 && isSsh(o.protocol));
    pxForm->labelForField(program)->setVisible(method==5);
    program->setVisible(method==5);
    approve->setVisible(method==5);
    pxHint->setText(method==5 ? FscText::tr("Only allow trusted executables. The program receives the host and port as separate arguments and uses standard input and output. No shell is started.") :
                    method==4 ? FscText::tr("Sends connect HOST PORT followed by a newline. No proxy credentials are sent.") :
                    FscText::tr("Local SSH targets normally bypass the proxy."));
  };
  QObject::connect(pxType, &QComboBox::currentIndexChanged, &d, [=](int i) {
    // follow the type's usual port unless the user chose their own
    if (pxPort->value() == 1080 || pxPort->value() == 80) pxPort->setValue(defaultProxyPort(i));
    syncProxy();
  });
  syncProxy();
  addPage(pxTab, FscText::tr("Proxy"));

  //--- SSH tunnel ---
  auto * tnTab = new QWidget; auto * tnForm = new QFormLayout(tnTab);
  auto * tnOn = new QCheckBox(FscText::tr("&Connect through SSH tunnel"));
  tnOn->setChecked(o.tunnel);
  auto * tnHost = new QLineEdit(u8(o.tunnelHost)); tnHost->setPlaceholderText(FscText::tr("SSH server to tunnel through (jump host)"));
  auto * tnPort = new QSpinBox; tnPort->setRange(1, 65535); tnPort->setValue(o.tunnelPort > 0 ? o.tunnelPort : 22);
  auto * tnUser = new QLineEdit(u8(o.tunnelUser));
  auto * tnPass = new QLineEdit(u8(o.tunnelPassword)); tnPass->setEchoMode(QLineEdit::Password);
  tnPass->setPlaceholderText(FscText::tr("password (or key passphrase)"));
  auto * tnKey = new QLineEdit(u8(o.tunnelKeyFile)); tnKey->setPlaceholderText(FscText::tr("(optional) SSH private key"));
  auto * tnKeyRow = keyRow(&d, tnKey);
  tnForm->addRow(tnOn);
  tnForm->addRow(FscText::tr("&Host name:"), tnHost);
  tnForm->addRow(FscText::tr("Po&rt number:"), tnPort);
  tnForm->addRow(FscText::tr("&User name:"), tnUser);
  tnForm->addRow(FscText::tr("Pass&word:"), tnPass);
  tnForm->addRow(FscText::tr("Private &key:"), tnKeyRow);
  auto * tnHint = new QLabel(FscText::tr("The session is opened from the tunnel's SSH server: the host name on the Login "
                             "dialog is resolved and reached from there. FTP data connections cannot be tunnelled."));
  tnHint->setWordWrap(true); tnHint->setStyleSheet("color: gray;");
  tnForm->addRow(tnHint);
  auto jumps=o.jumps;
  auto *chain=new QPushButton;
  auto label=[&]{chain->setText(FscText::tr("SSH jump servers")+" ("+QString::number(jumps.size())+")");};
  label();
  tnForm->addRow(chain);
  QObject::connect(chain,&QPushButton::clicked,&d,[&] {
    jumpRoute::Editor editor(&d,jumps);
    if (editor.exec()==QDialog::Accepted) {jumps=editor.entries;label();}
  });
  auto syncTunnel = [=] {
    bool on = tnOn->isChecked();
    for (QWidget * w : { (QWidget *)tnHost, (QWidget *)tnPort, (QWidget *)tnUser, (QWidget *)tnPass, tnKeyRow }) w->setEnabled(on);
  };
  QObject::connect(tnOn, &QCheckBox::toggled, &d, [=](bool) { syncTunnel(); });
  syncTunnel();
  addPage(tnTab, FscText::tr("Tunnel"));

  //--- Authentication (SSH) ---
  auto * auTab = new QWidget; auto * auLay = new QVBoxLayout(auTab);
  auto *ticket = new QCheckBox(FscText::tr("Use only a Kerberos ticket (GSSAPI)"));
  ticket->setObjectName("kerberos");
  ticket->setChecked(o.kerberos && isSsh(o.protocol));
  const bool supported = engine::kerberosAvailable();
  ticket->setEnabled(isSsh(o.protocol) && (supported || ticket->isChecked()));
  auto *ticketInfo = new QLabel(supported
    ? FscText::tr("Direct SFTP or SCP only. Passwords, keys and agent settings are ignored. Tickets are never forwarded.")
    : FscText::tr("System GSSAPI is missing or disabled in this build. Turn off Kerberos to use another method."));
  ticketInfo->setWordWrap(true);
  auLay->addWidget(ticket);
  auLay->addWidget(ticketInfo);
  QObject::connect(ticket, &QCheckBox::toggled, &d, [=](bool checked) {
    if (!supported && !checked) ticket->setEnabled(false);
  });
  auto * cbAgent = new QCheckBox(FscText::tr("Attempt authentication using the SSH &agent")); cbAgent->setObjectName("useAgent");
  cbAgent->setChecked(o.useAgent);
  // also for the other protocols when they go through an SSH tunnel: the jump host is an SSH login
  cbAgent->setEnabled(isSsh(o.protocol) || tnOn->isChecked());
  QObject::connect(tnOn, &QCheckBox::toggled, &d, [=](bool on) { cbAgent->setEnabled(isSsh(o.protocol) || on); });
  const QString agSock = u8(engine::agentSocket());
  auto * auState = new QLabel(engine::agentAvailable() ? FscText::tr("An agent is running: ") + agSock
    : agSock.isEmpty() ? FscText::tr("No agent found: the SSH_AUTH_SOCK environment variable is not set. "
                                 "You can enter the agent's socket in Preferences > Security.")
    : FscText::tr("No agent found at %1. You can enter the agent's socket in Preferences > Security.").arg(agSock));
  auState->setObjectName("agentState"); auState->setWordWrap(true);
  auto *forwardAgent=new QCheckBox(FscText::tr("Forward the SSH agent to this server"));
  forwardAgent->setObjectName("forwardAgent");
  auto *risk=new QLabel(FscText::tr("Only enable for a trusted server. During this session it can request signatures "
                                  "from your agent using any available key, even if you selected one key for login. "
                                  "Available for direct SFTP and SCP sessions only."));
  risk->setObjectName("forwardRisk");
  risk->setWordWrap(true);
  auLay->addWidget(risk);
  auLay->addWidget(forwardAgent);
  forwardAgent->setEnabled(isSsh(o.protocol) && !tnOn->isChecked());
  forwardAgent->setChecked(o.forwardAgent && forwardAgent->isEnabled());
  QObject::connect(tnOn,&QCheckBox::toggled,&d,[=](bool tunnel) {
    if (tunnel) forwardAgent->setChecked(false);
    forwardAgent->setEnabled(!tunnel && isSsh(o.protocol));
  });
  auto * auHint = new QLabel(FscText::tr("For SFTP and SCP sites, and for the SSH tunnel of any site. The keys held by the agent are "
                             "tried before the private key file and the password. If the agent holds many keys and the server gives up "
                             "(\"Too many authentication failures\"), enter the public key file (.pub) of the key "
                             "to use as the site's private key: only that key is then requested from the agent."));
  auHint->setWordWrap(true); auHint->setStyleSheet("color: gray;");
  auLay->addWidget(cbAgent); auLay->addWidget(auState);
  auState->setTextFormat(Qt::PlainText);
  auto *identities=new QComboBox(auTab);
  identities->setObjectName("agentKeys");
  identities->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  auto *refreshKeys=new QPushButton(FscText::tr("Refresh agent keys"),auTab);
  refreshKeys->setObjectName("agentRefresh");
  auto fingerprint=[](const QString &id) {
    return QString("SHA256:")+QString::fromLatin1(QCryptographicHash::hash(
      QByteArray::fromBase64(id.toLatin1()),QCryptographicHash::Sha256).toBase64(QByteArray::OmitTrailingEquals));
  };
  auto fillKeys=[=](const QString &selected,const std::vector<engine::AgentKey> &keys,bool queried) {
    identities->clear();
    identities->addItem(FscText::tr("Automatic selection"),QString());
    for (const auto &key : keys) {
      const auto id=u8(key.identity);
      identities->addItem(u8(key.type)+"  "+fingerprint(id)+"  "+u8(key.comment).simplified().left(100),id);
    }
    if (identities->findData(selected)<0) {
      identities->addItem(fingerprint(selected),selected);
      if (queried) auState->setText(FscText::tr("Selected key missing. Choose another key, refresh or cancel."));
    }
    identities->setCurrentIndex(identities->findData(selected));
  };
  fillKeys(u8(o.agentIdentity),{},false);
  if (isSsh(o.protocol)) {
    auLay->addWidget(identities);
    auLay->addWidget(refreshKeys);
    identities->setEnabled(o.useAgent);
    refreshKeys->setEnabled(o.useAgent);
    QObject::connect(cbAgent,&QCheckBox::toggled,identities,&QWidget::setEnabled);
    QObject::connect(cbAgent,&QCheckBox::toggled,refreshKeys,&QWidget::setEnabled);
    QObject::connect(refreshKeys,&QPushButton::clicked,&d,[=,&d] {
      cbAgent->setEnabled(false);
      identities->setEnabled(false);
      refreshKeys->setEnabled(false);
      auState->setText(FscText::tr("Reading agent keys…"));
      auto keys=std::make_shared<std::vector<engine::AgentKey>>();
      auto ok=std::make_shared<bool>(false);
      auto *thread=QThread::create([keys,ok] { *ok=engine::agentKeys(*keys); });
      QObject::connect(thread,&QThread::finished,thread,&QObject::deleteLater);
      QObject::connect(thread,&QThread::finished,&d,[=] {
        cbAgent->setEnabled(true);
        identities->setEnabled(true);
        refreshKeys->setEnabled(true);
        auState->setText(!*ok ? FscText::tr("Agent unavailable. Check the socket and refresh or cancel.") :
                         keys->empty() ? FscText::tr("No keys in the agent.") : agSock);
        fillKeys(identities->currentData().toString(),*keys,*ok);
      });
      thread->start();
    });
  } else {
    identities->hide();
    refreshKeys->hide();
  }
  auLay->addSpacing(8); auLay->addWidget(auHint); auLay->addStretch(1);
  addPage(auTab, FscText::tr("Authentication"));

  //--- Directories (WinSCP: Environment > Directories) ---
  auto * drTab = new QWidget; auto * drLay = new QVBoxLayout(drTab);
  auto * drForm = new QFormLayout;
  auto * drRemote = new QLineEdit(u8(o.remoteDir)); drRemote->setObjectName("remoteDir");
  drRemote->setPlaceholderText(FscText::tr("(home directory)"));
  auto * drLocal = new QLineEdit(u8(o.localDir)); drLocal->setObjectName("localDir");
  drLocal->setPlaceholderText(FscText::tr("(unchanged)"));
  auto * drLocalRow = new QWidget; auto * drLocalLay = new QHBoxLayout(drLocalRow);
  drLocalLay->setContentsMargins(0, 0, 0, 0);
  auto * drBrowse = new QToolButton; drBrowse->setAccessibleName(FscText::tr("Local directory")); drBrowse->setText(FscText::tr("\xE2\x80\xA6"));
  drLocalLay->addWidget(drLocal, 1); drLocalLay->addWidget(drBrowse);
  QObject::connect(drBrowse, &QToolButton::clicked, &d, [&d, drLocal] {
    QString f = QFileDialog::getExistingDirectory(&d, FscText::tr("Select local directory"),
                                                  drLocal->text().isEmpty() ? QDir::homePath() : drLocal->text());
    if (!f.isEmpty()) drLocal->setText(f);
  });
  drForm->addRow(FscText::tr("&Remote directory:"), drRemote);
  drForm->addRow(FscText::tr("&Local directory:"), drLocalRow);
  auto * drHint = new QLabel(FscText::tr("The directories the panels open when the session connects."));
  drHint->setWordWrap(true); drHint->setStyleSheet("color: gray;");
  drLay->addLayout(drForm);
  drLay->addWidget(drHint);
  auto *refreshBox=new QGroupBox(FscText::tr("Remote storage analysis"));
  auto *refreshLayout=new QFormLayout(refreshBox);
  auto *refresh=new QCheckBox(FscText::tr("Refresh when connecting"));
  refresh->setObjectName("refreshStorageOnOpen");
  refresh->setChecked(o.refreshStorageOnOpen);
  auto *scope=new QLineEdit(u8(o.storageRoot));
  scope->setObjectName("storageRoot");
  scope->setPlaceholderText(FscText::tr("Remote folder shown on opening"));
  scope->setClearButtonEnabled(true);
  auto *age=new QSpinBox;
  age->setObjectName("storageAgeHours");
  age->setRange(1,std::numeric_limits<int>::max());
  age->setValue(o.storageAgeHours);
  age->setEnabled(refresh->isChecked());
  QObject::connect(refresh,&QCheckBox::toggled,age,&QWidget::setEnabled);
  refreshLayout->addRow(refresh);
  auto *scopeRow=new QHBoxLayout;
  scopeRow->addWidget(scope,1);
  auto *browse=new QPushButton(FscText::tr("Browse…"));
  browse->setObjectName("browseStorageRoot");
  browse->setAutoDefault(false);
  scopeRow->addWidget(browse);
  auto *scopeLabel=new QLabel(FscText::tr("Start analysis in:"));
  scopeLabel->setBuddy(scope);
  refreshLayout->addRow(scopeLabel,scopeRow);
  QObject::connect(browse,&QPushButton::clicked,&d,[&] {
    auto options=o;
    if (options.host.empty()) { appMessage(&d,browse->text(),FscText::tr("Please enter the host name.")); return; }
    if (credentials && !credentials(options)) return;
    auto start=scope->text();
    if (start.isEmpty()) start=drRemote->text().trimmed();
    remoteFolder::Picker picker(&d);
    const auto chosen=picker.choose(options,start);
    if (!chosen.isEmpty()) scope->setText(chosen);
  });
  refreshLayout->addRow(FscText::tr("Older than (hours):"),age);
  auto *explanation=new QLabel(FscText::tr("On first use, FreeSCP scans the server folder and all subfolders. It saves paths, sizes and measurement times locally for this site, even when global history is off. Older results are refreshed in the background."));
  explanation->setWordWrap(true);
  refreshLayout->addRow(explanation);
  drLay->addWidget(refreshBox);
  drLay->addStretch(1);
  const int directoryPage=tabs->count();
  addPage(drTab, FscText::tr("Directories"));

  if (offset || isSsh(o.protocol)) addPage(clockPage, FscText::tr("Server time"));
  else clockPage->hide();

  // open on the page that has something set
  tabs->setCurrentIndex(o.tunnel ? 2 : (o.proxyMethod != 0 ? 1 : 0));
  {
    bool okIdx = false; int forced = qEnvironmentVariable("WINSCP_ADVANCED_TAB").toInt(&okIdx);   // dev: render a given page
    if (okIdx) tabs->setCurrentIndex(qBound(0, forced, tabs->count() - 1));
  }

  auto * bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  outer->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] {
    if (!validStorageRoot(scope->text())) {
      tabs->setCurrentIndex(directoryPage);
      scope->setFocus();
      appMessage(&d,FscText::tr("Remote storage analysis"),FscText::tr("Enter an absolute server path starting with / or leave the field empty."));
      return;
    }
    if (!jumps.empty() && (tnOn->isChecked() || pxType->currentIndex()!=0 || o.protocol!=engine::Protocol::Sftp)) {
      tabs->setCurrentIndex(2);
      appMessage(&d,FscText::tr("SSH jump servers"),FscText::tr("Use SFTP without a proxy or single SSH tunnel."));
      return;
    }
    if (ticket->isChecked() && tnOn->isChecked()) {
      appMessage(&d,FscText::tr("Authentication"),ticketInfo->text());
      return;
    }
    if (pxType->currentIndex()<0 || (pxType->currentIndex()>=4 && (!isSsh(o.protocol) || tnOn->isChecked()))) {
      tabs->setCurrentIndex(1);
      appMessage(&d,FscText::tr("Proxy"),FscText::tr("Choose a supported proxy. Telnet and local programs require SFTP or SCP without a tunnel."));
      return;
    }
    if (pxType->currentIndex()==5) {
      const QFileInfo path(program->text());
      if (!approve->isChecked() || !path.isAbsolute() || !path.isFile() || !path.isExecutable()) {
        tabs->setCurrentIndex(1);
        appMessage(&d,FscText::tr("Proxy"),FscText::tr("Enter an executable path and explicitly allow this program."));
        return;
      }
    }
    if (pxType->currentIndex() > 0 && pxType->currentIndex()<5 && pxHost->text().trimmed().isEmpty())
    { tabs->setCurrentIndex(1); appMessage(&d, FscText::tr("Proxy"), FscText::tr("Please enter the proxy host name.")); return; }
    if (tnOn->isChecked() && tnHost->text().trimmed().isEmpty())
    { tabs->setCurrentIndex(2); appMessage(&d, FscText::tr("Tunnel"), FscText::tr("Please enter the host name of the SSH server to tunnel through.")); return; }
    d.accept();
  });

#ifdef FREESCP_SITE_TEST
  if (d.exec()!=QDialog::Accepted) return false;
#else
  if (execDialog(d, "advanced") != QDialog::Accepted) return false;
#endif
  if (ftp) o.detectServerOffset = detect->isChecked();
  if (offset) o.serverOffsetMinutes = (sign->currentIndex() ? -1 : 1) * (60 * hours->value() + minutes->value());
  if (isSsh(o.protocol)) o.adjustDst = seasonal->isChecked();
  o.ftpPassive = cbPassive->isChecked();
  o.serverCrLf = cbCrLf->isChecked();
  o.utf8Names = utfCombo->currentIndex();
  o.timeout = toSpin->value();
  if (keepalives)
  {
    const int t = kaOne->isChecked() ? 1 : kaTwo->isChecked() ? 2 : 0;
    if (ftp) { o.ftpPingType = t; o.ftpPingInterval = kaSpin->value(); }
    else { o.pingType = t; o.pingInterval = kaSpin->value(); }
  }
  const auto previous=o;
  o.proxyMethod = pxType->currentIndex();
  o.proxyExceptions=s8(pxExceptions->text());
  o.proxyLocalhost=pxLocal->isChecked();
  o.proxyProgram=o.proxyMethod==5 ? s8(program->text()) : std::string();
  o.proxyProgramApproved=o.proxyMethod==5 && approve->isChecked();
  o.proxyHost = s8(pxHost->text().trimmed());
  o.proxyPort = pxPort->value();
  o.proxyUser = s8(pxUser->text());
  o.proxyPassword = s8(pxPass->text());
  o.jumps=jumps;
  o.tunnel = tnOn->isChecked();
  o.tunnelHost = s8(tnHost->text().trimmed());
  o.tunnelPort = tnPort->value();
  o.tunnelUser = s8(tnUser->text());
  o.tunnelPassword = s8(tnPass->text());
  o.tunnelKeyFile = s8(tnKey->text().trimmed());
  if (!pxPass->isModified() && (previous.proxyMethod!=o.proxyMethod || previous.proxyHost!=o.proxyHost ||
      previous.proxyPort!=o.proxyPort || previous.proxyUser!=o.proxyUser)) o.proxyPassword.clear();
  if (!tnPass->isModified() && (previous.tunnelHost!=o.tunnelHost || previous.tunnelPort!=o.tunnelPort ||
      previous.tunnelUser!=o.tunnelUser || previous.tunnelKeyFile!=o.tunnelKeyFile)) o.tunnelPassword.clear();
  o.kerberos = ticket->isChecked();
  o.forwardAgent = forwardAgent->isEnabled() && forwardAgent->isChecked();
  o.useAgent = cbAgent->isChecked();
  o.agentIdentity = isSsh(o.protocol) && o.useAgent ? s8(identities->currentData().toString()) : std::string();
  o.refreshStorageOnOpen=refresh->isChecked();
  o.storageAgeHours=age->value();
  o.storageRoot=scope->text().isEmpty()?std::string():s8(QDir::cleanPath(scope->text()));
  o.remoteDir = s8(drRemote->text().trimmed());
  o.localDir = s8(drLocal->text().trimmed());
  return true;
}

} // namespace
#if defined(FREESCP_SYNC_TEST) || defined(FREESCP_SITE_TEST)
bool testAdvancedTime(QWidget * parent, engine::ConnectOptions & o) { return showAdvancedDialog(parent, o); }
#endif

QString protocolName(engine::Protocol p)
{
  switch (p)
  {
    case engine::Protocol::Scp:    return "SCP";
    case engine::Protocol::Ftp:    return "FTP";
    case engine::Protocol::WebDav: return "WebDAV";
    case engine::Protocol::Rclone: return "rclone";
    case engine::Protocol::S3:     return "S3";
    default:                       return "SFTP";
  }
}

QString routeSummary(const engine::ConnectOptions & o)
{
  QStringList parts;
  for (const auto &j:o.jumps) parts<<QString::fromStdString(j.user+"@"+j.host+":"+std::to_string(j.port));
  if (o.tunnel && !o.tunnelHost.empty())
    parts << FscText::tr("SSH tunnel via %1%2").arg(o.tunnelUser.empty() ? QString() : u8(o.tunnelUser) + "@", u8(o.tunnelHost));
  if (o.proxyMethod>0 && engine::proxyBypassed(o)) parts << FscText::tr("Direct connection");
  else if (o.proxyMethod==5) parts << FscText::tr("Local program");
  else if (o.proxyMethod > 0 && !o.proxyHost.empty())
  {
    static const char * names[] = { "", "SOCKS4", "SOCKS5", "HTTP", "Telnet" };
    parts << QString("%1 proxy %2:%3").arg(names[qBound(0, o.proxyMethod, 4)], u8(o.proxyHost)).arg(o.proxyPort);
  }
  if (o.protocol == engine::Protocol::Ftp && !o.ftpPassive) parts << FscText::tr("active mode");
  if (o.utf8Names == 1) parts << "UTF-8 names";
  else if (o.utf8Names == 2) parts << "non-UTF-8 names";
  if (o.serverCrLf && (o.protocol == engine::Protocol::Sftp || o.protocol == engine::Protocol::Scp)) parts << "CR/LF server";
  if (!o.useAgent && (o.protocol == engine::Protocol::Sftp || o.protocol == engine::Protocol::Scp)) parts << "no SSH agent";
  return parts.join(" \xC2\xB7 ");
}

//--- saved sites -------------------------------------------------------------
QStringList savedSiteNames()
{
  QSettings s;
  s.beginGroup("sites");
  QStringList names = s.childGroups();
  s.endGroup();
  return names;
}

QStringList savedFolderPaths()
{
  return QSettings().value("siteFolders").toStringList();
}

QString savedSiteFolder(const QString & name)
{
  QSettings s;
  const QString raw = s.value("sites/" + name + "/folder").toString();
  return raw.isEmpty() ? QString() : QDir::cleanPath(raw).replace('\\', '/');
}

void setSavedSiteFolder(const QString & name, const QString & folder)
{
  QSettings s;
  if (folder.isEmpty()) s.remove("sites/" + name + "/folder");
  else s.setValue("sites/" + name + "/folder", QDir::cleanPath(folder));
  s.sync();
}

void saveFolderPaths(const QStringList & paths)
{
  QSettings s;
  QStringList unique;
  for (const QString & path : paths)
  {
    const QString clean = QDir::cleanPath(path);
    if (!clean.isEmpty() && clean != "." && !unique.contains(clean)) unique.append(clean);
  }
  unique.sort(Qt::CaseInsensitive);
  s.setValue("siteFolders", unique);
  s.sync();
}

static keychain::Item fileKeyItem(const QString &id)
{
  return {"org.freescp.file-key",id,"FreeSCP SFTP",FscText::tr("File encryption key")};
}
static bool resolveFileKey(engine::ConnectOptions &o)
{
  if (!o.encryptFiles) { o.fileKey.clear();o.storeFileKey=false;return true; }
  if (o.protocol!=engine::Protocol::Sftp) return false;
  if (o.fileKey.empty() && o.storeFileKey && !QUuid(u8(o.siteId)).isNull()) {
    QByteArray value;
    QString error;
    if (keychain::read(fileKeyItem(u8(o.siteId)),value,&error)!=keychain::Result::Found) return false;
    o.fileKey=value.toStdString();
  }
  return engine::validFileKey(o.fileKey);
}

static bool readSite(const QString & name, engine::ConnectOptions & o, bool withPasswords, bool interactive = true)
{
  QSettings s;
  if (!s.childGroups().contains("sites")) return false;
  s.beginGroup("sites/" + name);
  if (s.childKeys().isEmpty()) { s.endGroup(); return false; }
  o = engine::ConnectOptions();
  QString id = s.value("siteId").toString();
  if (interactive && QUuid(id).isNull()) {
    id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    s.setValue("siteId", id);
  }
  o.siteId = s8(id);
  o.encryptFiles=s.value("encryptFiles",false).toBool();
  o.storeFileKey=o.encryptFiles && s.value("protectedFileKey",false).toBool();
  o.tabColor = s8(tabColor::valid(s.value("tabColor").toString()));
  o.protocol = kProtocols[qBound(0, s.value("protocol", 0).toInt(), 5)];
  o.host = s8(s.value("host").toString());
  o.port = s.value("port", 22).toInt();
  o.user = s8(s.value("user").toString());
  // encrypted values need the master password: asked for once per run; without it the password is
  // simply not filled in (the connection then asks for it, as for a site saved without one)
  QWidget * top = interactive ? QApplication::activeWindow() : nullptr;
  if (withPasswords && !resolveFileKey(o)) { s.endGroup();return false; }
  const QString passStored = withPasswords?s.value("pass").toString():QString();
  const QString proxyPassStored = withPasswords?s.value("proxyPass").toString():QString();
  const QString tunnelPassStored = withPasswords?s.value("tunnelPass").toString():QString();
  bool passOk = true, proxyPassOk = true, tunnelPassOk = true;
  if (withPasswords) o.password = s8(secrets::fromStored(name, "pass", passStored, top, &passOk));
  if (o.protocol==engine::Protocol::S3) {
    o.s3Region=s8(s.value("s3Region","us-east-1").toString());
    o.s3Virtual=s.value("s3Virtual",false).toBool();
  }
  o.keyFile = s8(portable::resolve(s.value("keyFile").toString()));
  o.kerberos = s.value("kerberos",false).toBool() && isSsh(o.protocol);
  o.forwardAgent = s.value("forwardAgent",false).toBool();
  o.agentIdentity = s8(s.value("agentIdentity").toString());
  o.useAgent = s.value("useAgent", true).toBool();
  // Sites saved before 0.3 have no "tls" key (the Encryption choice was not stored): an HTTP-based
  // site on port 443 was necessarily meant as HTTPS.
  o.tls = s.contains("tls") ? s.value("tls").toBool()
                            : ((o.protocol == engine::Protocol::WebDav || o.protocol == engine::Protocol::S3) && o.port == 443);
  o.ftpExplicitTls = s.value("ftpExplicitTls", true).toBool();
  o.serverOffsetMinutes = qBound(-1439, s.value("serverOffsetMinutes", 0).toInt(), 1439);
  o.detectServerOffset = s.value("detectServerOffset", true).toBool();
  o.adjustDst = s.value("adjustDst", true).toBool();
  o.ftpPassive = s.value("ftpPassive", true).toBool();
  o.serverCrLf = s.value("serverCrLf", false).toBool();
  o.utf8Names = qBound(0, s.value("utf8Names", 0).toInt(), 2);
  bool validMethod=false;
  o.proxyMethod=s.value("proxyMethod",0).toInt(&validMethod);
  if (!validMethod) o.proxyMethod=-1;
  o.proxyExceptions=s8(s.value("proxyExceptions").toString());
  o.proxyLocalhost=s.value("proxyLocalhost",false).toBool();
  o.proxyProgram=s8(s.value("proxyProgram").toString());
  // Local execution grants are never read from imported site data.
  o.proxyProgramApproved=o.proxyMethod==5 && !o.proxyProgram.empty() &&
      QSettings().value("trustedProxyPrograms/"+id).toString()==u8(o.proxyProgram);
  o.proxyHost = s8(s.value("proxyHost").toString());
  o.proxyPort = s.value("proxyPort", 0).toInt();
  o.proxyUser = s8(s.value("proxyUser").toString());
  if (withPasswords) o.proxyPassword = s8(secrets::fromStored(name, "proxyPass", proxyPassStored, top, &proxyPassOk));
  o.jumps.clear();
  if (s.contains("sshJumpRoute")) {
    auto list=s.value("sshJumpRoute").toList();
    if (list.empty() || list.size()>6) {s.endGroup();return false;}
    for (const auto &v:list) {
      auto a=v.toStringList();
      if (a.size()!=6 || (a[5]!="agent" && a[5]!="file")) {s.endGroup();return false;}
      engine::Jump j{s8(a[0]),s8(a[1]),s8(a[2]),s8(a[3]),a[4].toInt(),a[5]=="agent"};
      if (!jumpRoute::valid(j)) {s.endGroup();return false;}
      o.jumps.push_back(j);
    }
  }
  o.tunnel = s.value("tunnel", false).toBool();
  o.tunnelHost = s8(s.value("tunnelHost").toString());
  o.tunnelPort = s.value("tunnelPort", 22).toInt();
  o.tunnelUser = s8(s.value("tunnelUser").toString());
  if (withPasswords) o.tunnelPassword = s8(secrets::fromStored(name, "tunnelPass", tunnelPassStored, top, &tunnelPassOk));
  o.tunnelKeyFile = s8(portable::resolve(s.value("tunnelKeyFile").toString()));
  // A cancelled protected-secret prompt is not a valid empty password. Keep the previous form
  // untouched instead of feeding a half-empty site into the connector.
  if ((secrets::isProtected(passStored) && !passOk)
      || (secrets::isProtected(proxyPassStored) && !proxyPassOk)
      || (secrets::isProtected(tunnelPassStored) && !tunnelPassOk))
  { s.endGroup(); return false; }
  o.storageAgeHours=s.value("storageAgeHours",24).toInt();
  const auto scope=s.value("storageRoot").toString();
  o.storageRoot=scope.isEmpty()?std::string():s8(QDir::cleanPath(scope));
  o.refreshStorageOnOpen=validStorageRoot(scope) && o.storageAgeHours>0 && s.value("refreshStorageOnOpen",false).toBool();
  if (o.storageAgeHours<1) o.storageAgeHours=24;
  o.remoteDir = s8(s.value("remoteDir").toString());
  o.localDir = s8(portable::resolve(s.value("localDir").toString()));
  o.timeout = qBound(5, s.value("timeout", 15).toInt(), 6000);
  o.pingType = qBound(0, s.value("pingType", 0).toInt(), 2);
  o.pingInterval = qBound(1, s.value("pingInterval", 30).toInt(), 3600);
  o.ftpPingType = qBound(0, s.value("ftpPingType", 1).toInt(), 2);
  o.ftpPingInterval = qBound(1, s.value("ftpPingInterval", 30).toInt(), 3600);
  s.endGroup();
  return true;
}

bool loadUnattendedSite(const QString &name, engine::ConnectOptions &o)
{
  QSettings db;
  if (db.value("security/locked").toBool() || !db.value("security/masterVerifier").toString().isEmpty()
      || !readSite(name,o,false,false)) return false;
  db.beginGroup("sites/"+name);
  auto plain = [&](QString key,std::string &out) {
    auto value=db.value(key).toString();
    if (secrets::isProtected(value)) return false;
    out=s8(value.startsWith("plain:") ? value.mid(6) : value);
    return true;
  };
  return plain("pass",o.password) && plain("proxyPass",o.proxyPassword) &&
         plain("tunnelPass",o.tunnelPassword) && db.status()==QSettings::NoError;
}

bool siteMetadata(const QString &name, engine::ConnectOptions &o)
{
  o={};
  return readSite(name,o,false,false);
}

bool loadSite(const QString & name, engine::ConnectOptions & o)
{
  return readSite(name, o, true);
}

// Only an unchanged recipient may inherit a protected value without reading it.
static bool sameRecipient(const engine::ConnectOptions &a,const engine::ConnectOptions &b,const QString &key) {
  if (key=="proxyPass") return a.proxyMethod==b.proxyMethod && a.proxyHost==b.proxyHost &&
    a.proxyPort==b.proxyPort && a.proxyUser==b.proxyUser;
  if (key=="tunnelPass") return a.tunnelHost==b.tunnelHost && a.tunnelPort==b.tunnelPort &&
    a.tunnelUser==b.tunnelUser && a.tunnelKeyFile==b.tunnelKeyFile;
  return key=="pass" && a.host==b.host && a.port==b.port && a.user==b.user && a.protocol==b.protocol &&
    a.keyFile==b.keyFile && a.tls==b.tls && (a.protocol!=engine::Protocol::Ftp || a.ftpExplicitTls==b.ftpExplicitTls);
}

static bool writeSite(const QString & name, const engine::ConnectOptions & o, const QString & carryFrom,
                      const QStringList & unchanged)
{
  if (o.encryptFiles && (o.protocol!=engine::Protocol::Sftp ||
      (!engine::validFileKey(o.fileKey) && !(o.storeFileKey && o.fileKey.empty() && !o.siteId.empty() &&
        s8(QSettings().value("sites/"+name+"/siteId").toString())==o.siteId &&
        QSettings().value("sites/"+name+"/protectedFileKey").toBool())))) return false;
  if (!validStorageRoot(u8(o.storageRoot)) || o.storageAgeHours<1) return false;
  // With a master password the passwords are stored encrypted, with the keychain in its items -
  // never as plain text because the master password was not given or the keychain refused: then
  // the site is not saved at all.
  QWidget * top = QApplication::activeWindow();
  QSettings s;
  const QString from = carryFrom.isEmpty() ? name : carryFrom;
  auto who = [](const std::string & user, const std::string & host) {
    return host.empty() ? u8(user) : user.empty() ? u8(host) : u8(user) + "@" + u8(host);
  };
  engine::ConnectOptions saved;
  const bool exists=readSite(from,saved,false,false);
  auto store = [&](const char * key, const std::string & plain, const QString & whoText, QString & value) {
    // Not unlocked (master password not given / keychain refused): the form was filled without the
    // protected passwords. An empty one means "could not be read", and saving must not wipe it.
    const QString stored = s.value("sites/" + from + "/" + key).toString();
    const bool same=exists && sameRecipient(saved,o,key);
    if (same && from == name && unchanged.contains(key))
    {
      value = stored;
      return true;
    }
    if (same && !secrets::unlocked() && plain.empty() && secrets::isProtected(stored))
    {
      if (secrets::isInKeychain(stored) && (from != name)) return false;   // cannot move an item it cannot read
      value = stored;
      return true;
    }
    bool ok = true;
    value = secrets::toStored(name, key, u8(plain), whoText, top, &ok);
    return ok;
  };
  QString pass, proxyPass, tunnelPass;
  if (!store("pass", o.password, who(o.user, o.host), pass)
      || !store("proxyPass", o.proxyPassword, who(o.proxyUser, o.proxyHost), proxyPass)
      || !store("tunnelPass", o.tunnelPassword, who(o.tunnelUser, o.tunnelHost), tunnelPass))
    return false;
  const QString folder = savedSiteFolder(from);
  const auto note = s.value("sites/" + name + "/note").toString();
  const auto tags=siteTags::read(name);
  const bool favorite = s.value("sites/" + name + "/favorite").toBool();
  const auto symbol = tabColor::symbol(from);
  // Copies get their own identity. Editing an existing profile retains its settings.
  const QString siteId = s.value("sites/" + name + "/siteId").toString();
  const auto identity=siteId.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : siteId;
  QString fileKeyError;
  if (o.encryptFiles && o.storeFileKey) {
    if (!o.fileKey.empty() && !keychain::write(fileKeyItem(identity),QByteArray::fromStdString(o.fileKey),&fileKeyError)) return false;
  } else if (s.value("sites/"+name+"/protectedFileKey").toBool() &&
             !keychain::remove(fileKeyItem(identity),&fileKeyError)) return false;
  s.remove("sites/" + name);                 // no stale keys from an earlier version of the site
  s.beginGroup("sites/" + name);
  s.setValue("siteId",identity);
  if (o.encryptFiles) {
    s.setValue("encryptFiles",true);
    s.setValue("protectedFileKey",o.storeFileKey);
  }
  if (!folder.isEmpty()) s.setValue("folder", folder);
  if (!note.isEmpty()) s.setValue("note", note);
  if (!tags.isEmpty()) s.setValue("tags",tags);
  if (favorite) s.setValue("favorite", true);
  if (!symbol.isEmpty()) s.setValue("symbol", symbol);
  if (!o.tabColor.empty()) s.setValue("tabColor", u8(o.tabColor));
  s.setValue("protocol", protocolIndex(o.protocol));
  if (o.protocol==engine::Protocol::S3) {
    s.setValue("s3Region",u8(o.s3Region));
    s.setValue("s3Virtual",o.s3Virtual);
  }
  s.setValue("host", u8(o.host));
  s.setValue("port", o.port);
  s.setValue("user", u8(o.user));
  if (!pass.isEmpty()) s.setValue("pass", pass);                  // as typed, encrypted, or "keychain:" (secrets.h)
  s.setValue("keyFile", portable::store(u8(o.keyFile)));
  s.setValue("kerberos",o.kerberos);
  s.setValue("forwardAgent",o.forwardAgent);
  s.setValue("agentIdentity",u8(o.agentIdentity));
  s.setValue("useAgent", o.useAgent);
  s.setValue("tls", o.tls);
  s.setValue("ftpExplicitTls", o.ftpExplicitTls);
  s.setValue("serverOffsetMinutes", o.serverOffsetMinutes);
  s.setValue("detectServerOffset", o.detectServerOffset);
  s.setValue("adjustDst", o.adjustDst);
  s.setValue("ftpPassive", o.ftpPassive);
  s.setValue("serverCrLf", o.serverCrLf);
  s.setValue("utf8Names", o.utf8Names);
  s.setValue("proxyMethod", o.proxyMethod);
  s.setValue("proxyExceptions",u8(o.proxyExceptions));
  s.setValue("proxyLocalhost",o.proxyLocalhost);
  s.setValue("proxyProgram",u8(o.proxyProgram));
  const QString grant="trustedProxyPrograms/"+s.value("siteId").toString();
  s.setValue("proxyHost", u8(o.proxyHost));
  s.setValue("proxyPort", o.proxyPort);
  s.setValue("proxyUser", u8(o.proxyUser));
  s.setValue("proxyPass", proxyPass);
  QVariantList jumps;
  for (const auto &j:o.jumps)
    jumps.append(QStringList{u8(j.host),u8(j.user),u8(j.identity),u8(j.pin),QString::number(j.port),j.agent?"agent":"file"});
  if (jumps.empty()) s.remove("sshJumpRoute");else s.setValue("sshJumpRoute",jumps);
  s.setValue("tunnel", o.tunnel);
  s.setValue("tunnelHost", u8(o.tunnelHost));
  s.setValue("tunnelPort", o.tunnelPort);
  s.setValue("tunnelUser", u8(o.tunnelUser));
  s.setValue("tunnelPass", tunnelPass);
  s.setValue("tunnelKeyFile", portable::store(u8(o.tunnelKeyFile)));
  if (!o.storageRoot.empty()) s.setValue("storageRoot",QDir::cleanPath(u8(o.storageRoot)));
  if (o.refreshStorageOnOpen) s.setValue("refreshStorageOnOpen",true);
  if (o.storageAgeHours!=24) s.setValue("storageAgeHours",o.storageAgeHours);
  if (!o.remoteDir.empty()) s.setValue("remoteDir", u8(o.remoteDir));
  if (!o.localDir.empty()) s.setValue("localDir", portable::store(u8(o.localDir)));
  // only what differs from WinSCP's defaults
  const engine::ConnectOptions defaults;
  if (o.timeout != defaults.timeout) s.setValue("timeout", o.timeout);
  if (o.pingType != defaults.pingType) s.setValue("pingType", o.pingType);
  if (o.pingInterval != defaults.pingInterval) s.setValue("pingInterval", o.pingInterval);
  if (o.ftpPingType != defaults.ftpPingType) s.setValue("ftpPingType", o.ftpPingType);
  if (o.ftpPingInterval != defaults.ftpPingInterval) s.setValue("ftpPingInterval", o.ftpPingInterval);
  s.endGroup();
  if (o.proxyMethod==5 && o.proxyProgramApproved) s.setValue(grant,u8(o.proxyProgram));
  else s.remove(grant);
  s.sync();                                  // persist immediately (survives an abrupt close)
  return s.status() == QSettings::NoError;
}

bool saveSite(const QString & name, const engine::ConnectOptions & o, const QString & carryFrom)
{
  return writeSite(name, o, carryFrom, {});
}

void rememberSiteFolders(const QString &id,const QString &local,const QString &remote)
{
  if (engine::credentialsLocked || QUuid(id).isNull()) return;
  QSettings s;
  s.beginGroup("sites");
  for (const auto &name:s.childGroups()) {
    if (s.value(name+"/siteId").toString()!=id) continue;
    s.endGroup();
    const auto key="lastFolders/"+id;
    auto previous=s.value(key).toStringList();
    s.setValue(key,QStringList{local.isEmpty()?previous.value(0):portable::store(local),
                               remote.isEmpty()?previous.value(1):remote});
    return;
  }
}

QStringList siteFoldersForOpen(const engine::ConnectOptions &o)
{
  const auto id=u8(o.siteId);
  if (QUuid(id).isNull()) return {};
  QSettings s;
  const auto last=s.value("lastFolders/"+id).toStringList();
  if (last.size()!=2) return {};
  s.beginGroup("sites");
  for (const auto &name:s.childGroups()) {
    s.beginGroup(name);
    if (s.value("siteId").toString()==id) {
      // An edited target overrides only its own side.
      QString local,remote;
      if (u8(o.localDir)==portable::resolve(s.value("localDir").toString()) && !last[0].isEmpty())
        local=portable::resolve(last[0]);
      if (u8(o.remoteDir)==s.value("remoteDir").toString()) remote=last[1];
      return {local,remote};
    }
    s.endGroup();
  }
  return {};
}

bool renameSite(const QString & from, const QString & to)
{
  engine::ConnectOptions o;
  if (!loadSite(from, o)) return false;
  if (!saveSite(to, o, from)) return false;
  QSettings s;
  const auto note = s.value("sites/" + from + "/note").toString();
  if (!note.isEmpty()) s.setValue("sites/" + to + "/note", note);
  if (s.value("sites/" + from + "/favorite").toBool()) s.setValue("sites/" + to + "/favorite", true);
  const auto tags=siteTags::read(from);
  if (!tags.isEmpty()) s.setValue(siteTags::key(to),tags);
  if (o.storeFileKey) {
    const auto copiedId=s.value("sites/"+to+"/siteId").toString();
    QString error;
    if (copiedId!=u8(o.siteId) && !keychain::remove(fileKeyItem(copiedId),&error)) return false;
  }
  s.setValue("sites/" + to + "/siteId", u8(o.siteId));
  s.remove("sites/" + from + "/siteId");
  deleteSite(from);
  return true;
}

// WebSSH exports its connections as a standard OpenSSH ssh_config file. Import only the portable
// connection fields; secrets and agent state are deliberately not imported from a text file.
int importOpenSshConfigFile(QWidget *parent,const QString &path,std::function<void()> reload);
int importOpenSshConfig(QWidget * parent, std::function<void()> reload)
{
  const QString path = QFileDialog::getOpenFileName(parent, "Import SSH sessions", QDir::homePath(),
                                                    "SSH config (*.config *.conf ssh_config);;All files (*)");
  return importOpenSshConfigFile(parent,path,reload);
}

int importOpenSshConfigFile(QWidget *parent,const QString &path,std::function<void()> reload)
{
  if (path.isEmpty()) return 0;
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
  { appMessage(parent, FscText::tr("Import SSH sessions"), FscText::tr("Could not read the file:\n") + file.errorString()); return 0; }

  struct Block { QString name, host, user, key; int port = 22; bool explicitPort = false; };
  QList<Block> blocks;
  Block cur;
  auto flush = [&] {
    if (!cur.name.isEmpty() && !cur.name.contains('*') && !cur.name.contains('?') && !cur.name.startsWith('!')
        && !cur.host.isEmpty() && cur.host != "*") blocks.append(cur);
    cur = Block();
  };
  while (!file.atEnd())
  {
    QString line = QString::fromUtf8(file.readLine()).trimmed();
    if (line.isEmpty() || line.startsWith('#')) continue;
    const int comment = line.indexOf('#'); if (comment >= 0) line = line.left(comment).trimmed();
    const int split = line.indexOf(QRegularExpression("\\s"));
    if (split < 0) continue;
    const QString key = line.left(split).trimmed().toLower();
    const QString value = line.mid(split).trimmed();
    if (key == "host")
    {
      flush();
      cur.name = value.section(QRegularExpression("\\s+"), 0, 0).trimmed();
      continue;
    }
    if (cur.name.isEmpty()) continue;
    if (key == "hostname") cur.host = value;
    else if (key == "user") cur.user = value;
    else if (key == "port") { bool ok = false; int p = value.toInt(&ok); if (ok && p > 0 && p <= 65535) { cur.port = p; cur.explicitPort = true; } }
    else if (key == "identityfile")
    {
      QString k = value; if (k.startsWith("~/")) k = QDir::homePath() + k.mid(1);
      if (cur.key.isEmpty()) cur.key = QDir::cleanPath(k);
    }
  }
  flush();
  if (blocks.isEmpty()) { appMessage(parent, FscText::tr("Import SSH sessions"), FscText::tr("No concrete Host blocks were found in the file.")); return 0; }

  int imported = 0;
  for (const Block & b : blocks)
  {
    QString name = b.name, base = name; int suffix = 2;
    while (savedSiteNames().contains(name)) name = base + " (" + QString::number(suffix++) + ")";
    engine::ConnectOptions o; o.protocol = engine::Protocol::Sftp; o.host = s8(b.host); o.port = b.port;
    o.user = s8(b.user); o.keyFile = s8(b.key); o.useAgent = true;
    if (saveSite(name, o)) ++imported;
  }
  if (reload) reload();
  appMessage(parent, FscText::tr("Import SSH sessions"), FscText::tr("Imported %1 of %2 SSH session(s). Passwords were not imported.").arg(imported).arg(blocks.size()));
  return imported;
}

static QString uniqueSiteName(QString base)
{
  base.replace('/', '_'); // QSettings uses '/' between groups.
  const auto names = savedSiteNames();
  QString name = base;
  for (int suffix = 2; names.contains(name, Qt::CaseInsensitive); ++suffix)
    name = base + " (" + QString::number(suffix) + ")";
  return name;
}

static QString webSshFolder(const QString & group)
{
  // WebSSH permits mixed separators in a single subgroup path.
  static const QRegularExpression separators("[/;,>:|]");
  QStringList parts;
  for (const QString & segment : group.split(separators))
  {
    QString part = segment.trimmed();
    if (part.isEmpty() || part == "." || part == "..") continue;
    parts.append(part.replace('\\', '_'));
  }
  return parts.join('/');
}

// WebSSH's connections export is JSON. Unlike ssh_config it can carry credentials, but only when
// the user explicitly enabled "Include passwords and private keys" in WebSSH. Passwords are passed
// through saveSite(), which stores them in the macOS Keychain by default.
int importWebSshJsonFile(QWidget *parent,const QString &path,std::function<void()> reload);
int importWebSshJson(QWidget * parent, std::function<void()> reload)
{
  const QString path = QFileDialog::getOpenFileName(parent, "Import WebSSH connections", QDir::homePath(),
                                                    "WebSSH connections (*.json);;All files (*)");
  return importWebSshJsonFile(parent,path,reload);
}

int importWebSshJsonFile(QWidget *parent,const QString &path,std::function<void()> reload)
{
  if (path.isEmpty()) return 0;
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly))
  { appMessage(parent, FscText::tr("Import WebSSH connections"), FscText::tr("Could not read the file:\n") + file.errorString()); return 0; }
  QJsonParseError parseError;
  const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !doc.isObject())
  {
    appMessage(parent, FscText::tr("Import WebSSH connections"), FscText::tr("The file is not valid WebSSH JSON:\n") + parseError.errorString());
    return 0;
  }
  const QJsonArray list = doc.object().value("connections").toArray();
  if (list.isEmpty()) { appMessage(parent, FscText::tr("Import WebSSH connections"), FscText::tr("The file contains no connections.")); return 0; }

  // Index only SSH metadata. A folder move must never read or rewrite credentials.
  using Endpoint = std::tuple<QString, QString, int>;
  QMap<Endpoint, QStringList> existing;
  QSettings settings;
  for (const QString & name : savedSiteNames())
  {
    settings.beginGroup("sites/" + name);
    const int protocol = settings.value("protocol", 0).toInt();
    if (protocol == protocolIndex(engine::Protocol::Sftp) || protocol == protocolIndex(engine::Protocol::Scp))
      existing[{settings.value("host").toString().trimmed().toCaseFolded(),
                settings.value("user").toString(), settings.value("port", 22).toInt()}].append(name);
    settings.endGroup();
  }
  struct Item {
    QString name, host, user, password, folder;
    int port = 22;
    engine::Protocol protocol = engine::Protocol::Sftp;
    Endpoint endpoint() const { return {host.toCaseFolded(), user, port}; }
  };
  QList<Item> items;
  bool hasPasswords = false;
  for (const QJsonValue & value : list)
  {
    const QJsonObject o = value.toObject();
    const QString host = o.value("host").toString().trimmed();
    if (host.isEmpty()) continue;
    Item i;
    i.name = o.value("name").toString().trimmed();
    if (i.name.isEmpty()) i.name = o.value("id").toString().trimmed();
    if (i.name.isEmpty()) i.name = host;
    i.host = host; i.user = o.value("user").toString().trimmed();
    i.folder = webSshFolder(o.value("group").toString());
    i.password = o.value("password").toString();
    i.port = qBound(1, o.value("port").toInt(22), 65535);
    const QJsonArray roles = o.value("roles").toArray();
    for (const QJsonValue & role : roles)
      if (role.toString().compare("SCP", Qt::CaseInsensitive) == 0) i.protocol = engine::Protocol::Scp;
    if (!i.password.isEmpty() && !existing.contains(i.endpoint())) hasPasswords = true;
    items.append(i);
  }
  if (items.isEmpty()) { appMessage(parent, FscText::tr("Import WebSSH connections"), FscText::tr("No usable connections were found.")); return 0; }
  if (hasPasswords && !uiScripted())
  {
    const auto answer = QMessageBox::warning(parent, FscText::tr("Import passwords"),
      FscText::tr("This WebSSH file contains passwords. Only passwords for new sites will be stored. "
      "Existing passwords will remain unchanged. Continue?"), QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer != QMessageBox::Yes) return 0;
  }

  int created = 0, moved = 0, unchanged = 0, ambiguous = 0, failed = 0;
  QStringList paths = savedFolderPaths();
  for (const Item & i : items)
  {
    auto & matches = existing[i.endpoint()];
    QString name;
    if (matches.isEmpty())
    {
      name = uniqueSiteName(i.name);
      engine::ConnectOptions o; o.protocol = i.protocol; o.host = s8(i.host); o.port = i.port; o.user = s8(i.user);
      o.password = s8(i.password); o.useAgent = true;
      if (!saveSite(name, o)) { ++failed; continue; }
      matches.append(name);
      ++created;
    }
    else
    {
      if (matches.size() == 1) name = matches.first();
      else
      {
        const QString label = QString(i.name).replace('/', '_');
        for (const QString & candidate : matches)
          if (candidate.compare(label, Qt::CaseInsensitive) == 0)
          {
            if (!name.isEmpty()) { name.clear(); break; }
            name = candidate;
          }
        if (name.isEmpty()) { ++ambiguous; continue; }
      }
      if (savedSiteFolder(name) == i.folder) { ++unchanged; continue; }
      ++moved;
    }
    setSavedSiteFolder(name, i.folder);
    if (!i.folder.isEmpty())
    {
      QString path;
      for (const auto & part : i.folder.split('/'))
      {
        if (!path.isEmpty()) path += '/';
        path += part;
        if (!paths.contains(path)) paths.append(path);
      }
    }
  }
  saveFolderPaths(paths);
  if (reload) reload();
  QString summary = FscText::tr("New: %1\nMoved: %2\nUnchanged: %3").arg(created).arg(moved).arg(unchanged);
  if (ambiguous) summary += FscText::tr("\nSkipped (multiple matching sites): %1").arg(ambiguous);
  if (failed) summary += FscText::tr("\nCould not save: %1").arg(failed);
  appMessage(parent, FscText::tr("Import WebSSH connections"), summary);
  return created + moved;
}

void deleteSite(const QString & name)
{
  secrets::forgetSite(name);                 // its keychain items
  QSettings s;
  const QString id = s.value("sites/" + name + "/siteId").toString();
  if (!QUuid(id).isNull() && s.value("sites/"+name+"/protectedFileKey").toBool()) {
    QString error;
    keychain::remove(fileKeyItem(id),&error);
  }
  recentSites::forget(id);
  if (!QUuid(id).isNull()) {
    s.remove("lastFolders/"+id);
    s.remove("sync/sites/" + id);
    s.remove("transferProfiles/" + id);
  }
  s.remove("sites/" + name);
  s.sync();
}

//--- the dialog ---------------------------------------------------------------

LoginParams showLoginDialog(QWidget * parent, const engine::ConnectOptions * preset,
                            const QMap<QString, QString> & status)
{
  LoginParams p;
  engine::ConnectOptions adv;   // advanced settings of the site being edited (proxy / tunnel / FTP mode)
  if (preset != nullptr) adv = *preset;

  secrets::askAgain();
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Login"));
  const auto available = dlg.screen()->availableGeometry().size();
  QSettings layoutSettings;
  auto dimension = [&](QString key, int fallback, int minimum, int maximum) {
    const int value = layoutSettings.value("loginLayout/" + key).toInt();
    return qMin(maximum, value >= minimum ? value : fallback);
  };
  dlg.resize(dimension("width", 900, 600, available.width()),
             dimension("height", 550, 340, available.height()));
  auto * outer = new QVBoxLayout(&dlg);
  auto * split = new QSplitter;
  split->setChildrenCollapsible(false);
  outer->addWidget(split, 1);
  auto * sidebar = new QWidget;
  sidebar->setMinimumWidth(160);
  split->addWidget(sidebar);

  // Left: sites tree — "New Site" plus saved sessions (the WinSCP Site Manager experience: pick a
  // saved server instead of retyping).
  auto * search = new QLineEdit;
  search->setObjectName("siteSearch");
  search->setAccessibleName(FscText::tr("Search name or host"));
  search->setPlaceholderText(FscText::tr("Search name or host"));
  search->setClearButtonEnabled(true);
  auto * sites = new SitesTree;
  sites->setAccessibleName(FscText::tr("Saved sites"));
  search->installEventFilter(sites);
  sites->login = [&dlg] { dlg.accept(); };
  sites->setSelectionMode(QAbstractItemView::ExtendedSelection);
  QObject::connect(sites, &QTreeWidget::itemSelectionChanged, sites, &SitesTree::pruneSelection);
  QObject::connect(sites, &QTreeWidget::itemCollapsed, sites, &SitesTree::pruneSelection);
  sites->setHeaderHidden(true);
  sites->setRootIsDecorated(true);
  sites->setIndentation(14);
  sites->setContextMenuPolicy(Qt::CustomContextMenu);
  sites->setIconSize(iconsizes::lists());
  if (!status.isEmpty()) {
    sites->setColumnCount(2);
    sites->header()->setStretchLastSection(false);
    sites->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    sites->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
  }
  sites->setDragEnabled(true);
  sites->setAcceptDrops(true);
  sites->setDropIndicatorShown(true);
  sites->setDragDropMode(QAbstractItemView::InternalMove);
  auto * newSite = new QTreeWidgetItem(sites, QStringList(FscText::tr("New Site")));
  newSite->setIcon(0, appIcon("newtab"));
  newSite->setData(0, kSiteTypeRole, 0);
  newSite->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
  auto * siteColumn = new QVBoxLayout(sidebar);
  siteColumn->setContentsMargins(0,0,0,0);
  siteColumn->addWidget(search);
  search->setToolTip(FscText::tr("Combine name or host with user:alex port:22 protocol:SFTP note:\"test server\" tag:work"));
  sites->feedback=new QLabel;
  sites->feedback->setObjectName("searchFeedback");
  sites->feedback->setWordWrap(true);
  sites->feedback->hide();
  siteColumn->addWidget(sites->feedback);
  siteColumn->addWidget(sites, 1);

  QObject::connect(search, &QLineEdit::textChanged, sites, &SitesTree::filterSites);

  QHash<QString, QTreeWidgetItem *> folders;
  std::function<QTreeWidgetItem *(const QString &)> ensureFolder = [&](const QString & path) -> QTreeWidgetItem * {
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty() || clean == ".") return nullptr;
    if (folders.contains(clean)) return folders.value(clean);
    const int slash = clean.lastIndexOf('/');
    const QString parentPath = slash < 0 ? QString() : clean.left(slash);
    QTreeWidgetItem * parent = parentPath.isEmpty() ? nullptr : ensureFolder(parentPath);
    auto * item = parent ? new QTreeWidgetItem(parent, QStringList(clean.mid(slash + 1)))
                         : new QTreeWidgetItem(sites, QStringList(clean));
    item->setData(0, kSiteTypeRole, kFolderItem);
    item->setData(0, Qt::UserRole, QString());
    item->setData(0, Qt::UserRole + 2, clean);
    const auto style = folderStyle::read().value(clean).toMap();
    item->setIcon(0, folderStyle::icon(style.value("color").toString(), style.value("symbol").toString()));
    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled | Qt::ItemIsDropEnabled);
    folders.insert(clean, item);
    return item;
  };

  bool reloading = false;
  auto reloadSites = [&] {
    QScopedValueRollback guard(reloading, true);
    search->clear();
    QSettings settings;
    while (sites->topLevelItemCount() > 1) delete sites->takeTopLevelItem(1);
    folders.clear();
    QTreeWidgetItem * favorites = nullptr;
    QMap<QString,QTreeWidgetItem*> byId,views;
    const auto rules=smartFolders::rules();
    for (auto i=rules.cbegin();i!=rules.cend();++i) {
      auto *group=new QTreeWidgetItem(sites,QStringList{i->name});
      group->setIcon(0,appIcon("find"));
      group->setToolTip(0,FscText::tr("Smart folder"));
      group->setData(0,kSiteTypeRole,kFavorites);
      group->setFlags(Qt::ItemIsEnabled);
      group->setExpanded(true);
      views.insert(i.key(),group);
    }
    for (const QString & path : savedFolderPaths()) ensureFolder(path);
    for (const QString & name : savedSiteNames())
    {
      QTreeWidgetItem * parent = ensureFolder(savedSiteFolder(name));
      auto * it = parent ? new QTreeWidgetItem(parent, QStringList(name))
                         : new QTreeWidgetItem(sites, QStringList(name));
      it->setIcon(0, tabColor::profileIcon(name));
      const auto id=settings.value("sites/"+name+"/siteId").toString();
      if (!id.isEmpty()) byId.insert(id,it);
      auto state=status.value(id);
      if (production::marked(id)) {
        if (sites->columnCount()<2) {
          sites->setColumnCount(2);
          sites->header()->setStretchLastSection(false);
          sites->header()->setSectionResizeMode(0,QHeaderView::Stretch);
          sites->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
        }
        state=FscText::tr("Production")+(state.isEmpty()?QString():" · "+state);
      }
      if (!state.isEmpty()) {
        it->setText(1, state);
        it->setToolTip(0, name + " — " + state);
      }
      const auto tags=siteTags::read(name);
      if (!tags.isEmpty()) it->setToolTip(0,"<qt>"+(state.isEmpty()?name:name+" — "+state).toHtmlEscaped()+"<br>"+tags.join(", ").toHtmlEscaped()+"</qt>");
      it->setData(0, Qt::UserRole, name);
      it->setData(0, kSiteTypeRole, kSiteItem);
      siteSearch::index(it,settings,name);
      it->setData(0, kHostRole, settings.value("sites/" + name + "/host"));
      it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
      for (auto i=rules.cbegin();i!=rules.cend();++i) {
        if (!i->matches(name)) continue;
        auto *link=it->clone();
        link->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
        views.value(i.key())->addChild(link);
      }
      if (settings.value("sites/" + name + "/favorite").toBool()) {
        if (!favorites) {
          favorites = new QTreeWidgetItem(QStringList("Favorites"));
          favorites->setData(0, kSiteTypeRole, kFavorites);
          favorites->setFlags(Qt::ItemIsEnabled);
          sites->insertTopLevelItem(1, favorites);
          favorites->setExpanded(true);
        }
        auto * link = it->clone();
        link->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        favorites->addChild(link);
      }
    }
    QTreeWidgetItem *recent=nullptr;
    for (const auto &id:recentSites::ids()) {
      if (!byId.contains(id)) continue;
      if (!recent) {
        recent=new QTreeWidgetItem(QStringList{FscText::tr("Recent connections")});
        recent->setData(0,kSiteTypeRole,kFavorites);
        recent->setFlags(Qt::ItemIsEnabled);
        sites->insertTopLevelItem(favorites?2:1,recent);
        recent->setExpanded(true);
      }
      auto *link=byId.value(id)->clone();
      link->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
      recent->addChild(link);
    }
  };
  reloadSites();

  auto actualFolderPath = [](QTreeWidgetItem * item) {
    QStringList parts;
    for (QTreeWidgetItem * p = item ? item->parent() : nullptr; p != nullptr; p = p->parent())
      if (p->data(0, kSiteTypeRole).toInt() == kFolderItem) parts.prepend(p->text(0));
    return parts.join('/');
  };
  sites->afterDrop = [&] {
    const auto before = folderStyle::read();
    QVariantMap after;
    folders.clear();
    QStringList paths;
    std::function<void(QTreeWidgetItem *, const QString &)> persist = [&](QTreeWidgetItem * parent, const QString & parentPath) {
      for (int i = 0; i < parent->childCount(); ++i)
      {
        QTreeWidgetItem * item = parent->child(i);
        const QString path = parentPath.isEmpty() ? item->text(0) : parentPath + "/" + item->text(0);
        if (item->data(0, kSiteTypeRole).toInt() == kFolderItem)
        {
          paths.append(path);
          const auto old = item->data(0, Qt::UserRole + 2).toString();
          if (before.contains(old)) after.insert(path, before.value(old));
          item->setData(0, Qt::UserRole + 2, path);
          folders.insert(path, item);
          persist(item, path);
        }
        else if (item->data(0, kSiteTypeRole).toInt() == kSiteItem)
          setSavedSiteFolder(item->data(0, Qt::UserRole).toString(), parentPath);
      }
    };
    persist(sites->invisibleRootItem(), QString());
    QSettings().setValue("folderStyles", after);
    saveFolderPaths(paths);
  };

  // Right: Session group.
  auto * tabs = new QTabWidget;
  tabs->setObjectName("siteProperties");
  tabs->setUsesScrollButtons(true);
  tabs->setMinimumWidth(290);
  split->addWidget(tabs);
  split->setStretchFactor(0,0);
  split->setStretchFactor(1,1);
  auto page = [&](QString title) {
    auto * area = new QScrollArea;
    area->setWidgetResizable(true);
    area->setFrameShape(QFrame::NoFrame);
    auto * body = new QWidget;
    area->setWidget(body);
    tabs->addTab(area, title);
    return body;
  };
  auto * session = page(FscText::tr("Connection"));
  auto * appearance = new QVBoxLayout(page(FscText::tr("Appearance")));
  auto * organization = new QVBoxLayout(page(FscText::tr("Organization")));
  auto * transfer = new QVBoxLayout(page(FscText::tr("Transfer")));
  auto * folderPage = new QVBoxLayout(page(FscText::tr("Folder")));
  for (auto *layout : {appearance,organization,transfer,folderPage})
    layout->setAlignment(Qt::AlignTop);
  auto * grid = new QGridLayout(session);
  auto * proto = new QComboBox;
  proto->setObjectName("loginProtocol");
  proto->addItem("SFTP"); proto->addItem("SCP"); proto->addItem("FTP");
  proto->addItem("WebDAV"); proto->addItem("Amazon S3");
  proto->addItem(FscText::tr("Cloud storage (rclone)"));
  auto * enc = new QComboBox;
  enc->setObjectName("loginEncryption");
  auto * encLabel = new QLabel(FscText::tr("Encryption:"));
  auto * host = new QLineEdit; host->setPlaceholderText(FscText::tr("hostname or IP"));
  auto * port = new QSpinBox; port->setObjectName("loginPort"); port->setRange(1, 65535); port->setValue(22);
  auto * user = new QLineEdit; user->setPlaceholderText(FscText::tr("username"));
  auto * pass = new QLineEdit; pass->setEchoMode(QLineEdit::Password); pass->setPlaceholderText(FscText::tr("password (or key passphrase)"));
  host->setObjectName("loginHost");
  user->setObjectName("loginUser");
  pass->setObjectName("loginPassword");
  auto * keyEdit = new QLineEdit; keyEdit->setPlaceholderText(FscText::tr("(optional) SSH private key"));
  keyEdit->setObjectName("loginKey");
  keyEdit->setAccessibleName(FscText::tr("Private key:"));
  auto * keyLabel = new QLabel(FscText::tr("Private key:"));
  auto * keyWidget = keyRow(&dlg, keyEdit);

  // WinSCP's Session box: captions above the fields - protocol (and encryption), host + port,
  // user + password - then Save on the left and Advanced on the right.
  auto caption = [](const QString & text, QWidget * buddy) { auto * l = new QLabel(text); l->setBuddy(buddy); return l; };
  grid->setVerticalSpacing(3); grid->setHorizontalSpacing(10);
  grid->addWidget(caption(FscText::tr("&File protocol:"), proto), 0, 0);
  encLabel->setText(FscText::tr("&Encryption:")); encLabel->setBuddy(enc);
  grid->addWidget(encLabel, 0, 1, 1, 2);
  grid->addWidget(proto, 1, 0);
  grid->addWidget(enc, 1, 1, 1, 2);
  grid->setRowMinimumHeight(2, 8);
  auto *hostLabel=caption(FscText::tr("&Host name:"),host);
  grid->addWidget(hostLabel,3,0,1,2);
  grid->addWidget(caption(FscText::tr("Po&rt number:"), port), 3, 2);
  grid->addWidget(host, 4, 0, 1, 2);
  grid->addWidget(port, 4, 2);
  grid->setRowMinimumHeight(5, 8);
  grid->addWidget(caption(FscText::tr("&User name:"), user), 6, 0);
  grid->addWidget(caption(FscText::tr("&Password:"), pass), 6, 1, 1, 2);
  grid->addWidget(user, 7, 0);
  grid->addWidget(pass, 7, 1, 1, 2);
  auto *cloudRow=new QWidget;
  auto *cloudLayout=new QVBoxLayout(cloudRow);
  cloudLayout->setContentsMargins(0,0,0,0);
  auto *cloud=new QComboBox;
  cloud->setObjectName("cloud");
  auto *createCloud=new QPushButton(FscText::tr("New cloud storage"));
  createCloud->setAutoDefault(false);
  createCloud->setObjectName("cloudNew");
  auto *cloudNote=new QLabel;
  cloudNote->setWordWrap(true);
  cloudNote->setTextFormat(Qt::PlainText);
  cloudLayout->addWidget(cloud);
  cloudLayout->addWidget(createCloud);
  cloudLayout->addWidget(cloudNote);
  QList<QWidget*> nativeFields;
  for (int r : {3,4,6,7}) for (int c : {0,2})
    nativeFields.append(grid->itemAtPosition(r,c)->widget());
  grid->addWidget(cloudRow,3,0,5,3);
  auto loadCloud=[&](const QString &selected) {
    QSignalBlocker block(cloud);
    cloud->clear();
    QList<cloudstorage::Storage> all;
    QString error;
    const bool ready=cloudstorage::available();
    createCloud->setEnabled(ready);
    if (ready && cloudstorage::list(&dlg,all,&error))
      for (const auto &entry:all) cloud->addItem(entry.name+" ("+entry.type+")",entry.name);
    cloudNote->setText(!ready ? FscText::tr("Bundled rclone is missing or cannot be started.") :
      error.isEmpty() ? QString() : FscText::tr("Cannot read the rclone configuration."));
    cloud->setCurrentIndex(cloud->findData(selected));
    host->setText(selected);
  };
  QObject::connect(cloud,&QComboBox::activated,&dlg,[&]{host->setText(cloud->currentData().toString());});
  QObject::connect(createCloud,&QPushButton::clicked,&dlg,[&]{
    const auto name=cloudstorage::add(&dlg);
    if (!name.isEmpty()) loadCloud(name);
  });
  grid->setRowMinimumHeight(8, 8);
  keyLabel->setText(FscText::tr("Private &key:")); keyLabel->setBuddy(keyEdit);
  grid->addWidget(keyLabel, 9, 0, 1, 3);
  grid->addWidget(keyWidget, 10, 0, 1, 3);
  auto *s3Box=new QWidget;
  auto *s3Form=new QFormLayout(s3Box);
  s3Form->setRowWrapPolicy(QFormLayout::WrapLongRows);
  s3Form->setContentsMargins(0,0,0,0);
  auto *region=new QLineEdit("us-east-1");
  region->setObjectName("s3Region");
  auto *style=new QComboBox;
  style->setObjectName("s3Style");
  style->addItems({FscText::tr("Path"),FscText::tr("Virtual host")});
  auto *token=new QLineEdit;
  token->setEchoMode(QLineEdit::Password);
  token->setObjectName("s3Token");
  s3Form->addRow(FscText::tr("Region"),region);
  s3Form->addRow(FscText::tr("Bucket addressing"),style);
  s3Form->addRow(FscText::tr("Session token (not saved)"),token);
  grid->addWidget(s3Box,9,0,2,3);
  grid->setRowMinimumHeight(11, 10);
  // Advanced settings: a button + a line saying what is configured, so a tunnel or proxy is never
  // an invisible property of the site.
  auto * saveBtn = new QPushButton(FscText::tr("&Save\xE2\x80\xA6"));
  auto * advBtn = new QPushButton(FscText::tr("&Advanced\xE2\x80\xA6"));
  saveBtn->setObjectName("saveSite");
  advBtn->setObjectName("advancedSite");
  auto * color = new QComboBox;
  color->setObjectName("tabColor");
  for (const auto & choice : tabColor::choices)
    color->addItem(tabColor::swatch(choice.value), FscText::tr(choice.name), QString(choice.value));
  auto *colorLabel = caption(FscText::tr("Tab and symbol color:"), color);
  auto * notes = new QPlainTextEdit;
  notes->setObjectName("siteNotes");
  notes->setTabChangesFocus(true);
  notes->setFixedHeight(notes->fontMetrics().lineSpacing() * 3 + 12);
  auto *notesLabel = caption(FscText::tr("Notes:"), notes);
  auto * warning = new QLabel(FscText::tr("Local plain text. Do not enter credentials here."));
  warning->setWordWrap(true);

  auto * sessionBtns = new QHBoxLayout;
  auto *encryption=new QPushButton(FscText::tr("File encryption…"));
  encryption->setObjectName("fileEncryption");
  encryption->setAutoDefault(false);
  sessionBtns->addWidget(encryption);
  sessionBtns->addStretch(1); sessionBtns->addWidget(advBtn);
  grid->addLayout(sessionBtns, 14, 0, 1, 3);
  auto * advSummary = new QLabel; advSummary->setStyleSheet("color: gray;"); advSummary->setWordWrap(true);
  grid->addWidget(advSummary, 15, 0, 1, 3);
  grid->setRowStretch(16, 1);
  grid->setColumnStretch(0, 3); grid->setColumnStretch(1, 2); grid->setColumnStretch(2, 1);


  auto currentProtocol = [&]() { return kProtocols[qBound(0, proto->currentIndex(), 5)]; };
  // The form's encryption choice as (tls, ftpExplicit).
  auto currentTls = [&]() { return enc->currentIndex() > 0; };
  auto currentFtpExplicit = [&]() { return enc->currentIndex() != 2; };
  auto refreshSummary = [&] {
    engine::ConnectOptions tmp = adv; tmp.protocol = currentProtocol();
    QString sum = routeSummary(tmp);
    advSummary->setText(sum.isEmpty() ? FscText::tr("Direct connection") : sum);
  };

  bool leftCloud=false;
  bool loading = false;   // true while the form is being filled programmatically: no default-port side effects
  // Rebuild the Encryption choices for a protocol; key file applies to SSH protocols only.
  auto applyProtocol = [&](engine::Protocol pr, bool tls, bool ftpExplicit) {
    enc->blockSignals(true);
    enc->clear();
    enc->addItem(FscText::tr("No encryption"));
    if (pr == engine::Protocol::Ftp) { enc->addItem(FscText::tr("TLS/SSL Explicit encryption")); enc->addItem(FscText::tr("TLS/SSL Implicit encryption")); }
    else if (!isSsh(pr)) enc->addItem(FscText::tr("TLS/SSL"));
    enc->setCurrentIndex(!tls ? 0 : (pr == engine::Protocol::Ftp && !ftpExplicit) ? 2 : 1);
    enc->blockSignals(false);
    const bool remoteCloud=pr==engine::Protocol::Rclone;
    for (auto *widget:nativeFields) widget->setVisible(!remoteCloud);
    cloudRow->setVisible(remoteCloud);
    advBtn->setVisible(!remoteCloud);
    encLabel->setVisible(!remoteCloud && !isSsh(pr)); enc->setVisible(!remoteCloud && !isSsh(pr));
    const bool s3=pr==engine::Protocol::S3;
    s3Box->setVisible(s3);
    encryption->setVisible(pr==engine::Protocol::Sftp);
    hostLabel->setText(s3 ? FscText::tr("S3 endpoint") : FscText::tr("&Host name:"));
    if (!s3) token->clear();
    keyLabel->setVisible(isSsh(pr)); keyWidget->setVisible(isSsh(pr));
  };
  QObject::connect(proto, &QComboBox::currentIndexChanged, &dlg, [&](int) {
    engine::Protocol pr = currentProtocol();
    const bool tls = (pr == engine::Protocol::S3);        // S3 is HTTPS unless told otherwise (as in WinSCP)
    if (!loading && (pr==engine::Protocol::Rclone || !cloudRow->isHidden())) {
      leftCloud=true;
      host->clear(); user->clear(); pass->clear(); pass->setModified(true); keyEdit->clear();
      adv=engine::ConnectOptions{};
      if (pr==engine::Protocol::Rclone) loadCloud({});
    }
    applyProtocol(pr, tls, true);
    if (!loading) port->setValue(defaultPort(pr, tls, true));
    refreshSummary();
  });
  QObject::connect(enc, &QComboBox::currentIndexChanged, &dlg, [&](int) {
    if (loading) return;
    // move between the protocol's standard ports, but leave a custom port alone
    engine::Protocol pr = currentProtocol();
    const int ports[] = { defaultPort(pr, false, true), defaultPort(pr, true, true), defaultPort(pr, true, false) };
    if (port->value() == ports[0] || port->value() == ports[1] || port->value() == ports[2])
      port->setValue(defaultPort(pr, currentTls(), currentFtpExplicit()));
  });

  // form <-> options
  auto setForm = [&](const engine::ConnectOptions & o) {
    loading = true;
    leftCloud=false;
    proto->setCurrentIndex(protocolIndex(o.protocol));
    applyProtocol(o.protocol, o.tls, o.ftpExplicitTls);
    host->setText(u8(o.host));
    if (o.protocol==engine::Protocol::Rclone) loadCloud(u8(o.host));
    port->setValue(o.port > 0 ? o.port : defaultPort(o.protocol, o.tls, o.ftpExplicitTls));
    user->setText(u8(o.user));
    pass->setText(u8(o.password));
    region->setText(u8(o.s3Region));
    style->setCurrentIndex(o.s3Virtual ? 1 : 0);
    token->clear();
    keyEdit->setText(u8(o.keyFile));
    color->setCurrentIndex(qMax(0, color->findData(u8(o.tabColor))));
    adv = o;
    encryption->setText(o.encryptFiles ? FscText::tr("File encryption enabled…") : FscText::tr("File encryption…"));
    loading = false;
    refreshSummary();
  };
  auto getForm = [&]() {
    engine::ConnectOptions o = adv;          // advanced members
    o.tabColor = s8(color->currentData().toString());
    o.protocol = currentProtocol();
    o.host = s8(host->text().trimmed());
    if (o.protocol==engine::Protocol::Rclone) {
      engine::ConnectOptions clean;
      clean.protocol=o.protocol;
      clean.host=o.host;
      clean.port=0;
      clean.tabColor=o.tabColor;
      clean.siteId=o.siteId;
      clean.localDir=o.localDir;
      clean.remoteDir=o.remoteDir;
      return clean;
    }
    o.port = port->value();
    o.user = s8(user->text());
    o.password = s8(pass->text());
    if (o.host!=adv.host || o.port!=adv.port || o.user!=adv.user || o.protocol!=adv.protocol) {
      o.forwardAgent=false;
      o.proxyProgramApproved=false;
    }
    o.s3Token.clear();
    if (o.protocol==engine::Protocol::S3) {
      o.s3Region=s8(region->text().trimmed());
      o.s3Virtual=style->currentIndex()==1;
      o.s3Token=s8(token->text());
    }
    o.keyFile = isSsh(o.protocol) ? s8(keyEdit->text().trimmed()) : std::string();
    o.tls = !isSsh(o.protocol) && currentTls();
    o.ftpExplicitTls = currentFtpExplicit();
    return o;
  };

  // Selection only loads connection metadata. Keep untouched fields in their
  // original store, even if the user edits another field while it is locked.
  QString sourceSite;
  siteFields::Fields draft;
  QSet<QString> manual;
  bool advancedEdited = false;
  auto unchangedFields = [&] {
    QStringList keys;
    if (!sourceSite.isEmpty() && currentProtocol()!=engine::Protocol::Rclone && !leftCloud)
    {
      if (!pass->isModified()) keys << "pass";
      if (!advancedEdited) keys << "proxyPass" << "tunnelPass";
    }
    return keys;
  };
  auto resolve = [&](engine::ConnectOptions & o, bool advancedOnly) {
    if (!resolveFileKey(o)) return false;
    const QStringList keys = unchangedFields();
    engine::ConnectOptions saved;
    if (!keys.isEmpty() && !readSite(sourceSite,saved,false,false)) return false;
    secrets::askAgain();
    QSettings settings;
    auto read = [&](const QString & key, std::string & target) {
      if (!keys.contains(key)) return true;
      if (saved.siteId!=o.siteId || !sameRecipient(saved,o,key)) { target.clear(); return true; }
      bool ok = true;
      const QString stored = settings.value("sites/" + sourceSite + "/" + key).toString();
      target = s8(secrets::fromStored(sourceSite, key, stored, &dlg, &ok));
      return ok;
    };
    return (advancedOnly || read("pass", o.password))
        && read("proxyPass", o.proxyPassword) && read("tunnelPass", o.tunnelPassword);
  };
  // Notes are never part of ConnectOptions. Saving only a note must not
  // resolve credentials, rewrite defaults or drop unrecognized profile keys.
  bool formEdited = false;
  auto edited = [&] { if (!loading) formEdited = true; };
  for (auto * field : {host, user, pass, keyEdit})
    QObject::connect(field, &QLineEdit::textChanged, &dlg, edited);
  for (auto * box : {proto, enc, color})
    QObject::connect(box, &QComboBox::currentIndexChanged, &dlg, edited);
  QObject::connect(port, &QSpinBox::valueChanged, &dlg, edited);
  auto validS3=[&] {
    if (engine::validS3Options(getForm())) return true;
    appMessage(&dlg,FscText::tr("S3 endpoint"),FscText::tr("Enter a host without a URL scheme, a valid region and a single-line token. Virtual hosts require a DNS name without an SSH tunnel."));
    return false;
  };
  QObject::connect(region,&QLineEdit::textEdited,&dlg,edited);
  QObject::connect(style,&QComboBox::currentIndexChanged,&dlg,edited);
  QObject::connect(host,&QLineEdit::textEdited,token,&QLineEdit::clear);
  QObject::connect(user,&QLineEdit::textEdited,token,&QLineEdit::clear);
  QObject::connect(port,&QSpinBox::valueChanged,token,&QLineEdit::clear);
  QObject::connect(token,&QLineEdit::textEdited,&dlg,edited);
  QString draftSymbol;
  auto saveForm = [&](const QString & name) {
    if (!validS3()) return false;
    auto saveNote = [&] {
      QSettings s;
      const auto key = "sites/" + name + "/note";
      if (notes->toPlainText().isEmpty()) s.remove(key); else s.setValue(key, notes->toPlainText());
      s.sync();
      return s.status() == QSettings::NoError;
    };
    if (name == sourceSite && !formEdited && !advancedEdited) return saveNote();
    auto o = getForm();
    if (name != sourceSite && !resolve(o, false)) return false;
    if (!writeSite(name, o, sourceSite, unchangedFields())) return false;
    if (sourceSite.isEmpty() && !draftSymbol.isEmpty())
      QSettings().setValue("sites/" + name + "/symbol", draftSymbol);
    return saveNote();
  };
  QObject::connect(encryption,&QPushButton::clicked,&dlg,[&] {
    QDialog d(&dlg);
    d.setWindowTitle(FscText::tr("File encryption key"));
    auto *lay=new QVBoxLayout(&d);
    auto *enabled=new QCheckBox(FscText::tr("Encrypt new SFTP files and names"));
    auto *key=new QLineEdit(u8(adv.fileKey));
    key->setObjectName("fileKey");
    key->setEchoMode(QLineEdit::Password);
    key->setPlaceholderText(FscText::tr("64 hexadecimal digits"));
    auto *generate=new QPushButton(FscText::tr("Generate key"));
    generate->setObjectName("generateFileKey");
    auto *show=new QCheckBox(FscText::tr("Show key"));
    auto *store=new QCheckBox(FscText::tr("Save in the system keychain"));
    auto *warning=new QLabel(FscText::tr("Back up the key separately. Losing it makes encrypted files unreadable. Existing files keep their encryption status."));
    warning->setWordWrap(true);
    enabled->setChecked(adv.encryptFiles);
    store->setEnabled(keychain::available());
    store->setChecked(adv.storeFileKey);
    lay->addWidget(enabled);lay->addWidget(key);lay->addWidget(show);lay->addWidget(generate);
    lay->addWidget(store);lay->addWidget(warning);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    lay->addWidget(buttons);
    QObject::connect(show,&QCheckBox::toggled,&d,[&](bool on){key->setEchoMode(on?QLineEdit::Normal:QLineEdit::Password);});
    QObject::connect(generate,&QPushButton::clicked,&d,[&]{
      if ((adv.encryptFiles || !key->text().isEmpty()) &&
          QMessageBox::question(&d,d.windowTitle(),warning->text(),QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
      enabled->setChecked(true);
      key->setText(u8(engine::generateFileKey()));
      show->setChecked(true);
    });
    QObject::connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&d,[&]{
      if (enabled->isChecked() && !engine::validFileKey(s8(key->text())) &&
          !(adv.storeFileKey && store->isChecked() && key->text().isEmpty())) {
        QMessageBox::warning(&d,d.windowTitle(),key->placeholderText());return;
      }
      d.accept();
    });
    if (d.exec()!=QDialog::Accepted) return;
    adv.encryptFiles=enabled->isChecked();
    adv.fileKey=adv.encryptFiles ? s8(key->text()) : std::string();
    adv.storeFileKey=adv.encryptFiles && store->isChecked();
    encryption->setText(adv.encryptFiles ? FscText::tr("File encryption enabled…") : FscText::tr("File encryption…"));
    formEdited=true;
  });
  QObject::connect(advBtn, &QPushButton::clicked, &dlg, [&] {
    engine::ConnectOptions tmp = getForm();
    auto pickerCredentials=[&](engine::ConnectOptions &options) {
      if (sourceSite.isEmpty() || pass->isModified()) return true;
      engine::ConnectOptions saved;
      if (!readSite(sourceSite,saved,false)) return false;
      // Never forward a saved password to a newly edited endpoint.
      if (saved.siteId!=options.siteId || saved.host!=options.host || saved.user!=options.user ||
          saved.protocol!=options.protocol || saved.port!=options.port || saved.tls!=options.tls ||
          saved.ftpExplicitTls!=options.ftpExplicitTls) return true;
      return resolve(options,false);
    };
    if (resolve(tmp, true) && showAdvancedDialog(&dlg, tmp,pickerCredentials))
    {
      if (adv.localDir!=tmp.localDir) manual.insert("localDir");
      if (adv.remoteDir!=tmp.remoteDir) manual.insert("remoteDir");
      adv = tmp; advancedEdited = true; refreshSummary();
    }
  });

  {
    engine::ConnectOptions initial;
    if (preset != nullptr) initial = *preset;
    setForm(initial);
  }
  sites->setCurrentItem(newSite, 0, QItemSelectionModel::ClearAndSelect);

  siteFields::Fields chosenTemplate;
  auto *missingTemplate=new QLabel(folderDefaults::warning());
  missingTemplate->setWordWrap(true);
  missingTemplate->hide();
  siteColumn->addWidget(missingTemplate);
  QObject::connect(port,&QSpinBox::valueChanged,&dlg,[&]{if (!loading) manual.insert("port");});
  for (auto *field:{proto,enc}) QObject::connect(field,&QComboBox::currentIndexChanged,&dlg,[&]{
    if (!loading) manual.insert("protocol");
  });
  auto applyDraft=[&](QString folder,bool preserve) {
    auto effective=folderDefaults::resolve(folder);
    effective.overlay(chosenTemplate,FscText::tr("Template"));
    const auto &fields=effective.values;
    auto o=preserve?getForm():engine::ConnectOptions{};
    if (!manual.contains("protocol")) {
      const int choice=fields.value("protocol",0).toInt();
      o.protocol=choice==7?engine::Protocol::WebDav:choice==5 || choice==6?engine::Protocol::Ftp:
                 kProtocols[qBound(0,choice,4)];
      o.tls=choice>=4;
      o.ftpExplicitTls=choice!=6;
    }
    if (!manual.contains("port"))
      o.port=fields.value("port",defaultPort(o.protocol,o.tls,o.ftpExplicitTls)).toInt();
    if (!manual.contains("localDir")) o.localDir=s8(fields.value("localDir").toString());
    if (!manual.contains("remoteDir")) o.remoteDir=s8(fields.value("remoteDir").toString());
    const auto savedToken=token->text();
    setForm(o);
    if (preserve && o.protocol==engine::Protocol::S3) token->setText(savedToken);
    draft=fields;
    missingTemplate->setVisible(effective.missing);
  };
  bool folderDraft = false;
  std::function<bool(QTreeWidgetItem *)> leaveForm;
  QObject::connect(sites, &QTreeWidget::currentItemChanged, &dlg, [&](QTreeWidgetItem * cur, QTreeWidgetItem *previous) {
    // Saving may queue a tree rebuild while a subsequent modal question runs.
    QPersistentModelIndex target=sites->currentIndex();
    QPersistentModelIndex outgoing=sites->indexFromItem(previous);
    const bool proceed=!previous || reloading || !leaveForm || leaveForm(previous);
    if (cur && !target.isValid()) return;
    if (!proceed && outgoing.isValid()) {
      QSignalBlocker block(sites);
      sites->setCurrentItem(previous, 0, QItemSelectionModel::ClearAndSelect);
      return;
    }
    folderDraft = false;
    tabs->setCurrentIndex(0);
    const bool folder=cur && cur->data(0,kSiteTypeRole).toInt()==kFolderItem;
    const bool keep=folder && previous && (previous==newSite || previous->data(0,kSiteTypeRole).toInt()==kFolderItem);
    if (!keep) { manual.clear(); chosenTemplate.clear(); draftSymbol.clear(); }
    if (!keep) formEdited = false;
    if (folder) {
      sourceSite.clear();
      if (!keep) {
        notes->clear();
        advancedEdited=false;
        pass->setPlaceholderText(FscText::tr("password (or key passphrase)"));
      }
      applyDraft(cur->data(0,Qt::UserRole+2).toString(),keep);
      return;
    }
    missingTemplate->hide();
    draft.clear();
    sourceSite.clear();
    advancedEdited = false;
    engine::ConnectOptions o;
    if (cur && cur->data(0, kSiteTypeRole).toInt() == kSiteItem)
    {
      const QString n = cur->data(0, Qt::UserRole).toString();
      if (readSite(n, o, false)) sourceSite = n;
    }
    setForm(o);
    formEdited = false;
    notes->setPlainText(sourceSite.isEmpty() ? QString() : QSettings().value("sites/" + sourceSite + "/note").toString());
    const bool saved = !sourceSite.isEmpty() && QSettings().contains("sites/" + sourceSite + "/pass");
    pass->setPlaceholderText(saved ? FscText::tr("Saved password") : FscText::tr("password (or key passphrase)"));
  });
  QObject::connect(sites, &QTreeWidget::itemDoubleClicked, &dlg, [&](QTreeWidgetItem * it, int) {
    if (it && it->data(0, kSiteTypeRole).toInt() == kSiteItem) dlg.accept();
  });

  // Bottom buttons, as in WinSCP: Manage (the selected site) on the left, Login / Close on the right.
  auto * btnRow = new QHBoxLayout;
  auto * manageBtn = new QPushButton(FscText::tr("&Manage"));
  auto * manageMenu = new QMenu(manageBtn);
  manageMenu->setObjectName("siteManagement");
  // Shared ownership keeps actions alive across context menu rebuilds.
  auto *actions = new QMenu(&dlg);
  auto *importOther = actions->addAction(FscText::tr("Import FileZilla, WinSCP or Cyberduck…"),&dlg,[&] {
    const auto title=FscText::tr("Import connections");
    const auto path=QFileDialog::getOpenFileName(&dlg,title,QDir::homePath(),"*.xml *.ini *.duck *.plist");
    if (path.isEmpty()) return;
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly)) {
      appMessage(&dlg,title,FscText::tr("Could not read the file."));
      return;
    }
    const auto entries=siteImport::parse(file.read(8*1024*1024+1));
    if (file.error()!=QFile::NoError || entries.isEmpty()) {
      appMessage(&dlg,title,FscText::tr("No valid connections found. Choose a FileZilla XML, WinSCP INI or Cyberduck XML bookmark up to 8 MB."));
      return;
    }
    if (siteImport::preview(&dlg,entries)) reloadSites();
  });
  auto * actImportWebSsh = actions->addAction(FscText::tr("Import &WebSSH JSON…"));
  auto * actImport = actions->addAction(FscText::tr("&Import SSH sessions\xE2\x80\xA6"));
  auto * actNewFolder = actions->addAction(FscText::tr("New &Folder\xE2\x80\xA6"));
  actNewFolder->setObjectName("createFolder");
  auto * actDuplicate = actions->addAction(FscText::tr("D&uplicate…"));
  actDuplicate->setObjectName("duplicateSite");
  auto * actTransfers = actions->addAction(FscText::tr("Transfer defaults…"));
  auto * actResetHistory = actions->addAction(FscText::tr("Reset sync history…"));
  auto * actRename = actions->addAction(FscText::tr("&Rename\xE2\x80\xA6"));
  auto *forgetRecent=actions->addAction(FscText::tr("Remove from recent connections"));
  auto *clearRecent=actions->addAction(FscText::tr("Clear recent connections"));
  auto *smart = actions->addAction(FscText::tr("Smart folders"),&dlg,[&] {
    if (smartFolders::edit(&dlg)) {
      reloadSites();
      sites->setCurrentItem(newSite);
    }
  });
  auto *folderSettings=actions->addAction(FscText::tr("Folder defaults"));
  auto *templates=actions->addAction(FscText::tr("Connection templates"));
  auto *bulkEdit=actions->addAction(FscText::tr("Edit connections"));
  auto *editTags=actions->addAction(FscText::tr("Edit tags…"));
  auto * addFavorite = actions->addAction(FscText::tr("Add to Favorites"));
  auto * removeFavorite = actions->addAction(FscText::tr("Remove from Favorites"));
  auto * symbols = actions->addMenu(FscText::tr("Symbol"));
  auto * colorMenu = actions->addMenu(FscText::tr("Tab Color"));
  auto * folderColor = actions->addMenu(FscText::tr("Folder Color"));
  auto * folderSymbol = actions->addMenu(FscText::tr("Folder Symbol"));
  auto * openFolder = actions->addAction(FscText::tr("Open all sites in tabs"));
  openFolder->setVisible(false);
  auto * actMove = actions->addAction(FscText::tr("&Move to…"));
  auto * actDelete = actions->addAction(FscText::tr("&Delete"));
  // Mac keyboards send Backspace for the key labelled Delete.
  actDelete->setShortcuts({Qt::SHIFT | Qt::Key_Delete, Qt::ALT | Qt::Key_Delete,
                           Qt::SHIFT | Qt::Key_Backspace, Qt::ALT | Qt::Key_Backspace});
  actDelete->setShortcutContext(Qt::WidgetShortcut);
  actDelete->setAutoRepeat(false);
  shortcuts::attach("deleteSite",actDelete);
  sites->addAction(actDelete);
  manageBtn->setMenu(manageMenu);
  btnRow->addWidget(manageBtn);
  auto currentSiteName = [&]() {
    QTreeWidgetItem * item = sites->currentItem();
    return item && item->data(0, kSiteTypeRole).toInt() == kSiteItem
      ? item->data(0, Qt::UserRole).toString() : QString();
  };
  auto currentFolder = [&]() {
    QTreeWidgetItem * item = sites->currentItem();
    if (item == nullptr || item == newSite) return QString();
    if (item->data(0, kSiteTypeRole).toInt() == kFolderItem)
      return actualFolderPath(item).isEmpty() ? item->text(0) : actualFolderPath(item) + "/" + item->text(0);
    if (!currentSiteName().isEmpty())
      return savedSiteFolder(currentSiteName());
    return actualFolderPath(item);
  };
  auto *backup = actions->addAction(FscText::tr("Encrypted site backup…"),&dlg,[&] {
    siteBackup::backup(&dlg,sites->selectedSites());
  });
  auto *restore = actions->addAction(FscText::tr("Restore encrypted site backup…"),&dlg,[&] {
    if (siteBackup::importBackup(&dlg)) reloadSites();
  });
  auto *duplicates=actions->addAction(FscText::tr("Find duplicate sites…"),&dlg,[&] {
    if (siteMerge::preview(&dlg,currentSiteName(),status)) reloadSites();
  });
  auto *exportSites=actions->addAction(FscText::tr("Export selected FreeSCP sites…"),&dlg,[&] {
    const auto *item=sites->currentItem();
    const bool folder=item && item->data(0,kSiteTypeRole).toInt()==kFolderItem;
    const auto doc=siteExchange::collect(sites->selectedSites(),folder?currentFolder():QString());
    const auto bytes=QJsonDocument(doc).toJson(QJsonDocument::Compact);
    const auto title=FscText::tr("Export FreeSCP sites");
    if (!siteExchange::valid(doc) || bytes.size()>siteExchange::limit) {
      appMessage(&dlg,title,FscText::tr("Invalid or oversized site selection."));
      return;
    }
    if (!siteExchange::preview(&dlg,doc,false)) return;
    const auto path=QFileDialog::getSaveFileName(&dlg,title,"FreeSCP-sites.json","*.json");
    if (!path.isEmpty() && !siteExchange::write(path,bytes))
      appMessage(&dlg,title,FscText::tr("Could not write the file."));
  });
  auto *importFree = actions->addAction(FscText::tr("Import FreeSCP sites…"),&dlg,[&] {
    const auto title=FscText::tr("Import FreeSCP sites");
    const auto path=QFileDialog::getOpenFileName(&dlg,title,QDir::homePath(),"*.json");
    if (path.isEmpty()) return;
    QFile file(path);
    QByteArray data;
    if (QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly)) data=file.read(siteExchange::limit+1);
    const auto doc=QJsonDocument::fromJson(data).object();
    if (file.error()!=QFile::NoError || data.size()>siteExchange::limit || !siteExchange::valid(doc))
      appMessage(&dlg,title,FscText::tr("Invalid or unsupported FreeSCP site file (maximum 8 MB)."));
    else if (siteExchange::preview(&dlg,doc,true)) reloadSites();
  });
  auto selectSite = [&](const QString & name) {
    std::function<bool(QTreeWidgetItem *)> find = [&](QTreeWidgetItem * parent) {
      for (int i = 0; i < parent->childCount(); ++i)
      {
        QTreeWidgetItem * item = parent->child(i);
        if (item->data(0, kSiteTypeRole).toInt() == kSiteItem
            && item->data(0, Qt::UserRole).toString() == name)
        {
          for (auto * folder = item->parent(); folder; folder = folder->parent())
            folder->setExpanded(true);
          sites->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect);
          sites->scrollToItem(item);
          return true;
        }
        if (find(item)) return true;
      }
      return false;
    };
    find(sites->invisibleRootItem());
  };
  auto currentSyncKey = [&]() -> QString {
    const auto name = currentSiteName();
    if (name.isEmpty()) return {};
    const auto id = QSettings().value("sites/" + name + "/siteId").toString();
    return QUuid(id).isNull() ? QString() : "sync/sites/" + id;
  };
  QObject::connect(actTransfers, &QAction::triggered, &dlg, [&] {
    engine::ConnectOptions site;
    if (readSite(currentSiteName(), site, false)) editProfileTransfers(&dlg, u8(site.siteId));
  });
  QObject::connect(actResetHistory, &QAction::triggered, &dlg, [&] {
    directorySync::confirmReset(&dlg, currentSyncKey(), FscText::tr("all folder pairs of “%1”").arg(currentSiteName()));
  });
  auto *productionAction=actions->addAction(FscText::tr("Production"));
  productionAction->setObjectName("productionProfile");
  productionAction->setCheckable(true);
  QObject::connect(productionAction,&QAction::triggered,&dlg,[&](bool on){
    const auto name=currentSiteName();
    engine::ConnectOptions profile;
    if (name.isEmpty() || !readSite(name,profile,false)) return;
    const auto id=u8(profile.siteId);
    if (!on && QMessageBox::question(&dlg,FscText::tr("Production"),
          FscText::tr("Remove production protection from %1?").arg(name),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) {
      productionAction->setChecked(true);
      return;
    }
    if (!production::set(id,on))
      QMessageBox::warning(&dlg,FscText::tr("Production"),FscText::tr("Could not save the production setting."));
    reloadSites();
    selectSite(name);
  });
  auto updateActions = [&] {
    auto * item = sites->currentItem();
    const int count = sites->selectedSites().size();
    const bool multi = count > 1;
    const bool saved = count == 1 && !currentSiteName().isEmpty();
    const bool folder = item && item->data(0, kSiteTypeRole).toInt() == kFolderItem;
    actTransfers->setEnabled(saved);
    productionAction->setEnabled(saved);
    productionAction->setChecked(saved && production::marked(QSettings().value("sites/"+currentSiteName()+"/siteId").toString()));
    actMove->setEnabled(count > 0);
    color->setEnabled(!multi && (!folder || folderDraft));
    notes->setEnabled(!multi && (!folder || folderDraft));
    saveBtn->setEnabled(!multi);
    advBtn->setEnabled(!multi);
    actNewFolder->setEnabled(!multi);
    actRename->setEnabled(!multi && (saved || folder));
    actDuplicate->setEnabled(saved);
    actDelete->setEnabled(count > 0 || (folder && item->isSelected()));
  };
  QObject::connect(forgetRecent,&QAction::triggered,&dlg,[&] {
    for (const auto &name:sites->selectedSites())
      recentSites::forget(QSettings().value("sites/"+name+"/siteId").toString());
    reloadSites();
    sites->setCurrentItem(newSite);
  });
  QObject::connect(clearRecent,&QAction::triggered,&dlg,[&] {
    recentSites::store({});
    reloadSites();
    sites->setCurrentItem(newSite);
  });
  QObject::connect(folderSettings,&QAction::triggered,&dlg,[&] {
    const auto path=currentFolder();
    if (!path.isEmpty() && folderDefaults::edit(&dlg,path)) applyDraft(path,true);
  });
  QObject::connect(templates,&QAction::triggered,&dlg,[&] {
    const auto fields=siteTemplates::choose(&dlg,sites->selectedSites().size()==1?currentSiteName():QString());
    if (fields.isEmpty()) return;
    if (!sites->currentItem() || sites->currentItem()->data(0,kSiteTypeRole).toInt()!=kFolderItem)
      sites->setCurrentItem(newSite,0,QItemSelectionModel::ClearAndSelect);
    sourceSite.clear();
    notes->clear();
    advancedEdited=false;
    manual.clear();
    chosenTemplate=fields;
    applyDraft(currentFolder(),false);
    formEdited=true;
    folderDraft = true;
    tabs->setTabVisible(0,true);
    tabs->setCurrentIndex(0);
    host->setFocus();
  });
  QObject::connect(bulkEdit,&QAction::triggered,&dlg,[&] {
    const auto selected=sites->selectedSites();
    if (siteFields::edit(&dlg,selected)) {
      reloadSites();
      selectSite(selected.first());
    }
  });
  QObject::connect(editTags,&QAction::triggered,&dlg,[&] {
    const auto selected=sites->selectedSites();
    if (siteTags::edit(&dlg,selected)) {
      reloadSites();
      selectSite(selected.first());
    }
  });
  auto favoriteSelection = [&](bool enabled) {
    const auto names = sites->selectedSites();
    if (names.isEmpty()) return;
    QSettings settings;
    for (const auto & name : names) {
      const auto key = "sites/" + name + "/favorite";
      if (enabled) settings.setValue(key, true); else settings.remove(key);
    }
    reloadSites();
    selectSite(names.first());
  };
  QObject::connect(addFavorite, &QAction::triggered, &dlg, [&] { favoriteSelection(true); });
  QObject::connect(removeFavorite, &QAction::triggered, &dlg, [&] { favoriteSelection(false); });
  QStringList folderSites;
  QObject::connect(openFolder, &QAction::triggered, &dlg, [&] {
    if (folderSites.isEmpty()) return;
    p.sites = folderSites;
    dlg.accept();
  });

  auto group = [&](QString title, QList<QAction *> actions) {
    manageMenu->addMenu(title)->addActions(actions);
  };
  group(FscText::tr("Import and export"), {importOther,actImportWebSsh,actImport,importFree,exportSites});
  group(FscText::tr("Backup and restore"), {backup,restore});
  manageMenu->addActions({duplicates,templates,smart});
  manageMenu->addSeparator();
  manageMenu->addActions({forgetRecent,clearRecent});
  manageMenu->addSeparator();
  manageMenu->addActions({actNewFolder,openFolder,actDuplicate,actRename,actMove,actDelete});

  auto button = [](QVBoxLayout *layout, QAction *action) {
    auto *b = new QToolButton;
    b->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    if (action->menu()) b->setMenu(action->menu());
    else b->setDefaultAction(action);
    b->setPopupMode(QToolButton::InstantPopup);
    b->setSizePolicy(QSizePolicy::MinimumExpanding,QSizePolicy::Fixed);
    auto sync = [=] {
      if (action->menu()) b->setText(action->text());
      b->setVisible(action->isVisible());
    };
    QObject::connect(action,&QAction::changed,b,sync);
    layout->addWidget(b);
    sync();
    return b;
  };
  auto *symbolButton = button(appearance,symbols->menuAction());
  appearance->addWidget(colorLabel);
  appearance->addWidget(color);
  auto *applyColor = button(appearance,colorMenu->menuAction());
  auto *listPreview = new QLabel;
  auto *listName = new QLabel;
  listName->setTextFormat(Qt::PlainText);
  listName->setWordWrap(true);
  auto *tabPreview = new QLabel;
  auto *preview = new QWidget;
  auto *previewLayout = new QVBoxLayout(preview);
  auto *entry = new QHBoxLayout;
  entry->addWidget(listPreview);
  entry->addWidget(listName,1);
  previewLayout->addLayout(entry);
  tabPreview->setTextFormat(Qt::PlainText);
  tabPreview->setWordWrap(true);
  tabPreview->setMargin(8);
  previewLayout->addWidget(tabPreview);
  appearance->addWidget(preview);
  auto *location = new QLabel;
  location->setTextFormat(Qt::PlainText);
  location->setWordWrap(true);
  organization->addWidget(location);
  for (auto *action : {actMove,bulkEdit,editTags,addFavorite,removeFavorite})
    button(organization,action);
  organization->addWidget(notesLabel);
  organization->addWidget(notes);
  organization->addWidget(warning);
  button(transfer,actTransfers);
  button(transfer,actResetHistory);
  auto *folderPreview = new QLabel;
  folderPage->addWidget(folderPreview);
  for (auto *action : {folderSymbol->menuAction(),folderColor->menuAction(),folderSettings,openFolder,actNewFolder})
    button(folderPage,action);
  auto *create = new QPushButton(FscText::tr("New site in this folder"));
  create->setObjectName("folderDraft");
  folderPage->addWidget(create);
  auto updatePreview = [&] {
    const auto tint = tabColor::valid(color->currentData().toString());
    const auto name = currentSiteName();
    const auto icon = tabColor::icon(name.isEmpty()?draftSymbol:tabColor::symbol(name),tint);
    symbolButton->setIcon(icon);
    listPreview->setPixmap(icon.pixmap(iconsizes::lists()));
    tabPreview->setText(name.isEmpty()?newSite->text(0):name);
    listName->setText(tabPreview->text());
    tabPreview->setStyleSheet("background:palette(base);border-bottom:4px solid " +
                              (tint.isEmpty()?QString("transparent"):tint));
  };
  QObject::connect(color,&QComboBox::currentIndexChanged,&dlg,updatePreview);
  auto refreshProperties = [&] {
    auto * item = sites->currentItem();
    const bool folder = item && item->data(0, kSiteTypeRole).toInt() == kFolderItem;
    const auto names = sites->selectedSites();
    const bool multi = names.size()>1;
    const bool saved = names.size()==1 && !currentSiteName().isEmpty();
    const bool form = !folder || folderDraft;
    duplicates->setEnabled(saved);
    exportSites->setEnabled(!names.isEmpty() || folder);
    tabs->setTabVisible(0,form && !multi);
    tabs->setTabVisible(1,form);
    tabs->setTabVisible(2,form);
    tabs->setTabVisible(3,saved);
    tabs->setTabVisible(4,folder);
    if (folder && !folderDraft) tabs->setCurrentIndex(4);
    if (!tabs->isTabVisible(tabs->currentIndex())) tabs->setCurrentIndex(multi?1:0);
    if (folder) folderPreview->setPixmap(item->icon(0).pixmap(32,32));
    location->setText(FscText::tr("Folder") + "   /" + currentFolder());
    location->setVisible(!multi);
    for (QWidget *field : QList<QWidget*>{colorLabel,color,preview,notesLabel,notes,warning})
      field->setVisible(!multi);
    updatePreview();
    int favorites = 0;
    for (const auto & name : names) if (QSettings().value("sites/" + name + "/favorite").toBool()) ++favorites;
    const auto recent=recentSites::ids();
    clearRecent->setVisible(!recent.isEmpty());
    forgetRecent->setVisible(std::any_of(names.begin(),names.end(),[&](const auto &name) {
      return recent.contains(QSettings().value("sites/"+name+"/siteId").toString());
    }));
    folderSettings->setVisible(folder);
    bulkEdit->setVisible(names.size()>1);
    editTags->setVisible(!names.isEmpty());
    addFavorite->setVisible(favorites < names.size());
    removeFavorite->setVisible(favorites > 0);
    symbols->menuAction()->setVisible(form);
    symbols->clear();
    if (form) {
      QSet<QString> keys;
      for (const auto & name : names) keys.insert(tabColor::symbol(name));
      if (names.isEmpty()) keys.insert(draftSymbol);
      symbols->setTitle(keys.size() > 1 ? FscText::tr("Symbol (mixed)") : FscText::tr("Symbol"));
      auto apply = [&, names](QString key) {
        if (names.isEmpty()) { draftSymbol = key; formEdited = true; }
        QSettings settings;
        for (const auto & name : names) {
          const auto path = "sites/" + name + "/symbol";
          if (key.isEmpty()) settings.remove(path); else settings.setValue(path, key);
        }
        for (QTreeWidgetItemIterator it(sites); *it; ++it) {
          auto * node = *it;
          const auto name = node->data(0, Qt::UserRole).toString();
          if (names.contains(name)) node->setIcon(0, tabColor::profileIcon(name));
        }
        updatePreview();
      };
      for (auto c : tabColor::symbols) {
        auto * a = symbols->addAction(tabColor::icon(c.value, {}), FscText::tr(c.name), [apply, c] { apply(c.value); });
        a->setCheckable(true);
        a->setChecked(keys.size() == 1 && keys.contains(c.value));
      }
      symbols->addSeparator();
      symbols->addAction(FscText::tr("Default Symbol"), [apply] { apply({}); });
    }
    colorMenu->menuAction()->setVisible(!names.isEmpty());
    if (!names.isEmpty()) {
      QSettings settings;
      QSet<QString> values;
      for (const auto & name : names)
        values.insert(tabColor::valid(settings.value("sites/" + name + "/tabColor").toString()));
      tabColor::populate(colorMenu, *values.cbegin(), values.size() > 1, [&, names](QString value) {
        QSettings s;
        for (const auto & name : names) {
          const QString key = "sites/" + name + "/tabColor";
          if (value.isEmpty()) s.remove(key); else s.setValue(key, value);
        }
        s.sync();
        for (QTreeWidgetItemIterator it(sites); *it; ++it)
          if (names.contains((*it)->data(0, Qt::UserRole).toString()))
            (*it)->setIcon(0, tabColor::profileIcon((*it)->data(0, Qt::UserRole).toString()));
        QScopedValueRollback guard(loading,true);
        color->setCurrentIndex(color->findData(value));
      });
    }
    applyColor->setText(saved ? FscText::tr("Apply color immediately") : colorMenu->title());
    folderColor->menuAction()->setVisible(folder);
    folderSymbol->menuAction()->setVisible(folder);
    if (folder) {
      const auto path = currentFolder();
      const auto style = folderStyle::read().value(path).toMap();
      const auto tint = style.value("color").toString();
      const auto mark = style.value("symbol").toString();
      auto apply = [item, path, folderPreview](QString key, QString value) {
        auto all = folderStyle::read();
        auto current = all.value(path).toMap();
        if (value.isEmpty()) current.remove(key); else current.insert(key, value);
        if (current.isEmpty()) all.remove(path); else all.insert(path, current);
        QSettings().setValue("folderStyles", all);
        item->setIcon(0, folderStyle::icon(current.value("color").toString(), current.value("symbol").toString()));
        folderPreview->setPixmap(item->icon(0).pixmap(32,32));
      };
      folderColor->clear();
      folderSymbol->clear();
      for (auto choice : tabColor::choices) {
        auto * a = folderColor->addAction(folderStyle::icon(choice.value, mark), FscText::tr(choice.name),
                                          [apply, choice] { apply("color", choice.value); });
        a->setCheckable(true);
        a->setChecked(tint == choice.value);
      }
      for (auto choice : folderStyle::symbols) {
        auto * a = folderSymbol->addAction(folderStyle::icon(tint, choice.value), FscText::tr(choice.name),
                                           [apply, choice] { apply("symbol", choice.value); });
        a->setCheckable(true);
        a->setChecked(mark == choice.value);
      }
    }
    openFolder->setVisible(folder);
    folderSites.clear();
    if (folder)
    {
      // Iterate children, not visible rows or matching folder names.
      QList<QTreeWidgetItem *> pending{item};
      while (!pending.isEmpty())
      {
        auto * node = pending.takeFirst();
        for (int i = 0; i < node->childCount(); ++i)
        {
          auto * child = node->child(i);
          if (child->data(0, kSiteTypeRole).toInt() == kFolderItem) pending.append(child);
          else if (child->data(0, kSiteTypeRole).toInt() == kSiteItem)
            folderSites.append(child->data(0, Qt::UserRole).toString());
        }
      }
      openFolder->setText(FscText::tr("Open all sites in tabs (%1)").arg(folderSites.size()) +
                          (search->text().trimmed().isEmpty() ? QString() : " — including hidden sites"));
      openFolder->setEnabled(!folderSites.isEmpty());
    }
    updateActions();
    actResetHistory->setEnabled(saved && directorySync::Profile::hasHistory(currentSyncKey()));
  };
  QObject::connect(sites,&QTreeWidget::currentItemChanged,&dlg,refreshProperties);
  QObject::connect(sites,&QTreeWidget::itemSelectionChanged,&dlg,[&] {
    auto *current = sites->currentItem();
    if (!reloading && current && sites->selectedSites().size()>1 && leaveForm && !leaveForm(current)) {
      QSignalBlocker block(sites);
      sites->setCurrentItem(current,0,QItemSelectionModel::ClearAndSelect);
    }
    refreshProperties();
  });
  QObject::connect(manageMenu,&QMenu::aboutToShow,&dlg,refreshProperties);
  for (auto *menu : {symbols,colorMenu,folderSymbol,folderColor})
    QObject::connect(menu,&QMenu::triggered,&dlg,refreshProperties,Qt::QueuedConnection);
  refreshProperties();
  auto *context = new QMenu(&dlg);
  context->setObjectName("siteContext");
  auto *openSites = new QAction(&dlg);
  QObject::connect(openSites,&QAction::triggered,&dlg,&QDialog::accept);
  QObject::connect(sites, &QWidget::customContextMenuRequested, &dlg, [&](const QPoint & pos) {
    auto * item = sites->itemAt(pos);
    if (!item) return;
    if (!item->isSelected()) sites->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect);
    if (!item->isSelected()) return;
    context->clear();
    if (item->data(0,kSiteTypeRole).toInt()==kFolderItem) {
      if (openFolder->isEnabled()) context->addAction(openFolder);
      context->addAction(actNewFolder);
    } else if (item->data(0,kSiteTypeRole).toInt()==kSiteItem) {
      openSites->setText(sites->selectedSites().size()>1 ? FscText::tr("Open in tabs") : FscText::tr("Open"));
      context->addAction(openSites);
    } else return;
    for (auto *action : {actDuplicate,actRename,actMove,actDelete})
      if (action->isEnabled()) context->addAction(action);
    context->popup(sites->viewport()->mapToGlobal(pos));
  });
  QObject::connect(actImportWebSsh, &QAction::triggered, &dlg, [&] { importWebSshJson(&dlg, reloadSites); });
  QObject::connect(actImport, &QAction::triggered, &dlg, [&] { importOpenSshConfig(&dlg, reloadSites); });
  QObject::connect(actNewFolder, &QAction::triggered, &dlg, [&] {
    bool okIn = false;
    const QString leaf = QInputDialog::getText(&dlg, FscText::tr("New folder"), FscText::tr("Folder name:"),
                                                QLineEdit::Normal, QString(), &okIn).trimmed();
    if (!okIn || leaf.isEmpty() || leaf == "." || leaf.contains('/')) return;
    const QString parent = currentFolder();
    const QString path = parent.isEmpty() ? leaf : parent + "/" + leaf;
    QStringList folderPaths = savedFolderPaths();
    if (!folderPaths.contains(path)) { folderPaths.append(path); saveFolderPaths(folderPaths); reloadSites(); }
  });
  QObject::connect(actDuplicate, &QAction::triggered, &dlg, [&] {
    const QString original = currentSiteName();
    if (original.isEmpty()) return;
    bool accepted = false;
    QString name = QInputDialog::getText(&dlg, FscText::tr("Duplicate site"), FscText::tr("Name for the copy:"),
      QLineEdit::Normal, uniqueSiteName(original + " (Copy)"), &accepted).trimmed();
    if (!accepted || name.isEmpty()) return;
    name.replace('/', '_');
    if (savedSiteNames().contains(name, Qt::CaseInsensitive))
    { appMessage(&dlg, FscText::tr("Duplicate site"), FscText::tr("A site with this name already exists.")); return; }
    secrets::askAgain();
    engine::ConnectOptions copy;
    if (!loadSite(original, copy) || !saveSite(name, copy, original))
    { appMessage(&dlg, FscText::tr("Duplicate site"), FscText::tr("Could not copy the saved site and its credentials.")); return; }
    reloadSites();
    if (production::marked(u8(copy.siteId))) {
      production::set(QSettings().value("sites/"+name+"/siteId").toString(),true);
      reloadSites();
    }
    selectSite(name);
    host->setFocus();
    host->selectAll();
  });
  QObject::connect(actRename, &QAction::triggered, &dlg, [&] {
    auto * item = sites->currentItem();
    if (item && item->data(0, kSiteTypeRole).toInt() == kFolderItem)
    {
      bool accepted = false;
      const QString old = item->text(0);
      const QString input = QInputDialog::getText(&dlg, FscText::tr("Rename folder"), FscText::tr("New folder name:"),
                                                  QLineEdit::Normal, old, &accepted);
      if (!accepted || input == old) return;
      const QString name = input.trimmed();
      if (name == old) return;
      if (name.isEmpty() || name == "." || name == ".." || name.contains('/') || name.contains('\\'))
      {
        appMessage(&dlg, FscText::tr("Rename folder"), FscText::tr("Enter a folder name other than . or .. without slashes."));
        return;
      }
      auto * parent = item->parent() ? item->parent() : sites->invisibleRootItem();
      for (int i = 0; i < parent->childCount(); ++i)
      {
        auto * sibling = parent->child(i);
        if (sibling != item && sibling != newSite && sibling->text(0) == name)
        {
          appMessage(&dlg, FscText::tr("Rename folder"), FscText::tr("This name is already in use in this folder."));
          return;
        }
      }

      // Keep selection and search intact. Walk the actual subtree, including
      // hidden children. Never load or save a site to change its folder.
      const QString prefix = actualFolderPath(item);
      const QString dest = prefix.isEmpty() ? name : prefix + "/" + name;
      const QString from = currentFolder();
      QStringList paths = savedFolderPaths();
      paths.removeIf([&](const QString & path) { return path == from || path.startsWith(from + "/"); });
      QSettings settings;
      QHash<QString, QTreeWidgetItem *> moved;
      std::function<void(QTreeWidgetItem *, const QString &)> moveFolder =
        [&](QTreeWidgetItem * node, const QString & path) {
          paths.append(path);
          moved.insert(path, node);
          for (int i = 0; i < node->childCount(); ++i)
          {
            auto * child = node->child(i);
            if (child->data(0, kSiteTypeRole).toInt() == kFolderItem)
              moveFolder(child, path + "/" + child->text(0));
            else if (child->data(0, kSiteTypeRole).toInt() == kSiteItem)
              settings.setValue("sites/" + child->data(0, Qt::UserRole).toString() + "/folder", path);
          }
        };
      moveFolder(item, dest);
      paths.sort(Qt::CaseInsensitive);
      settings.setValue("siteFolders", paths);
      settings.sync();
      if (settings.status() != QSettings::NoError)
      {
        appMessage(&dlg, FscText::tr("Rename folder"), FscText::tr("Could not save the folder structure."));
        return;
      }
      for (auto it = moved.cbegin(); it != moved.cend(); ++it)
      {
        folders.remove(from + it.key().mid(dest.size()));
        folders.insert(it.key(), it.value());
        it.value()->setData(0, Qt::UserRole + 2, it.key());
      }
      folderStyle::moveBranch(from, dest, false);
      item->setText(0, name);
      return;
    }
    const QString old = currentSiteName();
    if (old.isEmpty()) return;
    bool okIn = false;
    QString name = QInputDialog::getText(&dlg, FscText::tr("Rename site"), FscText::tr("New site name:"), QLineEdit::Normal, old, &okIn).trimmed();
    if (!okIn || name.isEmpty() || name == old) return;
    name.replace('/', '_');
    if (savedSiteNames().contains(name)) { appMessage(&dlg, FscText::tr("Rename site"), FscText::tr("A site named \"%1\" already exists.").arg(name)); return; }
    if (!renameSite(old, name)) { appMessage(&dlg, FscText::tr("Rename site"), FscText::tr("The site was not renamed: its password could not be read or stored (master password / keychain).")); return; }
    reloadSites(); selectSite(name);
  });
  auto saveCurrent = [&](QString folder, bool switching) -> bool {
    engine::ConnectOptions o = getForm();
    QString def = sourceSite;
    if (def.isEmpty()) def = u8(o.user) + "@" + u8(o.host);
    bool okIn = false;
    QString name = QInputDialog::getText(&dlg, FscText::tr("Save session"), FscText::tr("Site name:"), QLineEdit::Normal, def, &okIn).trimmed();
    if (!okIn || name.isEmpty()) return false;
    name.replace('/', '_');                  // '/' would nest the QSettings group
    if ((switching ? name != sourceSite : !draft.isEmpty()) && savedSiteNames().contains(name,Qt::CaseInsensitive)) {
      appMessage(&dlg,FscText::tr("Save session"),FscText::tr("A site named \"%1\" already exists.").arg(name));
      return false;
    }
    if (!saveForm(name)) { appMessage(&dlg, FscText::tr("Save session"), FscText::tr("The site could not be saved. Check the password store and settings.")); return false; }
    if (!draft.isEmpty()) {
      siteFields::Fields extra;
      for (const auto &key:{"tags","preset"}) if (draft.contains(key)) extra.insert(key,draft.value(key));
      siteFields::write(name,extra);
    }
    setSavedSiteFolder(name, folder);
    formEdited = advancedEdited = false;
    notes->document()->setModified(false);
    if (!switching) {
      reloadSites();
      selectSite(name);
    } else {
      QTimer::singleShot(0,&dlg,[&] {
        const auto selected = currentSiteName();
        const auto folder = currentFolder();
        reloadSites();
        if (!selected.isEmpty()) selectSite(selected);
        else sites->setCurrentItem(folders.value(folder,newSite),0,QItemSelectionModel::ClearAndSelect);
      });
    }
    return true;
  };
  QObject::connect(saveBtn,&QPushButton::clicked,&dlg,[&] { saveCurrent(currentFolder(),false); });
  leaveForm = [&](QTreeWidgetItem *previous) {
    if (!formEdited && !advancedEdited && !notes->document()->isModified()) return true;
    const bool creating = previous==newSite || previous->data(0,kSiteTypeRole).toInt()==kFolderItem;
    const bool movingDraft = creating && sites->currentItem() &&
      sites->currentItem()->data(0,kSiteTypeRole).toInt()==kFolderItem;
    QMessageBox question(QMessageBox::Question,FscText::tr("Save session"),
                         FscText::tr("Save changes before switching?"),
                         QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,&dlg);
#if defined(Q_OS_MACOS) && QT_VERSION >= QT_VERSION_CHECK(6,6,0)
    question.setOption(QMessageBox::Option::DontUseNativeDialog);
#endif
    question.button(QMessageBox::Cancel)->setText(FscText::tr("Cancel"));
    question.button(QMessageBox::Save)->setText(FscText::tr("Save"));
    question.button(QMessageBox::Discard)->setText(FscText::tr("Discard"));
    question.setEscapeButton(QMessageBox::Cancel);
    auto *keep = movingDraft ? question.addButton(FscText::tr("Keep draft"),QMessageBox::ActionRole) : nullptr;
    question.setDefaultButton(QMessageBox::Cancel);
    question.exec();
    if (keep && question.clickedButton()==keep) return true;
    const auto answer = question.standardButton(question.clickedButton());
    if (answer == QMessageBox::Cancel || answer == QMessageBox::NoButton) return false;
    if (answer == QMessageBox::Save && !saveCurrent(creating ? previous->data(0,Qt::UserRole+2).toString()
                                                           : savedSiteFolder(sourceSite), true)) return false;
    manual.clear();
    chosenTemplate.clear();
    draftSymbol.clear();
    notes->clear();
    advancedEdited = formEdited = false;
    if (movingDraft) setForm(engine::ConnectOptions{});
    if (!creating && previous==sites->currentItem()) {
      engine::ConnectOptions saved;
      if (readSite(sourceSite,saved,false)) setForm(saved);
      notes->setPlainText(QSettings().value("sites/"+sourceSite+"/note").toString());
    }
    return true;
  };
  auto folderTargets = [&] {
    QMap<QString, QTreeWidgetItem *> targets;
    for (QTreeWidgetItemIterator it(sites); *it; ++it)
      if ((*it)->data(0, kSiteTypeRole).toInt() == kFolderItem)
      {
        const auto parent = actualFolderPath(*it);
        targets.insert(parent.isEmpty() ? (*it)->text(0) : parent + "/" + (*it)->text(0), *it);
      }
    return targets;
  };
  sites->moveSites = [&](const QStringList & names, QTreeWidgetItem * folder) {
    if (names.isEmpty()) return;
    const auto targets = folderTargets();
    const auto target = targets.key(folder);
    if (folder && target.isEmpty()) return;
    saveFolderPaths(targets.keys()); // Keep even implicit folders after their last site moves.
    for (const auto & name : names) setSavedSiteFolder(name, target);
    reloadSites();
    selectSite(names.first());
  };
  QObject::connect(actMove, &QAction::triggered, &dlg, [&] {
    const auto names = sites->selectedSites();
    if (names.isEmpty()) return;
    const auto targets = folderTargets();
    QStringList choices{"Main list"};
    for (const auto & path : targets.keys()) choices.append("/" + path);
    bool ok = false;
    const auto choice = QInputDialog::getItem(&dlg, "Move saved sites", "Destination folder:",
                                              choices, 0, false, &ok);
    if (ok && choices.contains(choice))
      sites->moveSites(names, choice == choices.first() ? nullptr : targets.value(choice.mid(1)));
  });
  QObject::connect(actDelete, &QAction::triggered, &dlg, [&] {
    const auto selected = sites->selectedSites();
    if (selected.size() > 1)
    {
      QMessageBox box(QMessageBox::Question, FscText::tr("Delete saved sites"),
                      FscText::tr("Delete %1 saved sites and their saved passwords and sync history?\n\n%2")
                        .arg(selected.size()).arg(selected.join("\n")), QMessageBox::Cancel, &dlg);
      box.setTextFormat(Qt::PlainText);
      auto * remove = box.addButton(FscText::tr("Delete sites"), QMessageBox::DestructiveRole);
      box.setDefaultButton(QMessageBox::Cancel);
      box.exec();
      if (box.clickedButton() != remove) return;
      saveFolderPaths(folderTargets().keys());
      for (const auto & site : selected) deleteSite(site);
      reloadSites();
      sites->setCurrentItem(newSite, 0, QItemSelectionModel::ClearAndSelect);
      return;
    }
    auto * it = sites->currentItem();
    if (!it || it == newSite || !it->isSelected()) return;
    const QString name = currentSiteName();
    const QString folder = currentFolder();
    const bool isFolder = it->data(0, kSiteTypeRole).toInt() == kFolderItem;
    if (!isFolder && name.isEmpty()) return;
    // Snapshot the whole branch, including implicit folders and filtered sites.
    QStringList names;
    const QString destination = actualFolderPath(it);
    const QString prefix = destination.isEmpty() ? QString() : destination + "/";
    QStringList promotedFolders;
    if (isFolder)
    {
      if (folder.isEmpty()) return;
      std::function<void(QTreeWidgetItem *)> collect = [&](QTreeWidgetItem * parent) {
        for (int i = 0; i < parent->childCount(); ++i)
        {
          auto * child = parent->child(i);
          if (child->data(0, kSiteTypeRole).toInt() == kFolderItem)
          {
            const QString path = actualFolderPath(child) + "/" + child->text(0);
            const QString target = prefix + path.mid(folder.size() + 1);
            promotedFolders.append(target);
            collect(child);
          }
          else names.append(child->data(0, Qt::UserRole).toString());
        }
      };
      collect(it);
    }
    const bool populated = !promotedFolders.isEmpty() || !names.isEmpty();
    QString question = FscText::tr("Delete the saved site “%1” and its saved passwords?").arg(name);
    if (populated)
      question = FscText::tr("Remove folder “%1”?\nSubfolders: %2\nSaved sites: %3\n\n"
                         "Move contents up to %4 to keep all sites and subfolders.\n"
                         "Deleting the contents also deletes saved passwords and sync history.")
                   .arg(folder, QString::number(promotedFolders.size()), QString::number(names.size()),
                        destination.isEmpty() ? FscText::tr("the main list") : QString("“%1”").arg(destination));
    else if (isFolder)
      question = FscText::tr("Delete the empty folder “%1”?").arg(folder);
    QMessageBox confirm(QMessageBox::Question, isFolder ? FscText::tr("Delete folder") : FscText::tr("Delete site"),
                        question, QMessageBox::Cancel, &dlg);
    confirm.setTextFormat(Qt::PlainText);
    auto * move = populated ? confirm.addButton(FscText::tr("Move contents up and delete folder"), QMessageBox::AcceptRole)
                            : nullptr;
    auto * remove = confirm.addButton(populated ? FscText::tr("Delete folder and contents") : FscText::tr("Delete"),
                                      QMessageBox::DestructiveRole);
    confirm.setDefaultButton(QMessageBox::Cancel);
    confirm.exec();
    const bool promote = move && confirm.clickedButton() == move;
    if (!promote && confirm.clickedButton() != remove) return;
    if (promote)
    {
      // Compare live siblings, including hidden folders and changes made by drag and drop.
      auto * parent = it->parent() ? it->parent() : sites->invisibleRootItem();
      for (int i = 0; i < parent->childCount(); ++i)
      {
        auto * sibling = parent->child(i);
        if (sibling == it || sibling->data(0, kSiteTypeRole).toInt() != kFolderItem) continue;
        const QString target = prefix + sibling->text(0);
        if (!promotedFolders.contains(target)) continue;
        QMessageBox warning(QMessageBox::Warning, FscText::tr("Move contents"),
                            FscText::tr("Folder “%1” already exists. Nothing was moved.").arg(target),
                            QMessageBox::Ok, &dlg);
        warning.setTextFormat(Qt::PlainText);
        warning.exec();
        return;
      }
    }
    if (isFolder)
    {
      auto paths = savedFolderPaths();
      paths.removeIf([&](const QString & path) {
        const auto clean = QDir::cleanPath(path);
        return clean == folder || clean.startsWith(folder + '/');
      });
      if (promote)
      {
        paths.append(promotedFolders);
        for (const auto & site : names)
        {
          const auto from = savedSiteFolder(site);
          setSavedSiteFolder(site, from == folder ? destination : prefix + from.mid(folder.size() + 1));
        }
      }
      else for (const auto & site : names) deleteSite(site);
      folderStyle::moveBranch(folder, prefix, true, promote);
      saveFolderPaths(paths);
    }
    else deleteSite(name);
    reloadSites();
    sites->setCurrentItem(newSite, 0, QItemSelectionModel::ClearAndSelect);
  });
  auto *testConnection=new QPushButton(FscText::tr("Test connection"));
  testConnection->setObjectName("testConnection");
  sessionBtns->insertWidget(0,testConnection);
  btnRow->addWidget(saveBtn);
  auto updateTest=[&] {
    bool form = !sites->currentItem() || sites->currentItem()->data(0,kSiteTypeRole).toInt()!=kFolderItem || folderDraft;
    saveBtn->setVisible(form && sites->selectedSites().size()<2);
    testConnection->setVisible(form && sites->selectedSites().size()<2);
    testConnection->setEnabled(!host->text().trimmed().isEmpty() && sites->selectedSites().size()<2 &&
      form);
  };
  QObject::connect(host,&QLineEdit::textChanged,&dlg,updateTest);
  QObject::connect(sites,&QTreeWidget::itemSelectionChanged,&dlg,updateTest);
  updateTest();
  QObject::connect(testConnection,&QPushButton::clicked,&dlg,[&] {
    if (!validS3()) return;
    auto o=getForm();
    if (engine::credentialsLocked) {
      appMessage(&dlg,testConnection->text(),connectionTest::describe(connectionTest::Locked));
      return;
    }
    if (!sourceSite.isEmpty() && (o.host!=adv.host || o.port!=adv.port || o.protocol!=adv.protocol ||
        o.user!=adv.user || o.tls!=adv.tls) && !pass->isModified() &&
        !QSettings().value("sites/"+sourceSite+"/pass").toString().isEmpty()) {
      appMessage(&dlg,testConnection->text(),FscText::tr("Enter the password again to test the changed destination."));
      return;
    }
    if (!resolve(o,false)) return;
    connectionTest::Dialog test(&dlg,o);
  });
  btnRow->addStretch(1);
  auto * loginBtn = new QPushButton(FscText::tr("Login")); loginBtn->setDefault(true);
  loginBtn->setObjectName("loginAction");
  auto updateLogin = [&] {
    updateTest();
    auto *item = sites->currentItem();
    loginBtn->setEnabled(item && (folderDraft || item->data(0,kSiteTypeRole).toInt()!=kFolderItem));
    const auto count = sites->selectedSites().size();
    loginBtn->setText(count > 1 ? FscText::tr("Login (%n)", nullptr, count) : FscText::tr("Login"));
  };
  QObject::connect(sites, &QTreeWidget::itemSelectionChanged, &dlg, updateLogin);
  QObject::connect(sites,&QTreeWidget::currentItemChanged,&dlg,updateLogin);
  auto showDraft = [&] {
    folderDraft = true;
    refreshProperties();
    updateLogin();
    tabs->setCurrentIndex(0);
    host->setFocus();
  };
  QObject::connect(create,&QPushButton::clicked,&dlg,showDraft);
  QObject::connect(templates,&QAction::triggered,&dlg,[&]{ if (folderDraft) showDraft(); });
  updateLogin();
  auto * closeBtn = new QPushButton(FscText::tr("Close"));
  closeBtn->setObjectName("closeLogin");
  btnRow->addWidget(handbook::button(&dlg,"login"));
  btnRow->addWidget(loginBtn);
  btnRow->addWidget(closeBtn);
  outer->addLayout(btnRow);

  QObject::connect(loginBtn, &QPushButton::clicked, &dlg, &QDialog::accept);
  QObject::connect(closeBtn, &QPushButton::clicked, &dlg, &QDialog::reject);

  // Dev/test affordances (scripted runs only): select a saved site, or save the form as one.
  if (!qEnvironmentVariableIsEmpty("WINSCP_LOGIN_SELECT_SITE"))
    selectSite(qEnvironmentVariable("WINSCP_LOGIN_SELECT_SITE"));
  if (!qEnvironmentVariableIsEmpty("WINSCP_LOGIN_OPEN_ADVANCED"))
    QTimer::singleShot(50, &dlg, [&] { advBtn->click(); });

  QWidget::setTabOrder(search,sites);
  QWidget::setTabOrder(sites,tabs);
  QWidget::setTabOrder(tabs,proto);
  QWidget::setTabOrder(proto,enc);
  QWidget::setTabOrder(enc,host);
  QWidget::setTabOrder(host,port);
  QWidget::setTabOrder(port,user);
  QWidget::setTabOrder(user,pass);
  QWidget::setTabOrder(pass,keyEdit);
  QWidget::setTabOrder(token,testConnection);
  QWidget::setTabOrder(testConnection,advBtn);
  QWidget::setTabOrder(manageBtn,saveBtn);
  for (int i=0;i<3;++i) roomierFields(tabs->widget(i));
  QWidget::setTabOrder(saveBtn,loginBtn);
  QWidget::setTabOrder(loginBtn,closeBtn);
  search->setFocus();
  const int left = dimension("list", 265, 160, qMax(160, dlg.width()-330));
  split->setSizes({left, qMax(290, dlg.width()-left-30)});
#ifdef FREESCP_SITE_TEST
  const int rc = dlg.exec(); // Driven by Qt Test, including scenarios longer than the screenshot timeout.
#else
  const int rc = execDialog(dlg, "login");
#endif
  layoutSettings.setValue("loginLayout/width", dlg.width());
  layoutSettings.setValue("loginLayout/height", dlg.height());
  layoutSettings.setValue("loginLayout/list", sidebar->width());
  if (!qEnvironmentVariableIsEmpty("WINSCP_LOGIN_SAVE_AS"))
  { saveForm(qEnvironmentVariable("WINSCP_LOGIN_SAVE_AS")); }
  if (rc != QDialog::Accepted) return p;

  if (!p.sites.isEmpty()) { p.ok = true; return p; }
  const auto selected = sites->selectedSites();
  if (selected.size() > 1) {
    p.sites = selected;
    p.ok = true;
    return p;
  }
  if (!validS3()) return p;
  p.o = getForm();
  if (!resolveFileKey(p.o)) {
    appMessage(parent,FscText::tr("File encryption key"),FscText::tr("Select SFTP and enter a valid file encryption key."));
    return p;
  }
#ifdef Q_OS_LINUX
  dlg.setProperty("secretLogin",true);
  while (!(p.ok=resolve(p.o,false)) && !uiScripted() && secrets::keychainEnabled()) {
    QMessageBox box(QMessageBox::Warning,FscText::tr("Saved passwords"),
      FscText::tr("The Secret Service is locked or unavailable. Unlock it and retry, or sign in without saving."),
      QMessageBox::Retry|QMessageBox::Cancel,parent);
    auto *once=box.addButton(FscText::tr("Sign in without saving"),QMessageBox::ActionRole);
    box.setDefaultButton(QMessageBox::Cancel);
    box.exec();
    if (box.clickedButton()==once) { p.ok=true; break; }
    if (box.standardButton(box.clickedButton())!=QMessageBox::Retry) break;
  }
#else
  p.ok = resolve(p.o, false);
#endif
  return p;
}

//--- authentication prompt ---------------------------------------------------
int askServerQuery(QWidget * parent, const engine::ServerQuery & q)
{
  QueryView v;
  v.title = q.identity ? (q.changed ? "Warning - Potential Security Breach!" : "Warning")
          : q.kind == engine::ServerQuery::Error ? "Error" : q.kind == engine::ServerQuery::Information ? "Information"
          : q.kind == engine::ServerQuery::Confirmation ? "Confirm" : "Warning";
  v.changed = q.changed;
  v.mainInstruction = u8(q.mainInstruction);
  v.message = u8(q.message);
  for (const std::string & b : q.buttons) v.buttons << u8(b);
  v.cancelIndex = q.cancelIndex;
  v.timeoutMs = q.timeoutMs; v.timeoutIndex = q.timeoutIndex;
  v.pollMs = q.pollMs; v.poll = q.poll;
  return askQuery(parent, v);
}

bool showAuthPrompt(QWidget * parent, const engine::PromptRequest & rq, std::vector<std::string> & answers)
{
  answers.assign(rq.prompts.size(), std::string());

  // '&' marks a keyboard accelerator in the engine's texts ("&Password:"); show plain labels.
  auto plain = [](const std::string & s) { QString t = u8(s); t.replace("&&", "\x01"); t.remove('&'); t.replace("\x01", "&"); return t.trimmed(); };

  if (uiScripted() && qEnvironmentVariableIsEmpty("WINSCP_DIALOG_SHOTS"))
  {
    // Headless: answers come from WINSCP_PROMPT_ANSWERS, consumed across prompts.
    static QStringList queue = qEnvironmentVariable("WINSCP_PROMPT_ANSWERS").split('|', Qt::SkipEmptyParts);
    for (size_t i = 0; i < rq.prompts.size(); ++i)
    {
      fprintf(stderr, "[prompt] %s%s / %s\n", rq.forTunnel ? "(tunnel) " : "", plain(rq.name).toUtf8().constData(),
              plain(rq.prompts[i]).toUtf8().constData());
      if (queue.isEmpty()) return false;
      answers[i] = s8(queue.takeFirst());
    }
    return true;
  }

  QDialog d(parent);
  QString title = plain(rq.name);
  d.setWindowTitle(title.isEmpty() ? FscText::tr("Authentication") : title);
  d.setMinimumWidth(420);
  auto * lay = new QVBoxLayout(&d);
  if (rq.forTunnel)
  {
    auto * tl = new QLabel(FscText::tr("<b>SSH tunnel</b>")); tl->setTextFormat(Qt::RichText); lay->addWidget(tl);
  }
  if (!rq.instructions.empty())
  {
    auto * il = new QLabel(u8(rq.instructions));
    il->setWordWrap(true); il->setTextFormat(Qt::PlainText);
    lay->addWidget(il);
  }
  auto * form = new QFormLayout;
  std::vector<QLineEdit *> edits;
  for (size_t i = 0; i < rq.prompts.size(); ++i)
  {
    auto * e = new QLineEdit;
    if (!rq.echo[i]) e->setEchoMode(QLineEdit::Password);
    QString label = plain(rq.prompts[i]);
    auto * l = new QLabel(label.isEmpty() ? FscText::tr("Response:") : label);
    l->setTextFormat(Qt::PlainText);       // server-supplied text is never interpreted as markup
    form->addRow(l, e);
    edits.push_back(e);
  }
  lay->addLayout(form);
  auto * bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  lay->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
  QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  if (!edits.empty()) edits[0]->setFocus();

  if (execDialog(d, "authprompt") != QDialog::Accepted) return false;
  for (size_t i = 0; i < edits.size(); ++i) answers[i] = s8(edits[i]->text());
  return true;
}
