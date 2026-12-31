//---------------------------------------------------------------------------
// transferdialog.cpp — see transferdialog.h.
//---------------------------------------------------------------------------
#include "translations.h"
#include "transferdialog.h"
#include "uicommon.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include "editmask.h"
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QSettings>
#include <QInputDialog>
#include <QUuid>
#include <QSpinBox>
#include <QVBoxLayout>
#include <QTextDocument>
#include <algorithm>

QString transferSummary(const engine::TransferSettings & x)
{
  const engine::TransferSettings d;
  QStringList parts;
  if (x.mode == 1) parts << FscText::tr("Text mode");
  else if (x.mode == 2) parts << FscText::tr("Automatic text/binary");
  if (!x.preserveTime) parts << FscText::tr("no timestamp");
  if (x.setRights) parts << FscText::tr("permissions ") + u8(x.rightsOctal);
  if (x.namePolicy) parts << FscText::tr("Review destination names");
  if (x.fileNameCase == 1) parts << FscText::tr("UPPER CASE names");
  else if (x.fileNameCase == 2) parts << FscText::tr("lower case names");
  if (!x.fileMask.empty()) parts << FscText::tr("mask: ") + u8(x.fileMask);
  if (x.excludeHidden) parts << FscText::tr("no hidden files");
  if (x.newerOnly) parts << FscText::tr("newer only");
  if (x.resume == 0) parts << FscText::tr("resume all files");
  else if (x.resume == 2) parts << FscText::tr("no resume");
  else if (x.resumeThresholdKB != d.resumeThresholdKB) parts << FscText::tr("resume above %1 KB").arg(x.resumeThresholdKB);
  if (x.verifyContent) parts<<FscText::tr("Verify file contents");
  if (x.speedLimitKB > 0) parts << QString("%1 KB/s").arg(x.speedLimitKB);
  return parts.isEmpty() ? FscText::tr("Default transfer settings") : parts.join(" \xC2\xB7 ");
}

static engine::TransferSettings readSettings(const QString & group)
{
  engine::TransferSettings x;
  QSettings s;
  s.beginGroup(group);
  x.mode = qBound(0, s.value("mode", x.mode).toInt(), 2);
  x.textMask = s8(s.value("textMask").toString());
  x.preserveTime = s.value("preserveTime", x.preserveTime).toBool();
  x.setRights = s.value("setRights", x.setRights).toBool();
  x.rightsOctal = s8(s.value("rights", u8(x.rightsOctal)).toString());
  x.namePolicy=qBound(0,s.value("namePolicy",0).toInt(),2);
  x.nameReplacement=qBound(0,s.value("nameReplacement",0).toInt(),3);
  x.fileNameCase = qBound(0, s.value("fileNameCase", x.fileNameCase).toInt(), 2);
  x.resume = qBound(0, s.value("resume", x.resume).toInt(), 2);
  x.resumeThresholdKB = s.value("resumeThresholdKB", (qlonglong)x.resumeThresholdKB).toLongLong();
  x.verifyContent=s.value("verifyContent",false).toBool();
  x.speedLimitKB = qMax(0, s.value("speedLimitKB", x.speedLimitKB).toInt());
  x.fileMask = s8(s.value("fileMask").toString());
  x.newerOnly = s.value("newerOnly", x.newerOnly).toBool();
  x.excludeHidden = s.value("excludeHidden", x.excludeHidden).toBool();
  s.endGroup();
  QString err;
  if (!validateTransferSettings(x, &err)) x = engine::TransferSettings();   // never start with settings the engine rejects
  return x;
}

engine::TransferSettings loadTransferSettings() { return readSettings("transfer"); }

static void writeSettings(QSettings & s, const QString & group, const engine::TransferSettings & x)
{
  s.beginGroup(group);
  s.setValue("mode", x.mode);
  s.setValue("textMask", u8(x.textMask));
  s.setValue("preserveTime", x.preserveTime);
  s.setValue("setRights", x.setRights);
  s.setValue("rights", u8(x.rightsOctal));
  s.setValue("fileNameCase", x.fileNameCase);
  s.setValue("namePolicy",x.namePolicy);
  s.setValue("nameReplacement",x.nameReplacement);
  s.setValue("resume", x.resume);
  s.setValue("resumeThresholdKB", (qlonglong)x.resumeThresholdKB);
  s.setValue("verifyContent",x.verifyContent);
  s.setValue("speedLimitKB", x.speedLimitKB);
  s.setValue("fileMask", u8(x.fileMask));
  s.setValue("newerOnly", x.newerOnly);
  s.setValue("excludeHidden", x.excludeHidden);
  s.endGroup();
}

void saveTransferSettings(const engine::TransferSettings & x)
{
  QSettings s;
  writeSettings(s, "transfer", x);
  s.sync();
}

bool validateTransferSettings(const engine::TransferSettings & x, QString * error)
{
  std::string why;
  if (!x.textMask.empty() && !engine::validateFileMask(x.textMask, &why))
  { if (error) *error = FscText::tr("The text file mask is not valid.\n") + u8(why); return false; }
  if (!x.fileMask.empty() && !engine::validateFileMask(x.fileMask, &why))
  { if (error) *error = FscText::tr("The file mask is not valid.\n") + u8(why); return false; }
  if (x.setRights && !QRegularExpression("^[0-7]{3,4}$").match(u8(x.rightsOctal)).hasMatch())
  { if (error) *error = FscText::tr("Permissions must be 3 or 4 octal digits, for example 644."); return false; }
  if (x.resumeThresholdKB < 0) { if (error) *error = FscText::tr("The resume threshold cannot be negative."); return false; }
  return true;
}

bool showTransferSettingsDialog(QWidget * parent, engine::TransferSettings & settings)
{
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Transfer Settings"));
  auto * outer = new QVBoxLayout(&d);

  //--- transfer mode ---
  auto * modeBox = new QGroupBox(FscText::tr("Transfer mode"));
  auto * modeLay = new QGridLayout(modeBox);
  auto * rbBinary = new QRadioButton(FscText::tr("&Binary"));
  auto * rbText = new QRadioButton(FscText::tr("&Text (plain text, html, scripts, ...)"));
  auto * rbAuto = new QRadioButton(FscText::tr("&Automatic"));
  auto * textMask = new QLineEdit;
  textMask->setPlaceholderText(u8(engine::defaultTextMask()));
  textMask->setText(u8(settings.textMask));
  textMask->setMinimumWidth(360);
  auto * maskLabel = new QLabel(FscText::tr("Transfer following files in text mode:"));
  modeLay->addWidget(rbBinary, 0, 0, 1, 2);
  modeLay->addWidget(rbText, 1, 0, 1, 2);
  modeLay->addWidget(rbAuto, 2, 0, 1, 2);
  modeLay->addWidget(maskLabel, 3, 0); modeLay->addWidget(textMask, 3, 1);
  textMask->setObjectName("textMask");
  auto *editTextMask=maskEditor::button(textMask);
  modeLay->addWidget(editTextMask,3,2);
  auto * modeHint = new QLabel(FscText::tr("Text mode converts line endings between this computer (LF) and the server."));
  modeHint->setStyleSheet("color: gray;"); modeHint->setWordWrap(true);
  modeLay->addWidget(modeHint, 4, 0, 1, 2);
  (settings.mode == 1 ? rbText : settings.mode == 2 ? rbAuto : rbBinary)->setChecked(true);
  outer->addWidget(modeBox);

  auto * row = new QHBoxLayout;
  //--- common options ---
  auto * commonBox = new QGroupBox(FscText::tr("Common options"));
  auto * commonLay = new QFormLayout(commonBox);
  auto * cbTime = new QCheckBox(FscText::tr("&Preserve timestamp")); cbTime->setChecked(settings.preserveTime);
  auto * nameCase = new QComboBox; nameCase->addItems({ FscText::tr("No change"), FscText::tr("Upper case"), FscText::tr("Lower case") });
  nameCase->setCurrentIndex(qBound(0, settings.fileNameCase, 2));
  auto *policy=new QComboBox;
  policy->setObjectName("namePolicy");
  policy->addItems({FscText::tr("No change"),"Windows","macOS Finder"});
  policy->setCurrentIndex(settings.namePolicy);
  auto *replacement=new QComboBox;
  replacement->setObjectName("nameReplacement");
  replacement->addItems({"_","-",FscText::tr("Encode as %XX"),FscText::tr("Restore %XX names")});
  replacement->setEnabled(policy->currentIndex()!=0);
  QObject::connect(policy,&QComboBox::currentIndexChanged,replacement,[replacement](int i){replacement->setEnabled(i!=0);});
  replacement->setCurrentIndex(settings.nameReplacement);
  commonLay->addRow(FscText::tr("Review copy names for"),policy);
  commonLay->addRow(FscText::tr("Replacement"),replacement);
  commonLay->addRow(cbTime);
  commonLay->addRow(FscText::tr("File &name modification:"), nameCase);
  row->addWidget(commonBox, 1);

  //--- upload options ---
  auto * upBox = new QGroupBox(FscText::tr("Upload options"));
  auto * upLay = new QFormLayout(upBox);
  auto * cbRights = new QCheckBox(FscText::tr("Set pe&rmissions:")); cbRights->setChecked(settings.setRights);
  auto * rights = new QLineEdit(u8(settings.rightsOctal)); rights->setMaximumWidth(70); rights->setMaxLength(4);
  upLay->addRow(cbRights, rights);
  auto * upHint = new QLabel(FscText::tr("Octal, e.g. 644. Directories also get x."));
  upHint->setStyleSheet("color: gray;");
  upLay->addRow(upHint);
  row->addWidget(upBox, 1);
  outer->addLayout(row);

  //--- other ---
  auto * otherBox = new QGroupBox(FscText::tr("Other"));
  auto * otherLay = new QFormLayout(otherBox);
  auto * fileMask = new QLineEdit(u8(settings.fileMask));
  fileMask->setPlaceholderText(FscText::tr("all files   (example:  *.html; *.css | *.bak; temp/ )"));
  auto * cbHidden = new QCheckBox(FscText::tr("E&xclude hidden files")); cbHidden->setChecked(settings.excludeHidden);
  auto * cbNewer = new QCheckBox(FscText::tr("Ne&w and updated files only")); cbNewer->setChecked(settings.newerOnly);
  fileMask->setObjectName("fileMask");
  auto *maskRow=new QHBoxLayout;
  maskRow->addWidget(fileMask,1);
  maskRow->addWidget(maskEditor::button(fileMask));
  otherLay->addRow(FscText::tr("File &mask:"),maskRow);
  otherLay->addRow(cbHidden);
  otherLay->addRow(cbNewer);
  auto * resume = new QComboBox;
  resume->addItems({ FscText::tr("All files"), FscText::tr("Files above the size below"), FscText::tr("Disable") });
  resume->setCurrentIndex(qBound(0, settings.resume, 2));
  auto * threshold = new QSpinBox; threshold->setRange(0, 100000000); threshold->setSuffix(" KB");
  threshold->setValue((int)std::min<std::int64_t>(std::max<std::int64_t>(settings.resumeThresholdKB, 0), 100000000));
  resume->setObjectName("resume");
  cbTime->setObjectName("preserveTime");
  rbAuto->setObjectName("autoMode");
  auto * resumeRow = new QWidget; auto * resumeLay = new QHBoxLayout(resumeRow); resumeLay->setContentsMargins(0, 0, 0, 0);
  resumeLay->addWidget(resume, 1); resumeLay->addWidget(threshold);
  otherLay->addRow(FscText::tr("Transfer resume / to temporary file name for:"), resumeRow);
  auto * speed = new QSpinBox; speed->setObjectName("jobSpeed"); speed->setRange(0, 10000000); speed->setSuffix(" KB/s"); speed->setSpecialValueText("Unlimited");
  speed->setSingleStep(128); speed->setValue(qMax(0, settings.speedLimitKB));
  otherLay->addRow(FscText::tr("Default &speed per transfer (KB/s):"), speed);
  auto *verify=new QCheckBox(FscText::tr("Verify file contents"));
  verify->setObjectName("verifyContent");
  verify->setChecked(settings.verifyContent);
  otherLay->addRow(verify);
  outer->addWidget(otherBox);

  auto sync = [=] {
    editTextMask->setEnabled(rbAuto->isChecked());
    textMask->setEnabled(rbAuto->isChecked()); maskLabel->setEnabled(rbAuto->isChecked());
    rights->setEnabled(cbRights->isChecked());
    threshold->setEnabled(resume->currentIndex() == 1);
  };
  for (QRadioButton * rb : { rbBinary, rbText, rbAuto }) QObject::connect(rb, &QRadioButton::toggled, &d, [=](bool) { sync(); });
  QObject::connect(cbRights, &QCheckBox::toggled, &d, [=](bool) { sync(); });
  QObject::connect(resume, &QComboBox::currentIndexChanged, &d, [=](int) { sync(); });
  sync();

  engine::TransferSettings result = settings;
  auto collect = [&] {
    engine::TransferSettings x;
    x.mode = rbText->isChecked() ? 1 : rbAuto->isChecked() ? 2 : 0;
    x.textMask = s8(textMask->text().trimmed());
    x.preserveTime = cbTime->isChecked();
    x.setRights = cbRights->isChecked();
    x.rightsOctal = s8(rights->text().trimmed());
    x.fileNameCase = nameCase->currentIndex();
    x.namePolicy=policy->currentIndex();
    x.nameReplacement=replacement->currentIndex();
    x.resume = resume->currentIndex();
    x.resumeThresholdKB = threshold->value();
    x.verifyContent=verify->isChecked();
    x.speedLimitKB = speed->value();
    x.fileMask = s8(fileMask->text().trimmed());
    x.newerOnly = cbNewer->isChecked();
    x.excludeHidden = cbHidden->isChecked();
    return x;
  };

  auto * bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults);
  outer->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  QObject::connect(bb->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, &d, [&] {
    engine::TransferSettings def;
    rbBinary->setChecked(true); textMask->clear(); cbTime->setChecked(def.preserveTime);
    cbRights->setChecked(def.setRights); rights->setText(u8(def.rightsOctal)); nameCase->setCurrentIndex(0); policy->setCurrentIndex(0); replacement->setCurrentIndex(0);
    fileMask->clear(); cbHidden->setChecked(false); cbNewer->setChecked(false);
    resume->setCurrentIndex(def.resume); threshold->setValue((int)def.resumeThresholdKB); speed->setValue(0); verify->setChecked(false);
    sync();
  });
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] {
    engine::TransferSettings x = collect();
    QString err;
    if (!validateTransferSettings(x, &err)) { appMessage(&d, FscText::tr("Transfer Settings"), err); return; }
    result = x;
    d.accept();
  });

  if (execDialog(d, "transfersettings") != QDialog::Accepted) return false;
  QString err;
  engine::TransferSettings x = collect();          // (scripted accept bypasses the OK handler)
  if (!validateTransferSettings(x, &err)) return false;
  settings = x;
  return true;
}

QString presetNameError(const TransferPresets & presets, const QString & name, const QString & except)
{
  if (name.trimmed().isEmpty()) return FscText::tr("Enter a preset name.");
  for (auto it = presets.cbegin(); it != presets.cend(); ++it)
    if (it.key() != except && it->name.compare(name.trimmed(), Qt::CaseInsensitive) == 0)
      return FscText::tr("A preset with this name already exists.");
  return {};
}

TransferPresets loadTransferPresets()
{
  TransferPresets result;
  QSettings s;
  s.beginGroup("transferPresets");
  for (const auto & id : s.childGroups()) {
    const auto name = s.value(id + "/name").toString().trimmed();
    if (QUuid(id).isNull() || !presetNameError(result, name).isEmpty()) continue;
    result.insert(id, {name, readSettings("transferPresets/" + id)});
  }
  return result;
}

static QString profileKey(const QString & site)
{
  return QUuid(site).isNull() ? QString() : QSettings().value("transferProfiles/" + site + "/selection").toString();
}

engine::TransferSettings profileTransfers(const QString & site)
{
  const auto key = profileKey(site);
  if (key == "custom") return readSettings("transferProfiles/" + site);
  if (!key.isEmpty()) {
    const auto presets = loadTransferPresets();
    if (presets.contains(key)) return presets.value(key).settings;
  }
  return engine::transferSettings();
}

void editProfileTransfers(QWidget * parent, const QString & site)
{
  if (QUuid(site).isNull()) return;
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Transfer defaults for this site"));
  auto * layout = new QVBoxLayout(&d);
  auto * list = new QComboBox;
  list->setObjectName("profileDefault");
  layout->addWidget(list);
  list->addItem(FscText::tr("Global settings"), QString());
  const auto presets = loadTransferPresets();
  for (auto it = presets.cbegin(); it != presets.cend(); ++it)
    list->addItem(it->name, it.key());
  list->addItem(FscText::tr("Custom settings"), "custom");
  list->setCurrentIndex(qMax(0, list->findData(profileKey(site))));
  auto custom = profileTransfers(site);
  auto * summary = new QLabel;
  summary->setTextFormat(Qt::PlainText);
  summary->setWordWrap(true);
  layout->addWidget(summary);
  auto * edit = new QPushButton(FscText::tr("Edit custom settings…"));
  edit->setObjectName("editCustom");
  layout->addWidget(edit);
  auto update = [&] {
    const auto key = list->currentData().toString();
    edit->setEnabled(key == "custom");
    summary->setText(transferSummary(key == "custom" ? custom :
      key.isEmpty() ? engine::transferSettings() : presets.value(key).settings));
  };
  QObject::connect(list, &QComboBox::currentIndexChanged, &d, update);
  QObject::connect(edit, &QPushButton::clicked, &d, [&] {
    if (showTransferSettingsDialog(&d, custom)) update();
  });
  update();
  auto * buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  QObject::connect(buttons, &QDialogButtonBox::accepted, &d, &QDialog::accept);
  QObject::connect(buttons, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  if (d.exec() != QDialog::Accepted) return;
  QSettings s;
  const auto group = "transferProfiles/" + site;
  const auto key = list->currentData().toString();
  s.remove(group);
  if (!key.isEmpty()) s.setValue(group + "/selection", key);
  if (key == "custom") writeSettings(s, group, custom);
  s.sync();
  if (s.status() != QSettings::NoError)
    appMessage(parent, d.windowTitle(), FscText::tr("Could not save the transfer defaults."));
}

bool saveTransferPresets(const TransferPresets & presets)
{
  for (auto it = presets.cbegin(); it != presets.cend(); ++it) {
    QString error;
    if (QUuid(it.key()).isNull() || !presetNameError(presets, it->name, it.key()).isEmpty() ||
        !validateTransferSettings(it->settings, &error)) return false;
  }
  QSettings s;
  s.beginGroup("transferProfiles");
  for (const auto & site : s.childGroups()) {
    const auto key = s.value(site + "/selection").toString();
    if (key != "custom" && !presets.contains(key)) s.remove(site);
  }
  s.endGroup();
  s.remove("transferPresets");
  for (auto it = presets.cbegin(); it != presets.cend(); ++it) {
    const auto group = "transferPresets/" + it.key();
    s.setValue(group + "/name", it->name);
    writeSettings(s, group, it->settings);
  }
  s.sync();
  return s.status() == QSettings::NoError;
}

void TransferChoice::addControls(QWidget * parent, QVBoxLayout * layout)
{
  auto * selector = new QComboBox;
  selector->setObjectName("transferPreset");
  selector->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  selector->setMinimumContentsLength(24);
  selector->setSizePolicy(QSizePolicy::Expanding,QSizePolicy::Fixed);
  auto *label = new QLabel(FscText::tr("Transfer preset"));
  label->setBuddy(selector);
  layout->addWidget(label);
  layout->addWidget(selector);
  auto * buttons = new QHBoxLayout;
  layout->addLayout(buttons);
  auto action = [&](const QString & text, const QString & id) {
    auto * b = new QPushButton(text);
    b->setObjectName(id);
    b->setAutoDefault(false);
    buttons->addWidget(b);
    return b;
  };
  auto * create = action(FscText::tr("New…"), "newPreset");
  auto * edit = action(FscText::tr("Edit…"), "editPreset");
  auto * rename = action(FscText::tr("Rename…"), "renamePreset");
  auto * remove = action(FscText::tr("Delete"), "deletePreset");
  auto * summary = new QLabel;
  summary->setObjectName("effectiveSettings");
  summary->setWordWrap(true);
  summary->setTextFormat(Qt::PlainText);
  layout->addWidget(summary);
  auto * adjust = new QPushButton(FscText::tr("Adjust for this transfer…"));
  adjust->setObjectName("adjustOnce");
  adjust->setAutoDefault(false);
  layout->addWidget(adjust, 0, Qt::AlignLeft);
  auto *verify = new QCheckBox(FscText::tr("Verify file contents"));
  verify->setObjectName("verifyJob");
  layout->addWidget(verify);
  auto show = [=](bool once) {
    verify->setChecked(settings.verifyContent);
    auto text = transferSummary(settings);
    if (!settings.mode) text.prepend(FscText::tr("Binary · "));
    if (settings.mode == 2 && !settings.textMask.empty()) text += " · " + u8(settings.textMask);
    if (settings.preserveTime) text += FscText::tr(" · keep timestamp");
    if (settings.resume == 1 && settings.resumeThresholdKB == 100) text += FscText::tr(" · resume above 100 KB");
    if (!settings.speedLimitKB) text += FscText::tr(" · no job limit");
    summary->setText(once ? FscText::tr("This transfer only · ") + text : text);
  };
  QObject::connect(verify,&QCheckBox::clicked,parent,[=](bool checked) {
    settings.verifyContent=checked;
    show(true);
  });
  QObject::connect(selector, &QComboBox::currentIndexChanged, parent, [=] {
    selector->setToolTip(Qt::convertFromPlainText(selector->currentText()));
    selector->setAccessibleDescription(selector->currentText());
    const auto id = selector->currentData().toString();
    settings = id == "custom" ? profileTransfers(site) : id.isEmpty() ? engine::transferSettings() : presets.value(id).settings;
    for (auto * button : {edit, rename, remove}) button->setEnabled(presets.contains(id));
    show(false);
  });
  auto refresh = [=](const QString & selected) {
    selector->clear();
    selector->addItem(FscText::tr("Global settings"), QString());
    if (profileKey(site) == "custom") selector->addItem(FscText::tr("Custom site settings"), "custom");
    for (auto it = presets.cbegin(); it != presets.cend(); ++it)
      selector->addItem(it->name, it.key());
    selector->setCurrentIndex(qMax(0, selector->findData(selected)));
  };
  refresh(profileKey(site));
  auto getName = [=](const QString & id) {
    QString name = presets.value(id).name;
    for (;;) {
      bool ok = false;
      name = QInputDialog::getText(parent, FscText::tr("Transfer preset"), FscText::tr("Name"),
                                   QLineEdit::Normal, name, &ok).trimmed();
      if (!ok) return QString();
      auto error = presetNameError(presets, name, id);
      if (error.isEmpty()) return name;
      appMessage(parent, FscText::tr("Transfer preset"), error);
    }
  };
  QObject::connect(create, &QPushButton::clicked, parent, [=] {
    const auto name = getName({});
    auto draft = settings;
    if (name.isEmpty() || !showTransferSettingsDialog(parent, draft)) return;
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    presets.insert(id, {name, draft});
    dirty = true;
    refresh(id);
  });
  QObject::connect(edit, &QPushButton::clicked, parent, [=] {
    auto & preset = presets[selector->currentData().toString()];
    if (!showTransferSettingsDialog(parent, preset.settings)) return;
    settings = preset.settings;
    dirty = true;
    show(false);
  });
  QObject::connect(rename, &QPushButton::clicked, parent, [=] {
    const auto id = selector->currentData().toString();
    const auto name = getName(id);
    if (name.isEmpty()) return;
    presets[id].name = name;
    selector->setItemText(selector->currentIndex(), name);
    dirty = true;
  });
  QObject::connect(remove, &QPushButton::clicked, parent, [=] {
    QSettings s;
    s.beginGroup("sites");
    QStringList affected;
    for (const auto & name : s.childGroups())
      if (profileKey(s.value(name + "/siteId").toString()) == selector->currentData().toString())
        affected << name;
    QString text = FscText::tr("Delete the selected preset?");
    if (!affected.isEmpty())
      text += "\n\n" + FscText::tr("These sites will revert to global settings:") + "\n" + affected.join("\n");
    QMessageBox box(QMessageBox::Question, FscText::tr("Transfer preset"), text,
                    QMessageBox::Yes | QMessageBox::Cancel, parent);
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::Cancel);
    if (box.exec() != QMessageBox::Yes) return;
    presets.remove(selector->currentData().toString());
    dirty = true;
    refresh({});
  });
  QObject::connect(adjust, &QPushButton::clicked, parent, [=] {
    if (showTransferSettingsDialog(parent, settings)) show(true);
  });
}
