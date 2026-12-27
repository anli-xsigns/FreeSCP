#pragma once
#include "editorfont.h"
#include "shortcuts.h"
#include "transferdialog.h"
#include "translations.h"
#include <QCheckBox>
#include <QFileDialog>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QRegularExpression>
#include <QDialog>
#include <QSet>
#include <QUuid>

namespace preferencefile {
using Object=QJsonObject;
inline const QStringList groups{"appearance","controls","transfer"};
inline QString title(const QString &group) {
  if (group=="appearance") return FscText::tr("Appearance");
  if (group=="controls") return FscText::tr("Controls");
  return FscText::tr("Transfer");
}
inline QStringList styleKeys() {
  return {"editor","lists","log","queue"};
}
inline QStringList fields(const QString &group) {
  if (group=="appearance") {
    QStringList result{"prefs/appearance","icons/tools","icons/lists","prefs/altColors"};
    for (auto area : styleKeys()) for (auto name : {"family","size","text","background"})
      result<<area+"/"+name;
    return result;
  }
  if (group=="controls")
    return {"win/explorer","panel/showBookmarks","prefs/showHidden","prefs/compareBySize",
            "prefs/compareByTime","toolbars/main","toolbars/left","toolbars/right","shortcuts"};
  return {"prefs/parallelMax","prefs/bandwidthKB","settings","presets"};
}
inline Object transfer(const engine::TransferSettings &t) {
  return {{"mode",t.mode},{"textMask",QString::fromStdString(t.textMask)},
          {"preserveTime",t.preserveTime},{"setRights",t.setRights},
          {"rights",QString::fromStdString(t.rightsOctal)},{"fileNameCase",t.fileNameCase},
          {"resume",t.resume},{"resumeThresholdKB",double(t.resumeThresholdKB)},
          {"speedLimitKB",t.speedLimitKB},{"fileMask",QString::fromStdString(t.fileMask)},
          {"verifyContent",t.verifyContent},{"newerOnly",t.newerOnly},{"excludeHidden",t.excludeHidden}};
}
inline bool number(QJsonValue v,int low,int high) {
  if (!v.isDouble()) return false;
  int n=v.toInt(-1);
  return n>=low && n<=high && v.toDouble()==n;
}
inline bool string(QJsonValue v,int limit) {
  return v.isString() && v.toString().size()<=limit && !v.toString().contains(QChar::Null);
}
inline bool validTransfer(const Object &o) {
  engine::TransferSettings t;
  auto keys=transfer(t);
  if (!o.contains("verifyContent")) keys.remove("verifyContent"); // earlier exports
  else if (!o["verifyContent"].isBool()) return false;
  if (o.keys()!=keys.keys()) return false;
  for (auto key : {"mode","resume","fileNameCase"}) if (!number(o[key],0,2)) return false;
  for (auto key : {"preserveTime","setRights","excludeHidden","newerOnly"}) if (!o[key].isBool()) return false;
  if (!number(o["speedLimitKB"],0,10000000) || !number(o["resumeThresholdKB"],0,100000000) ||
      !string(o["textMask"],4096) || !string(o["fileMask"],4096) || !string(o["rights"],4)) return false;
  t.fileMask=o["fileMask"].toString().toStdString();
  t.textMask=o["textMask"].toString().toStdString();
  t.setRights=o["setRights"].toBool();
  t.rightsOctal=o["rights"].toString().toStdString();
  QString error;
  return validateTransferSettings(t,&error);
}
inline Object snapshot(const QStringList &selected) {
  QSettings s;
  Object data;
  for (const auto &group : groups) if (selected.contains(group)) {
    Object values;
    for (const auto &key : fields(group)) {
      if (key=="settings") values[key]=transfer(loadTransferSettings());
      else if (key=="presets") {
        Object presets;
        for (const auto &preset : loadTransferPresets()) presets[preset.name]=transfer(preset.settings);
        values[key]=presets;
      } else if (key=="shortcuts") {
        Object overrides;
        const auto map=s.value(shortcuts::store).toMap();
        for (const auto &id : shortcuts::commands.keys())
          if (map.contains(id)) overrides[id]=map[id].toString();
        values[key]=overrides;
      } else if (!s.contains(key)) values[key]=QJsonValue::Null;
      else if (key.endsWith("/background") || key.endsWith("/text"))
        values[key]=s.value(key).value<QColor>().name();
      else if (key.startsWith("toolbars/")) values[key]=QJsonArray::fromStringList(s.value(key).toStringList());
      else if (key.endsWith("/family")) values[key]=s.value(key).toString();
      else if (key.endsWith("/size") || key.startsWith("icons/") || key=="prefs/appearance" ||
               key=="prefs/parallelMax" || key=="prefs/bandwidthKB") values[key]=s.value(key).toInt();
      else values[key]=s.value(key).toBool();
    }
    data[group]=values;
  }
  return {{"format","FreeSCP preferences"},{"version",1},{"platform",shortcuts::store.section('/',1)},{"categories",data}};
}

struct Plan {
  QVariantMap changes;
  QStringList preview, warnings;
  void put(QString key,QVariant value,QString caption={}) {
    auto old=QSettings().value(key);
    if (old==value && old.isValid()==value.isValid()) return;
    changes.insert(key,value);
    if (!caption.isEmpty()) preview<<caption;
    else {
      auto show=[](QVariant v) {
        if (!v.isValid()) return FscText::tr("Default");
        if (v.userType()==QMetaType::QStringList) return v.toStringList().join(" ");
        return v.toString();
      };
      preview<<key+": "+show(old)+" → "+show(value);
    }
  }
  void putTransfer(QString prefix,const Object &o) {
    for (auto it=o.begin();it!=o.end();++it)
      put(prefix+"/"+it.key(),it.value().isBool()?QVariant(it.value().toBool()):
          it.value().isDouble()?QVariant(it.value().toInt()):QVariant(it.value().toString()));
  }
  bool presets(const Object &values) {
    if (values.size()>256) return false;
    const auto existing=loadTransferPresets();
    QSet<QString> seen;
    for (auto it=values.begin();it!=values.end();++it) {
      const auto name=it.key();
      if (name.trimmed()!=name || name.isEmpty() || !string(name,128) ||
          seen.contains(name.toCaseFolded()) || !validTransfer(it.value().toObject())) return false;
      seen.insert(name.toCaseFolded());
      // Never rewrite a preset already referenced by a saved site.
      bool found=false;
      for (const auto &preset : existing) if (!preset.name.compare(name,Qt::CaseInsensitive)) {
        found=true;
        if (transfer(preset.settings)!=it.value().toObject())
          warnings<<FscText::tr("Existing preset kept: ")+name;
      }
      if (found) continue;
      const auto prefix="transferPresets/"+QUuid::createUuid().toString(QUuid::WithoutBraces);
      put(prefix+"/name",name,FscText::tr("Add preset: ")+name);
      putTransfer(prefix,it.value().toObject());
    }
    return true;
  }
  bool bindings(const Object &o,bool otherPlatform) {
    QVariantMap map;
    for (auto it=o.begin();it!=o.end();++it) {
      if (!string(it.value(),100)) return false;
      if (!shortcuts::commands.contains(it.key())) {
        if (!otherPlatform || (it.key()!="main-home-directory" && it.key()!="quickLook" &&
                              it.key()!="main-refresh-alternative")) return false;
        warnings<<FscText::tr("Unavailable command: ")+it.key();
        continue;
      }
      const auto text=it.value().toString();
      const auto k=QKeySequence::fromString(text,QKeySequence::PortableText);
      if (!text.isEmpty() && (k.isEmpty() || k.count()!=1 || k[0].key()==Qt::Key_unknown ||
          k.toString(QKeySequence::PortableText)!=text)) return false;
      map.insert(it.key(),text);
    }
    for (const auto &id : map.keys()) {
      auto clash=shortcuts::conflict(id,map);
      if (!clash.isEmpty()) {
        warnings<<FscText::tr("Shortcuts unchanged. Conflict: ")+shortcuts::commands[id].name+" / "+clash;
        return true;
      }
    }
    const auto old=QSettings().value(shortcuts::store).toMap();
    for (const auto &id : shortcuts::commands.keys()) {
      auto from=shortcuts::label(id,old), to=shortcuts::label(id,map);
      if (from!=to) preview<<shortcuts::commands[id].name+": "+from+" → "+to;
    }
    if (old!=map) changes[shortcuts::store]=map;
    return true;
  }
  bool category(QString group,const Object &o,bool otherPlatform) {
    auto allowed=fields(group);
    allowed.sort();
    if (allowed!=o.keys()) return false;
    preview<<title(group);
    for (auto key : allowed) {
      const auto v=o[key];
      if (key=="settings") {
        if (!validTransfer(v.toObject())) return false;
        putTransfer("transfer",v.toObject());
      } else if (key=="presets") {
        if (!v.isObject() || !presets(v.toObject())) return false;
      } else if (key=="shortcuts") {
        if (!v.isObject() || !bindings(v.toObject(),otherPlatform)) return false;
      } else if (v.isNull()) put(key,{});
      else if (key.startsWith("toolbars/")) {
        if (!v.isArray() || v.toArray().size()>128) return false;
        const auto ids=key=="toolbars/main" ? QString("tab disconnect sync compare browse terminal queue log transfer preferences")
                                            : QString("open filter back forward parent root home refresh find tree");
        QStringList order;
        for (auto item : v.toArray()) {
          auto id=item.toString();
          if (id!="-" && (order.contains(id) || !ids.split(' ').contains(id))) return false;
          order<<id;
        }
        put(key,order);
      } else if (key.endsWith("/family")) {
        if (!string(v,200)) return false;
        const auto fallback=key=="editor/family" ? editorfont::system() : QApplication::font();
        if (v.toString()==fallback.family() || QFontDatabase::families().contains(v.toString())) put(key,v.toString());
        else { warnings<<FscText::tr("Missing font. Using default: ")+v.toString(); put(key,{}); }
      } else if (key.endsWith("/background") || key.endsWith("/text")) {
        if (!string(v,7) || !QRegularExpression("^#[0-9a-fA-F]{6}$").match(v.toString()).hasMatch()) return false;
        put(key,QColor(v.toString()));
      } else if (key.endsWith("/size") || key.startsWith("icons/") || key=="prefs/appearance" ||
                 key=="prefs/parallelMax" || key=="prefs/bandwidthKB") {
        bool font=key.endsWith("/size"), jobs=key=="prefs/parallelMax";
        if (!number(v,font?6:jobs?1:0,font?72:jobs?9:key=="prefs/bandwidthKB"?10000000:2)) return false;
        put(key,v.toInt());
      } else {
        if (!v.isBool()) return false;
        put(key,v.toBool());
      }
    }
    if (group=="appearance") for (auto area : styleKeys()) {
      editorfont::Style style(area,QApplication::font());
      style.text=QColor(o[area+"/text"].toString());
      style.background=QColor(o[area+"/background"].toString());
      if (!style.valid()) return false;
    }
    return true;
  }
  bool read(const QByteArray &bytes) {
    if (bytes.size()>1024*1024) return false;
    const auto doc=QJsonDocument::fromJson(bytes).object();
    if (doc.size()!=4 || doc["format"]!="FreeSCP preferences" || !number(doc["version"],1,1) ||
        (doc["platform"]!="macos" && doc["platform"]!="linux")) return false;
    const auto data=doc["categories"].toObject();
    if (data.isEmpty()) return false;
    Plan checked;
    for (auto it=data.begin();it!=data.end();++it) {
      if (!groups.contains(it.key()) || !checked.category(it.key(),it.value().toObject(),
           doc["platform"].toString()!=shortcuts::store.section('/',1))) return false;
    }
    *this=checked;
    return true;
  }
  bool apply() const {
    QSettings s;
    s.sync();
    if (s.status()!=QSettings::NoError || !s.isWritable()) return false;
    QVariantMap before;
    auto write=[&](const QVariantMap &map) {
      for (auto it=map.begin();it!=map.end();++it)
        if (it.value().isValid()) s.setValue(it.key(),it.value()); else s.remove(it.key());
      s.sync();
    };
    for (const auto &key : changes.keys()) before[key]=s.value(key);
    write(changes);
    if (s.status()==QSettings::NoError) return true;
    write(before);
    return false;
  }
};

inline bool writeFile(QString path,const QStringList &selection) {
  auto bytes=QJsonDocument(snapshot(selection)).toJson();
  Plan check;
  if (!check.read(bytes)) return false;
  QSaveFile file(path);
  return file.open(QIODevice::WriteOnly) &&
         file.setPermissions(QFile::ReadOwner|QFile::WriteOwner) &&
         file.write(bytes)==bytes.size() && file.commit();
}
inline void exportFile(QWidget *parent) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Export preferences"));
  auto *layout=new QVBoxLayout(&dialog);
  QList<QCheckBox*> checks;
  for (auto group : groups) {
    auto *check=new QCheckBox(title(group));
    check->setChecked(true);
    layout->addWidget(check);
    checks<<check;
  }
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  if (dialog.exec()!=QDialog::Accepted) return;
  QStringList selected;
  for (int i=0;i<checks.size();++i) if (checks[i]->isChecked()) selected<<groups[i];
  if (selected.isEmpty()) {
    QMessageBox::warning(parent,dialog.windowTitle(),FscText::tr("Select at least one category."));
    return;
  }
  auto path=QFileDialog::getSaveFileName(parent,dialog.windowTitle(),"FreeSCP.json","JSON (*.json)");
  if (!path.isEmpty() && !writeFile(path,selected))
    QMessageBox::warning(parent,dialog.windowTitle(),FscText::tr("Could not export these preferences."));
}
inline bool preview(QWidget *parent,const Plan &plan) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Import preferences"));
  dialog.resize(640,460);
  auto *layout=new QVBoxLayout(&dialog);
  layout->addWidget(new QLabel(FscText::tr("Review changes. Restart FreeSCP after import.")));
  auto *details=new QPlainTextEdit;
  details->setReadOnly(true);
  details->setPlainText((plan.warnings+plan.preview).join("\n"));
  layout->addWidget(details);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  buttons->button(QDialogButtonBox::Ok)->setText(FscText::tr("Import"));
  buttons->button(QDialogButtonBox::Cancel)->setDefault(true);
  layout->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  return dialog.exec()==QDialog::Accepted;
}
inline void importFile(QWidget *parent) {
  auto title=FscText::tr("Import preferences");
  auto path=QFileDialog::getOpenFileName(parent,title,{},"JSON (*.json)");
  if (path.isEmpty()) return;
  QFile file(path);
  Plan plan;
  if (!QFileInfo(file).isFile() || !file.open(QIODevice::ReadOnly) ||
      !plan.read(file.read(1024*1024+1)) || file.error()!=QFile::NoError) {
    QMessageBox::warning(parent,title,FscText::tr("Invalid or incompatible preferences file."));
    return;
  }
  if (!preview(parent,plan)) return;
  if (plan.apply())
    QMessageBox::information(parent,title,FscText::tr("Imported. Restart FreeSCP to load the new preferences."));
  else QMessageBox::warning(parent,title,FscText::tr("Could not save preferences."));
}
}
