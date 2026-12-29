#include "savedcriteria.h"
#include "serverresources.h"
//---------------------------------------------------------------------------
// propsdialog.cpp — see propsdialog.h.
//---------------------------------------------------------------------------
#include "translations.h"
#include "propsdialog.h"
#include "s3acl.h"
#include "s3object.h"

#include <QCompleter>
#include <QDir>
#include <QStyle>
#include <QSignalBlocker>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QTimeZone>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTabWidget>
#include <QTreeWidget>
#include <QHeaderView>
#include <QVBoxLayout>

#include "uicommon.h"
#include "icons.h"
#include "panellogic.h"

namespace {

QLabel * valueLabel(const QString & text)
{
  auto * l = new QLabel(text);
  l->setTextInteractionFlags(Qt::TextSelectableByMouse);
  l->setWordWrap(true);
  return l;
}

QFrame * hline()
{
  auto * f = new QFrame; f->setFrameShape(QFrame::HLine); f->setFrameShadow(QFrame::Sunken);
  return f;
}

QDialogButtonBox * okCancel(QDialog & d, const QString & okText = QString())
{
  auto * bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  if (!okText.isEmpty()) bb->button(QDialogButtonBox::Ok)->setText(okText);
  bb->button(QDialogButtonBox::Ok)->setObjectName("dialogOk");
  QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  return bb;
}

} // namespace

//===========================================================================
// Properties
//===========================================================================
PropsResult showPropertiesDialog(QWidget * parent, const PropsRequest & rq)
{
  PropsResult res;
  QDialog d(parent);
  const bool single = rq.names.size() == 1;
  d.setWindowTitle(single ? rq.names.first() + " Properties" : FscText::tr("%1 files Properties").arg(rq.names.size()));

  auto * outer = new QVBoxLayout(&d);
  auto * tabs = new QTabWidget; outer->addWidget(tabs);
  auto * page = new QWidget; tabs->addTab(page, FscText::tr("Common"));
  auto * lay = new QVBoxLayout(page);
  if (rq.s3Object && single && rq.remote && !rq.anyDirectory) {
    auto *acl=new QPushButton(FscText::tr("S3 object ACL"));
    acl->setObjectName("openAcl");
    QObject::connect(acl,&QPushButton::clicked,&d,[&]{ s3acl::show(&d,rq.names.first()); });
    lay->addWidget(acl);
    auto *details=new QPushButton(FscText::tr("S3 object details"));
    details->setObjectName("openObject");
    QObject::connect(details,&QPushButton::clicked,&d,[&]{s3Object::show(&d,rq.names.first(),rq.s3Report);});
    lay->addWidget(details);
  }

  // --- what it is ---
  auto * head = new QHBoxLayout;
  auto * icon = new QLabel; icon->setPixmap(appIcon(rq.anyDirectory && single ? "folder" : single ? "file" : "copy").pixmap(32, 32));
  head->addWidget(icon);
  auto * title = valueLabel(single ? rq.names.first() : QString("%1 files").arg(rq.names.size()));
  { QFont f = title->font(); f.setBold(true); title->setFont(f); }
  head->addWidget(title, 1);
  lay->addLayout(head);
  lay->addWidget(hline());

  auto * info = new QFormLayout;
  info->setLabelAlignment(Qt::AlignLeft);
  auto oneLine = [](const QString & t) { QLabel * l = valueLabel(t); l->setWordWrap(false); return l; };
  info->addRow(FscText::tr("Location:"), valueLabel(rq.location));
  if (!rq.sizeText.isEmpty()) info->addRow(FscText::tr("Size:"), oneLine(rq.sizeText));
  if (!rq.linkTarget.isEmpty()) info->addRow(FscText::tr("Link to:"), valueLabel(rq.linkTarget));
  if (!rq.modified.isEmpty()) info->addRow(FscText::tr("Changed:"), oneLine(rq.modified));
  auto * timeToggle = new QCheckBox(FscText::tr("Change modification time"));
  timeToggle->setObjectName("timeToggle");
  timeToggle->setEnabled(rq.canChangeTime);
  auto * when = new QDateTimeEdit(rq.initialTime.isValid() ? rq.initialTime : QDateTime::currentDateTime());
  when->setObjectName("modifiedTime");
  when->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
  when->setCalendarPopup(true);
  when->setEnabled(false);
  auto * now = new QPushButton(FscText::tr("Now"));
  now->setObjectName("setNow");
  now->setEnabled(false);
  auto * times = new QHBoxLayout;
  times->addWidget(when);
  times->addWidget(now);
  info->addRow(timeToggle);
  info->addRow(QString::fromUtf8(QTimeZone::systemTimeZoneId()),times);
  auto * timeInfo = new QLabel;
  timeInfo->setObjectName("timeInfo");
  timeInfo->setText(!rq.canChangeTime ? FscText::tr("Time change unavailable") :
    (rq.timeMixed ? FscText::tr("Mixed values · ") : QString())+
    (rq.minuteResolution ? FscText::tr("Resolution: 1 minute") : FscText::tr("Resolution: 1 second")));
  info->addRow(timeInfo);
  QObject::connect(now,&QPushButton::clicked,&d,[when]{ when->setDateTime(QDateTime::currentDateTime()); });
  QObject::connect(timeToggle,&QCheckBox::toggled,when,&QWidget::setEnabled);
  QObject::connect(timeToggle,&QCheckBox::toggled,now,&QWidget::setEnabled);
  d.setMinimumWidth(400);
  lay->addLayout(info);
  lay->addWidget(hline());

  // --- owner / group ---
  auto * og = new QFormLayout;
  // As in WinSCP: a drop-down list of the known users / groups that can also be typed into, when the
  // server lets them be changed; otherwise the value alone, read-only, and nothing when there is none.
  QComboBox * ownerBox = nullptr; QComboBox * groupBox = nullptr;
  auto tokenRow = [&](const QString & label, const QString & objName, const QString & value, const QStringList & known,
                      bool canChange, QComboBox *& box, const QString & tip) {
    if (canChange)
    {
      box = new QComboBox; box->setObjectName(objName); box->setEditable(true);
      box->setInsertPolicy(QComboBox::NoInsert);
      // account names are case sensitive: completing "Staff" to "staff" would name another group
      if (box->completer() != nullptr) box->completer()->setCaseSensitivity(Qt::CaseSensitive);
      box->addItems(known);
      box->setCurrentText(value);
      box->setToolTip(tip);
      og->addRow(label, box);
    }
    else if (!value.isEmpty())
    {
      auto * view = new QLineEdit(value); view->setObjectName(objName + "View"); view->setReadOnly(true); view->setFrame(false);
      { QPalette pal = view->palette(); pal.setColor(QPalette::Base, Qt::transparent); view->setPalette(pal); }
      og->addRow(label, view);
    }
  };
  tokenRow("&Owner:", "owner", rq.owner, rq.owners, rq.canChangeOwner, ownerBox, "A user from the list, a user name, or a numeric user id");
  tokenRow("&Group:", "group", rq.group, rq.groups, rq.canChangeGroup, groupBox, "A group from the list, a group name, or a numeric group id");
  if (rq.remote && (ownerBox || groupBox)) {
    auto * load = new QPushButton(FscText::tr("Load server accounts"));
    load->setObjectName("loadAccounts");
    auto * state = new QLabel;
    state->setObjectName("accountState");
    state->setWordWrap(true);
    og->addRow(load,state);
    auto filter = [og](QComboBox * box,const QString & name,QStringList entries) {
      if (!box) return static_cast<QLineEdit *>(nullptr);
      auto * input = new QLineEdit;
      input->setObjectName(name);
      input->setPlaceholderText(FscText::tr("Filter by name or ID"));
      input->setClearButtonEnabled(true);
      og->addRow(name=="ownerFilter" ? FscText::tr("Users") : FscText::tr("Groups"),input);
      input->setProperty("entries",entries);
      QObject::connect(input,&QLineEdit::textChanged,box,[box,input](const QString & value) {
        const auto current=box->currentText();
        QSignalBlocker block(box);
        box->clear();
        for (const auto & entry : input->property("entries").toStringList())
          if (entry.contains(value,Qt::CaseSensitive)) box->addItem(entry);
        box->setEditText(current);
      });
      return input;
    };
    auto * userFilter=filter(ownerBox,"ownerFilter",rq.owners);
    auto * groupFilter=filter(groupBox,"groupFilter",rq.groups);
    QObject::connect(load,&QPushButton::clicked,&d,[=] {
      load->setEnabled(false);
      engine::OwnershipInfo info;
      const auto ok=engine::requestOwnershipList(info);
      auto merge=[](QLineEdit * input,const std::vector<std::string> & values) {
        if (!input) return;
        auto entries=input->property("entries").toStringList();
        for (auto & value : values) entries.append(QString::fromStdString(value));
        entries.removeDuplicates();
        entries.sort(Qt::CaseSensitive);
        input->setProperty("entries",entries);
        input->textChanged(input->text());
      };
      merge(userFilter,info.owners);
      merge(groupFilter,info.groups);
      state->setText(ok ? FscText::tr("Server entries loaded. Visibility depends on your permissions.") :
                          FscText::tr("Incomplete or unavailable. Known entries are retained."));
      load->setEnabled(true);
    });
  }
  if (og->rowCount() > 0) lay->addLayout(og); else delete og;

  // --- permissions grid (Owner/Group/Others x R/W/X) + octal, kept in sync ---
  auto * grp = new QGroupBox(FscText::tr("Permissions"));
  auto * g = new QGridLayout(grp);
  const char * rowNames[3] = { "Owner", "Group", "Others" };
  const char * colNames[3] = { "&R", "&W", "&X" };
  QCheckBox * cb[9];
  for (int row = 0; row < 3; ++row)
  {
    g->addWidget(new QLabel(rowNames[row]), row, 0);
    for (int col = 0; col < 3; ++col)
    {
      cb[row * 3 + col] = new QCheckBox(QString(colNames[col]).remove(row == 0 ? "" : "&"));
      g->addWidget(cb[row * 3 + col], row, col + 1);
    }
  }
  const char * specialNames[3] = { "Set UID", "Set GID", "Sticky bit" };
  QCheckBox * special[3];
  for (int i = 0; i < 3; ++i) { special[i] = new QCheckBox(specialNames[i]); g->addWidget(special[i], i, 4); }
  g->setColumnMinimumWidth(4, 90);
  g->addWidget(new QLabel(FscText::tr("O&ctal:")), 3, 0);
  auto * octEdit = new QLineEdit; octEdit->setObjectName("octal"); octEdit->setMaxLength(4); octEdit->setMaximumWidth(70);
  if (auto * buddy = qobject_cast<QLabel *>(g->itemAtPosition(3, 0)->widget())) buddy->setBuddy(octEdit);
  g->addWidget(octEdit, 3, 1, 1, 2);
  auto * cbAddX = new QCheckBox(FscText::tr("Add &X to directories")); cbAddX->setObjectName("addx");
  cbAddX->setToolTip(FscText::tr("Directories also get the X permission wherever R is set"));
  g->addWidget(cbAddX, 4, 0, 1, 5);
  grp->setEnabled(rq.canChangeRights);
  lay->addWidget(grp);

  const int initial = (rq.rights >= 0) ? rq.rights : 0644;
  bool guard = false;
  auto valueFromBoxes = [&]() -> int {
    int v = 0;
    for (int i = 0; i < 9; ++i) if (cb[i]->isChecked()) v |= (1 << (8 - i));
    if (special[0]->isChecked()) v |= 04000;
    if (special[1]->isChecked()) v |= 02000;
    if (special[2]->isChecked()) v |= 01000;
    return v;
  };
  auto setBoxes = [&](int v) {
    for (int i = 0; i < 9; ++i) cb[i]->setChecked((v >> (8 - i)) & 1);
    special[0]->setChecked(v & 04000); special[1]->setChecked(v & 02000); special[2]->setChecked(v & 01000);
  };
  auto syncOctalFromBoxes = [&] {
    if (guard) return;
    guard = true; octEdit->setText(u8(panellogic::octalString(valueFromBoxes()))); guard = false;
  };
  auto syncBoxesFromOctal = [&] {
    if (guard) return;
    if (timeToggle->isChecked() && (!when->hasAcceptableInput() || !when->dateTime().isValid() ||
          when->dateTime().toSecsSinceEpoch()<0 || when->dateTime().toSecsSinceEpoch()>4294967295LL)) {
      timeInfo->setText(FscText::tr("Invalid date or time"));
      return;
    }
    if (!panellogic::validOctal(s8(octEdit->text()))) return;   // while typing: leave the boxes alone
    guard = true; setBoxes(octEdit->text().toInt(nullptr, 8)); guard = false;
  };
  for (int i = 0; i < 9; ++i) QObject::connect(cb[i], &QCheckBox::toggled, &d, syncOctalFromBoxes);
  for (int i = 0; i < 3; ++i) QObject::connect(special[i], &QCheckBox::toggled, &d, syncOctalFromBoxes);
  QObject::connect(octEdit, &QLineEdit::textChanged, &d, syncBoxesFromOctal);
  guard = true; setBoxes(initial); guard = false;
  syncOctalFromBoxes();
  const QString initialOctal = octEdit->text();

  auto * cbRec = new QCheckBox(FscText::tr("Set owner, group and permissions &recursively")); cbRec->setObjectName("recursive");
  cbRec->setVisible(rq.anyDirectory && rq.remote);
  cbAddX->setVisible(rq.anyDirectory && rq.remote);
  lay->addWidget(cbRec);
  QObject::connect(timeToggle,&QCheckBox::toggled,&d,[=](bool checked) {
    if (checked) cbRec->setChecked(false);
    cbRec->setEnabled(!checked);
  });
  lay->addStretch(1);

  QPlainTextEdit *note=nullptr;
  if (single && rq.canAnnotate) {
    auto *page=new QWidget;
    tabs->addTab(page,FscText::tr("Local note"));
    auto *layout=new QVBoxLayout(page);
    auto *notice=new QLabel(FscText::tr("Stored locally in plain text. Do not enter passwords or other secrets."));
    notice->setWordWrap(true);
    layout->addWidget(notice);
    note=new QPlainTextEdit;
    note->setObjectName("fileNote");
    note->setAccessibleName(FscText::tr("Local note"));
    note->setPlainText(rq.note);
    layout->addWidget(note);
    auto *clear=new QPushButton(FscText::tr("Remove note"));
    clear->setAutoDefault(false);
    QObject::connect(clear,&QPushButton::clicked,note,&QPlainTextEdit::clear);
    layout->addWidget(clear,0,Qt::AlignLeft);
  }
  auto * bb = okCancel(d);
  if (!single || rq.anyDirectory) {
    auto *batch=bb->addButton(FscText::tr("Batch rules…"),QDialogButtonBox::ActionRole);
    batch->setObjectName("batchRules");
    QObject::connect(batch,&QPushButton::clicked,&d,[&]{ res.batch=true; d.accept(); });
  }
  outer->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] {
    if (!panellogic::validOctal(s8(octEdit->text())))
    { appMessage(&d, FscText::tr("Properties"), FscText::tr("The permissions must be three or four octal digits, for example 644 or 0755.")); octEdit->setFocus(); return; }
    d.accept();
  });

  if (execDialog(d, "properties") != QDialog::Accepted) return res;
  res.accepted = true;
  if (res.batch) return res;
  if (note) res.note=note->document()->toRawText().replace(QChar::ParagraphSeparator, QChar::LineFeed);
  res.timeChanged = rq.canChangeTime && timeToggle->isChecked();
  res.modified = when->dateTime();
  res.octal = octEdit->text();
  res.recursive = rq.anyDirectory && rq.remote && cbRec->isChecked();
  res.addXToDirs = cbAddX->isChecked() && rq.anyDirectory;
  // Several files, or a recursive change: the permissions shown are only the first file's, so an
  // untouched grid must not be applied to everything. They are sent when edited or when asked for
  // recursively with "add X".
  res.rightsChanged = rq.canChangeRights && (res.octal != initialOctal || (res.recursive && res.addXToDirs));
  // An empty field means "leave it as it is" (WinSCP: the token is not set), and so does the text shown.
  res.owner = (ownerBox != nullptr) ? ownerBox->currentText().trimmed() : QString();
  res.group = (groupBox != nullptr) ? groupBox->currentText().trimmed() : QString();
  res.ownerChanged = !res.owner.isEmpty() && res.owner != rq.owner;
  res.groupChanged = !res.group.isEmpty() && res.group != rq.group;
  // "recursively" with nothing edited re-applies what is shown, to the whole tree (WinSCP does the same)
  // - for one entry only: with several, the grid shows just the first one's permissions
  if (res.recursive && !res.anything() && rq.canChangeRights && single) res.rightsChanged = true;
  return res;
}

//===========================================================================
// Create Link
//===========================================================================
QString browseLinkTarget(QWidget *parent,QString start,bool remote,bool hard,const std::function<bool()> &valid) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Browse…"));
  dialog.resize(520,420);
  QVBoxLayout layout(&dialog);
  QLabel path;
  path.setTextFormat(Qt::PlainText);
  path.setWordWrap(true);
  layout.addWidget(&path);
  QListWidget list;
  list.setObjectName("linkChoices");
  layout.addWidget(&list);
  auto *buttons=okCancel(dialog);
  auto *ok=buttons->button(QDialogButtonBox::Ok);
  layout.addWidget(buttons);
  QString dir;
  auto load=[&](QString next) {
    if (!valid()) return;
    std::string error;
    const auto entries=remote?engine::listRemoteDir(next.toStdString(),&error,true):engine::listLocalDir(next.toStdString());
    if (!valid()) return;
    if (!error.empty()) {
      appMessage(&dialog,dialog.windowTitle(),QString::fromStdString(error));
      return;
    }
    dir=next;
    path.setText(dir);
    list.clear();
    ok->setEnabled(false);
    auto add=[&](QString name,bool folder,bool link) {
      auto *item=new QListWidgetItem(dialog.style()->standardIcon(folder?QStyle::SP_DirIcon:QStyle::SP_FileIcon),name,&list);
      item->setData(Qt::UserRole,folder);
      item->setData(Qt::UserRole+1,link);
    };
    if (dir!="/") add("..",true,false);
    for (auto &entry:entries) {
      auto name=QString::fromStdString(entry.name);
      if (!entry.isParent && !name.isEmpty() && name!="." && name!=".." && !name.contains('/'))
        add(name,entry.isDir,entry.isLink);
    }
  };
  QObject::connect(&list,&QListWidget::currentItemChanged,&dialog,[&](QListWidgetItem *item) {
    ok->setEnabled(item && item->text()!=".." && (!hard || (!item->data(Qt::UserRole).toBool() && !item->data(Qt::UserRole+1).toBool())));
  });
  QObject::connect(&list,&QListWidget::itemActivated,&dialog,[&](QListWidgetItem *item) {
    if (item->data(Qt::UserRole).toBool()) load(QDir::cleanPath(QDir(dir).filePath(item->text())));
    else if (ok->isEnabled()) dialog.accept();
  });
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  load(start);
  if (dialog.exec()!=QDialog::Accepted || !valid() || !ok->isEnabled() || !list.currentItem()) return {};
  return QDir(dir).filePath(list.currentItem()->text());
}

bool showLinkDialog(QWidget *parent,QString name,QString &target,bool &symbolic,bool canSymbolic,bool canHard,
                    QString dir,bool remote,const std::function<bool()> &valid) {
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Add Link"));
  QVBoxLayout layout(&d);
  QLabel label(name);
  label.setTextFormat(Qt::PlainText);
  layout.addWidget(&label);
  QHBoxLayout row;
  QLineEdit field(target);
  field.setObjectName("target");
  field.setMinimumWidth(340);
  field.setAccessibleName(FscText::tr("&Point link to:"));
  QPushButton browse(FscText::tr("Browse…"));
  browse.setObjectName("browseLink");
  browse.setAutoDefault(false);
  row.addWidget(&field);
  row.addWidget(&browse);
  layout.addLayout(&row);
  QCheckBox hard(FscText::tr("&Hard link"));
  hard.setObjectName("hard");
  hard.setChecked(!canSymbolic);
  hard.setEnabled(canSymbolic && canHard);
  layout.addWidget(&hard);
  auto *buttons=okCancel(d);
  layout.addWidget(buttons);
  QObject::connect(&browse,&QPushButton::clicked,&d,[&] {
    auto path=browseLinkTarget(&d,dir,remote,hard.isChecked(),valid);
    if (!path.isEmpty()) field.setText(path);
    field.setFocus();
  });
  QObject::connect(buttons,&QDialogButtonBox::accepted,&d,[&] {
    if (!field.text().trimmed().isEmpty()) d.accept();
    else field.setFocus();
  });
  field.setFocus();
  field.selectAll();
  if (execDialog(d,"link")!=QDialog::Accepted || !valid() || field.text().trimmed().isEmpty()) return false;
  target=field.text();
  symbolic=!hard.isChecked();
  return true;
}

//===========================================================================
// Duplicate / Move (server side)
//===========================================================================
bool showRemoteCopyDialog(QWidget * parent, bool move, const QStringList & names, QString & targetDir, QString & newName)
{
  QDialog d(parent); d.setWindowTitle(move ? FscText::tr("Move") : FscText::tr("Duplicate"));
  auto * lay = new QVBoxLayout(&d);
  const QString what = names.size() == 1 ? QString("\"%1\"").arg(names.first()) : QString("%1 files").arg(names.size());
  lay->addWidget(new QLabel(FscText::tr("%1 %2 to directory:").arg(move ? "Move" : "Duplicate", what)));
  auto * dirEdit = new QLineEdit(targetDir); dirEdit->setObjectName("target"); dirEdit->setMinimumWidth(400);
  lay->addWidget(dirEdit);
  auto * nameEdit = new QLineEdit(newName); nameEdit->setObjectName("name");
  auto * nameLabel = new QLabel(FscText::tr("&New name:")); nameLabel->setBuddy(nameEdit);
  lay->addWidget(nameLabel); lay->addWidget(nameEdit);
  nameLabel->setVisible(names.size() == 1); nameEdit->setVisible(names.size() == 1);
  auto * bb = okCancel(d, move ? "Move" : "Duplicate");
  lay->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] {
    if (dirEdit->text().trimmed().isEmpty()) { appMessage(&d, d.windowTitle(), "Enter the target directory."); return; }
    if (nameEdit->isVisibleTo(&d) && (nameEdit->text().trimmed().isEmpty() || nameEdit->text().contains('/')))
    { appMessage(&d, d.windowTitle(), "Enter a file name (without \"/\")."); return; }
    d.accept();
  });
  (names.size() == 1 ? nameEdit : dirEdit)->setFocus();
  if (execDialog(d, move ? "moveto" : "duplicate") != QDialog::Accepted) return false;
  targetDir = dirEdit->text().trimmed();
  newName = names.size() == 1 ? nameEdit->text().trimmed() : QString();
  return true;
}

//===========================================================================
// Select / Filter
//===========================================================================
namespace {
const char * const kMaskHint =
  "Examples:  *.txt     *.jpg; *.png     * | *.bak   (all but)     *>1M   (larger than 1 MB)";

bool maskDialog(QWidget * parent, const QString & title, const QString & prompt, const QString & shotName, bool allowEmpty,
                QString & mask, bool * applyToDirs, QString * quick=nullptr)
{
  QDialog d(parent); d.setWindowTitle(title);
  auto * lay = new QVBoxLayout(&d);
  auto * label = new QLabel(prompt);
  auto * edit = new QLineEdit(mask); edit->setObjectName("mask"); edit->setMinimumWidth(360);
  label->setBuddy(edit);
  lay->addWidget(label); lay->addWidget(edit);
  auto * hint = new QLabel(kMaskHint); hint->setStyleSheet("color: gray;");
  lay->addWidget(hint);
  QLineEdit *partial=nullptr;
  if (quick) {
    partial=new QLineEdit(*quick);
    partial->setPlaceholderText(FscText::tr("Filter files and folders"));
    partial->setAccessibleName(partial->placeholderText());
    partial->setObjectName("partial");
    lay->addWidget(partial);
    lay->addWidget(new SavedCriteria(false,[=]{return QStringList{edit->text(),partial->text()};},
      [=](QStringList v){ if (v.size()==2) {edit->setText(v[0]); partial->setText(v[1]);} }));
  }
  QCheckBox * cbDirs = nullptr;
  if (applyToDirs != nullptr)
  {
    cbDirs = new QCheckBox(FscText::tr("Apply to &directories")); cbDirs->setObjectName("dirs"); cbDirs->setChecked(*applyToDirs);
    lay->addWidget(cbDirs);
  }
  auto * bb = okCancel(d);
  lay->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] {
    const QString m = edit->text().trimmed();
    std::string err;
    if (m.isEmpty() && !allowEmpty) { appMessage(&d, title, "Enter a file mask."); return; }
    if (!m.isEmpty() && !engine::validateFileMask(s8(m), &err))
    { appMessage(&d, title, "The file mask is not valid:\n" + u8(err)); edit->setFocus(); return; }
    d.accept();
  });
  edit->setFocus(); edit->selectAll();
  if (execDialog(d, shotName) != QDialog::Accepted) return false;
  mask = edit->text().trimmed();
  if (quick) *quick=partial->text();
  if (cbDirs != nullptr) *applyToDirs = cbDirs->isChecked();
  return true;
}
} // namespace

bool showSelectDialog(QWidget * parent, bool select, QString & mask, bool & applyToDirectories)
{
  return maskDialog(parent, select ? "Select files" : "Unselect files", "File &mask:", select ? "select" : "unselect", false, mask, &applyToDirectories);
}

bool showFilterDialog(QWidget * parent, QString & mask, QString & quick)
{
  return maskDialog(parent, "Filter", "Show only the files matching this &mask (empty shows all):", "filter", true, mask, nullptr,&quick);
}

//===========================================================================
// Open Directory + bookmarks
//===========================================================================
static QString bookmarkKey(const QString & scope) {
  return scope.isEmpty() ? "bookmarks" : "profileBookmarks/" + scope;
}
QStringList bookmarkList(const QString & scope) { return QSettings().value(bookmarkKey(scope)).toStringList(); }
void setBookmarkList(const QStringList & list, const QString & scope) {
  QSettings s;
  if (list.isEmpty()) s.remove(bookmarkKey(scope));
  else s.setValue(bookmarkKey(scope),list);
  s.sync();
}

bool showOpenDirectoryDialog(QWidget * parent, const QString & current, const QStringList & recent,
                             QString & chosen, const QString & scope, const QString & profile)
{
  QDialog d(parent); d.setWindowTitle(FscText::tr("Open directory")); d.resize(480, 380);
  auto * lay = new QVBoxLayout(&d);
  auto * label = new QLabel(FscText::tr("&Open directory:"));
  auto * edit = new QLineEdit(current); edit->setObjectName("path"); label->setBuddy(edit);
  lay->addWidget(label); lay->addWidget(edit);
  auto * tabs = new QTabWidget; lay->addWidget(tabs, 1);

  auto * bmPage = new QWidget; auto * bmLay = new QHBoxLayout(bmPage);
  auto * list = new QListWidget; list->setObjectName("bookmarks");
  auto * scopes = new QComboBox;
  scopes->setObjectName("bookmarkScope");
  scopes->addItem(FscText::tr("Global bookmarks"),QString());
  if (!scope.isEmpty()) scopes->addItem(FscText::tr("Profile: %1").arg(profile),scope);
  lay->insertWidget(2,scopes);
  list->addItems(bookmarkList());
  QObject::connect(scopes,&QComboBox::currentIndexChanged,&d,[=] {
    list->clear();
    list->addItems(bookmarkList(scopes->currentData().toString()));
    tabs->setCurrentWidget(bmPage);
  });
  bmLay->addWidget(list, 1);
  auto * btns = new QVBoxLayout;
  auto * bAdd = new QPushButton(FscText::tr("&Add")); bAdd->setToolTip(FscText::tr("Bookmark the path typed above"));
  auto * bRemove = new QPushButton(FscText::tr("&Remove"));
  auto * bUp = new QPushButton(FscText::tr("&Up")); auto * bDown = new QPushButton(FscText::tr("&Down"));
  auto * replace = new QPushButton(FscText::tr("Update path"));
  replace->setObjectName("updateBookmark");
  btns->addWidget(bAdd); btns->addWidget(replace); btns->addWidget(bRemove); btns->addWidget(bUp); btns->addWidget(bDown); btns->addStretch(1);
  bmLay->addLayout(btns);
  tabs->addTab(bmPage, FscText::tr("Bookmarks"));

  auto * recentList = new QListWidget; recentList->addItems(recent);
  tabs->addTab(recentList, FscText::tr("Recent directories"));

  auto save = [&] { QStringList b; for (int i = 0; i < list->count(); ++i) b << list->item(i)->text(); setBookmarkList(b,scopes->currentData().toString()); };
  QObject::connect(replace,&QPushButton::clicked,&d,[&] {
    const auto value = edit->text().trimmed();
    if (!list->currentItem() || value.isEmpty() || !list->findItems(value,Qt::MatchExactly).isEmpty()) return;
    list->currentItem()->setText(value);
    save();
  });
  bAdd->setObjectName("saveBookmark");
  QObject::connect(bAdd, &QPushButton::clicked, &d, [&] {
    const QString p = edit->text().trimmed();
    if (p.isEmpty()) return;
    auto existing = list->findItems(p, Qt::MatchExactly);
    if (existing.isEmpty()) { list->addItem(p); save(); list->setCurrentRow(list->count()-1); }
    else list->setCurrentItem(existing.first());
  });
  QObject::connect(bRemove, &QPushButton::clicked, &d, [&] { delete list->takeItem(list->currentRow()); save(); });
  auto moveRow = [&](int delta) {
    const int r = list->currentRow(), to = r + delta;
    if (r < 0 || to < 0 || to >= list->count()) return;
    list->insertItem(to, list->takeItem(r)); list->setCurrentRow(to); save();
  };
  QObject::connect(bUp, &QPushButton::clicked, &d, [&] { moveRow(-1); });
  QObject::connect(bDown, &QPushButton::clicked, &d, [&] { moveRow(1); });
  for (QListWidget * l : { list, recentList })
  {
    QObject::connect(l, &QListWidget::currentTextChanged, &d, [edit](const QString & t) { if (!t.isEmpty()) edit->setText(t); });
    QObject::connect(l, &QListWidget::itemDoubleClicked, &d, [&d, edit](QListWidgetItem * it) { edit->setText(it->text()); d.accept(); });
  }

  auto * bb = okCancel(d, "Open");
  lay->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] { if (!edit->text().trimmed().isEmpty()) d.accept(); });
  edit->setFocus(); edit->selectAll();
  if (execDialog(d, "opendir") != QDialog::Accepted) return false;
  chosen = edit->text().trimmed();
  return !chosen.isEmpty();
}

//===========================================================================
// Server and Protocol Information
//===========================================================================
QString sessionInfoText(const engine::SessionInformation & info)
{
  QStringList out;
  for (const auto & r : info.session) out << u8(r.label) + ": " + u8(r.value);
  out << QString();
  for (const auto & r : info.capabilities) out << u8(r.label) + ": " + u8(r.value);
  if (!info.additional.empty()) { out << QString(); out << u8(info.additional); }
  return out.join("\n");
}

void showSessionInfoDialog(QWidget * parent, const engine::SessionInformation & info, const QString & path,
                           const std::function<bool(const QString &, engine::SpaceInfo &, QString *)> & space,
                           int session,const QString &target)
{
  QDialog d(parent); d.setWindowTitle(FscText::tr("Server and Protocol Information")); d.resize(560, 460);
  auto * lay = new QVBoxLayout(&d);
  auto * tabs = new QTabWidget; lay->addWidget(tabs, 1);

  auto makeTable = [](const std::vector<engine::InfoRow> & rows) {
    auto * t = new QTreeWidget; t->setRootIsDecorated(false); t->setHeaderLabels({ FscText::tr("Item"), FscText::tr("Value") });
    t->setAlternatingRowColors(true); t->setUniformRowHeights(true);
    for (const auto & r : rows) new QTreeWidgetItem(t, QStringList{ u8(r.label), u8(r.value) });
    t->header()->setStretchLastSection(true);
    t->setColumnWidth(0, 250);
    return t;
  };
  auto * protoPage = new QWidget; auto * protoLay = new QVBoxLayout(protoPage);
  protoLay->addWidget(makeTable(info.session), 1);
  if (!info.additional.empty())
  {
    protoLay->addWidget(new QLabel(FscText::tr("Additional information:")));
    auto * extra = new QPlainTextEdit(u8(info.additional)); extra->setReadOnly(true); extra->setFixedHeight(120);
    protoLay->addWidget(extra);
  }
  tabs->addTab(protoPage, FscText::tr("Protocol"));
  tabs->addTab(makeTable(info.capabilities), "Capabilities");

  auto * spacePage = new QWidget; auto * spLay = new QVBoxLayout(spacePage);
  auto * pathRow = new QHBoxLayout;
  auto * pathEdit = new QLineEdit(path); pathEdit->setObjectName("spacepath");
  auto * check = new QPushButton(FscText::tr("&Check space"));
  auto * pathLabel = new QLabel(FscText::tr("&Path:")); pathLabel->setBuddy(pathEdit);
  pathRow->addWidget(pathLabel); pathRow->addWidget(pathEdit, 1); pathRow->addWidget(check);
  spLay->addLayout(pathRow);
  auto * spaceTable = new QTreeWidget; spaceTable->setRootIsDecorated(false); spaceTable->setHeaderLabels({ FscText::tr("Item"), FscText::tr("Value") });
  spaceTable->setColumnWidth(0, 250);
  spLay->addWidget(spaceTable, 1);
  auto fill = [&] {
    spaceTable->clear();
    engine::SpaceInfo si; QString err;
    if (!space || !space(pathEdit->text().trimmed(), si, &err))
    { new QTreeWidgetItem(spaceTable, QStringList{ "Not available", err }); return; }
    auto row = [&](const QString & label, std::int64_t v) {
      new QTreeWidgetItem(spaceTable, QStringList{ label, v > 0 ? u8(engine::formatSize(v)) + QString("  (%L1 bytes)").arg((qlonglong)v) : QString("Unknown") });
    };
    row("Bytes on device", si.total); row("Free bytes on device", si.unused);
    row("Total bytes for user", si.totalForUser); row("Free bytes for user", si.unusedForUser);
  };
  QObject::connect(check, &QPushButton::clicked, &d, fill);
  QObject::connect(pathEdit, &QLineEdit::returnPressed, &d, fill);
  int spaceTab = tabs->addTab(spacePage, FscText::tr("Space available"));
  QObject::connect(tabs, &QTabWidget::currentChanged, &d, [&, spaceTab](int i) { if (i == spaceTab && spaceTable->topLevelItemCount() == 0) fill(); });

  tabs->addTab(new serverResources::Page(session,target),FscText::tr("Resources"));
  auto *loadPage=new QWidget;
  auto *loadLayout=new QVBoxLayout(loadPage);
  auto *targetLabel=new QLabel;
  targetLabel->setTextFormat(Qt::PlainText);
  targetLabel->setText(target);
  loadLayout->addWidget(targetLabel);
  loadLayout->addWidget(new serverResources::Series(session));
  tabs->addTab(loadPage,FscText::tr("Server load"));

  auto * bb = new QDialogButtonBox(QDialogButtonBox::Close);
  auto * copy = bb->addButton(FscText::tr("Copy to Clip&board"), QDialogButtonBox::ActionRole);
  lay->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  QObject::connect(copy, &QPushButton::clicked, &d, [&] { QApplication::clipboard()->setText(sessionInfoText(info)); });
  { bool okIdx = false; int forced = qEnvironmentVariable("WINSCP_INFO_TAB").toInt(&okIdx);   // dev: render a given page
    if (okIdx && forced >= 0 && forced < tabs->count()) tabs->setCurrentIndex(forced); }
  execDialog(d, "sessioninfo");
}
