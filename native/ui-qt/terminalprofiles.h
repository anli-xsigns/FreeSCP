#pragma once
#include "translations.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFontComboBox>
#include <QFontDatabase>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QUuid>
#include <QCryptographicHash>

namespace terminalProfiles {
struct Profile {
  QString name,font;
  int points=12,theme=0,cursor=0,lines=2000;
  QVariantMap values() const {
    return {{"name",name},{"font",font},{"points",points},{"theme",theme},{"cursor",cursor},{"lines",lines}};
  }
  static Profile read(const QVariantMap &v) {
    return {v.value("name").toString(),v.value("font").toString(),qBound(7,v.value("points",12).toInt(),44),
      qBound(0,v.value("theme").toInt(),2),qBound(0,v.value("cursor").toInt(),1),
      qBound(20,v.value("lines",2000).toInt(),50000)};
  }
  void apply(QPlainTextEdit *screen) const {
    auto face=QFontDatabase::systemFont(QFontDatabase::FixedFont);
    if (QFontDatabase::families().contains(font)) face.setFamily(font);
    face.setPointSize(points);
    screen->setFont(face);
    screen->setCursorWidth(cursor?qMax(2,screen->fontMetrics().horizontalAdvance('M')):2);
    screen->setMaximumBlockCount(lines);
    const QStringList themes={"background:#101921;color:#e1edf0;selection-background-color:#385975",
      "background:#faf8f1;color:#172636;selection-background-color:#aed8ff;selection-color:#142838",
      "background:#000000;color:#80fba7;selection-background-color:#1c5330"};
    screen->setStyleSheet("QPlainTextEdit {"+themes.value(theme)+"}");
  }
};
inline QString ref(const QString &site,const QString &endpoint) {
  return site.isEmpty()?"adhoc-"+QString::fromLatin1(QCryptographicHash::hash(endpoint.toUtf8(),QCryptographicHash::Sha256).toHex()):site;
}
inline Profile assigned(const QString &reference) {
  QSettings s;
  auto id=s.value("terminal/assignments").toMap().value(reference).toString();
  return Profile::read(s.value("terminal/profiles").toMap().value(id).toMap());
}
inline bool edit(QWidget *parent,const QString &reference) {
  QSettings s;
  auto items=s.value("terminal/profiles").toMap();
  auto assignments=s.value("terminal/assignments").toMap();
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Terminal profiles"));
  QFormLayout layout(&dialog);
  QComboBox choice,theme,cursor;
  QLineEdit name;
  QFontComboBox face;
  face.setFontFilters(QFontComboBox::MonospacedFonts);
  QSpinBox points,lines;
  points.setRange(7,44);
  lines.setRange(20,50000);
  points.setObjectName("points");
  lines.setObjectName("lines");
  choice.setObjectName("profiles");
  name.setObjectName("profileName");
  theme.addItems({FscText::tr("Dark"),FscText::tr("Light"),FscText::tr("Green on black")});
  cursor.addItems({FscText::tr("Bar"),FscText::tr("Block")});
  layout.addRow(FscText::tr("Profile for this connection"),&choice);
  QHBoxLayout actions;
  QPushButton create(FscText::tr("New")),copy(FscText::tr("Duplicate")),remove(FscText::tr("Delete"));
  create.setObjectName("create");
  copy.setObjectName("copy");
  remove.setObjectName("remove");
  for (auto *b:{&create,&copy,&remove}) actions.addWidget(b);
  layout.addRow(&actions);
  layout.addRow(FscText::tr("Name"),&name);
  layout.addRow(FscText::tr("Font"),&face);
  layout.addRow(FscText::tr("Size"),&points);
  layout.addRow(FscText::tr("Colors"),&theme);
  layout.addRow(FscText::tr("Cursor"),&cursor);
  layout.addRow(FscText::tr("Scrollback lines"),&lines);
  QPlainTextEdit preview;
  preview.setPlainText("FreeSCP · SSH\nÄ Ö Ü · 0123456789\n$ ");
  preview.setReadOnly(true);
  preview.setMaximumHeight(140);
  layout.addRow(&preview);
  QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout.addRow(&buttons);
  bool loading=false;
  auto current=[&]{return choice.currentData().toString();};
  auto update=[&] {
    if (loading || current().isEmpty()) return;
    Profile item{name.text().trimmed(),face.currentFont().family(),points.value(),theme.currentIndex(),cursor.currentIndex(),lines.value()};
    items[current()]=item.values();
    choice.setItemText(choice.currentIndex(),item.name);
    item.apply(&preview);
    QSet<QString> used;
    bool valid=true;
    for (const auto &v:items) {
      const auto label=v.toMap().value("name").toString().trimmed().toCaseFolded();
      if (label.isEmpty() || used.contains(label)) valid=false;
      used.insert(label);
    }
    buttons.button(QDialogButtonBox::Ok)->setEnabled(valid);
  };
  auto load=[&] {
    loading=true;
    const auto id=current();
    const auto item=Profile::read(items.value(id).toMap());
    for (auto *widget:QList<QWidget*>{&name,&face,&points,&theme,&cursor,&lines,&copy,&remove})
      widget->setEnabled(!id.isEmpty());
    name.setText(item.name);
    face.setCurrentFont(item.font.isEmpty()?QFontDatabase::systemFont(QFontDatabase::FixedFont):QFont(item.font));
    points.setValue(item.points);
    lines.setValue(item.lines);
    theme.setCurrentIndex(item.theme);
    cursor.setCurrentIndex(item.cursor);
    item.apply(&preview);
    loading=false;
    if (id.isEmpty()) buttons.button(QDialogButtonBox::Ok)->setEnabled(true);
    else update();
  };
  auto refresh=[&](const QString &id) {
    QSignalBlocker block(choice);
    choice.clear();
    choice.addItem(FscText::tr("Default"),QString());
    for (auto it=items.begin();it!=items.end();++it) choice.addItem(it.value().toMap()["name"].toString(),it.key());
    choice.setCurrentIndex(qMax(0,choice.findData(id)));
    load();
  };
  auto add=[&](Profile item) {
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    item.name=item.name.isEmpty()?FscText::tr("New profile"):item.name+" 2";
    items[id]=item.values();
    refresh(id);
    name.selectAll();
    name.setFocus();
  };
  QObject::connect(&create,&QPushButton::clicked,&dialog,[&]{add({});});
  QObject::connect(&copy,&QPushButton::clicked,&dialog,[&]{add(Profile::read(items.value(current()).toMap()));});
  QObject::connect(&remove,&QPushButton::clicked,&dialog,[&]{
    items.remove(current());
    for (const auto &key:assignments.keys()) if (assignments.value(key).toString()==current()) assignments.remove(key);
    refresh({});
  });
  QObject::connect(&choice,&QComboBox::currentIndexChanged,&dialog,load);
  QObject::connect(&name,&QLineEdit::textChanged,&dialog,update);
  QObject::connect(&face,&QFontComboBox::currentFontChanged,&dialog,update);
  for (auto *box:{&theme,&cursor}) QObject::connect(box,&QComboBox::currentIndexChanged,&dialog,update);
  for (auto *spin:{&points,&lines}) QObject::connect(spin,&QSpinBox::valueChanged,&dialog,update);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  refresh(assignments.value(reference).toString());
  if (!dialog.exec()) return false;
  if (current().isEmpty()) assignments.remove(reference);
  else assignments[reference]=current();
  s.setValue("terminal/profiles",items);
  s.setValue("terminal/assignments",assignments);
  s.sync();
  return s.status()==QSettings::NoError;
}
}
