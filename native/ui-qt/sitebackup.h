#pragma once
#include "sitearchive.h"
#include "siteexchange.h"
#include "folderdefaults.h"
#include "smartfolders.h"
#include "secrets.h"
#include "keychain.h"
#include <QFileDialog>
#include <QPlainTextEdit>

namespace siteBackup {
inline const QStringList passwords={"pass","proxyPass","tunnelPass"};
struct Selection {
  QStringList sites;
  bool folders=true,notes=true,templates=true,smart=true,credentials=false;
};

inline QJsonObject fields(const QVariantMap &source)
{
  QJsonObject out;
  for (const auto &key:siteFields::keys())
    if (source.contains(key)) out[key]=QJsonValue::fromVariant(source.value(key));
  return out;
}

inline QJsonObject collect(QWidget *parent,const Selection &selection)
{
  if (selection.credentials) {
    QString error;
    if ((secrets::keychainEnabled() && !keychain::authorize(&error)) ||
        !secrets::unlock(parent) || !secrets::unlocked()) return {};
  }
  QSettings s;
  auto doc=siteExchange::collect(selection.sites,{});
  QJsonObject extra,templates,rules,defaults;
  for (const auto &name:selection.sites) {
    const auto base="sites/"+name+"/";
    QJsonObject row;
    if (selection.notes) row["note"]=s.value(base+"note").toString();
    row["favorite"]=s.value(base+"favorite").toBool();
    const auto id=s.value(base+"siteId").toString();
    if (!QUuid(id).isNull()) row["preset"]=s.value(siteFields::transferKey(id)).toString();
    if (selection.credentials) for (const auto &key:passwords) {
      const auto stored=s.value(base+key).toString();
      if (stored.isEmpty()) continue;
      // A plaintext-only installation has no protected store to unlock.
      if (!secrets::masterEnabled() && !secrets::keychainEnabled()) return {};
      bool ok=false;
      const auto plain=secrets::fromStored(name,key,stored,parent,&ok);
      if (!ok || plain.isEmpty() || !secrets::unlocked()) return {};
      row[key]=plain;
    }
    extra[name]=row;
  }
  if (selection.folders) {
    auto folders=doc["folders"].toObject();
    const auto styles=folderStyle::read();
    for (const auto &path:s.value("siteFolders").toStringList()+styles.keys()) {
      const auto style=styles.value(path).toMap();
      QJsonObject entry;
      for (QString k:{"color","symbol"}) if (style.contains(k)) entry[k]=style[k].toString();
      folders[path]=entry;
      const auto local=style.value("defaults").toMap();
      auto values=fields(local);
      if (local.contains("template")) values["template"]=local.value("template").toString();
      if (!values.isEmpty()) defaults[path]=values;
    }
    doc["folders"]=folders;
  }
  if (selection.templates) {
    const auto items=siteTemplates::load();
    for (auto it=items.begin();it!=items.end();++it)
      templates[it.key()]=QJsonObject{{"name",it->name},{"fields",fields(it->fields)}};
  }
  if (selection.smart) {
    const auto items=smartFolders::rules();
    for (auto it=items.begin();it!=items.end();++it)
      rules[it.key()]=QJsonObject{{"name",it->name},{"tag",it->tag},{"host",it->host},
                                  {"protocol",it->protocol},{"any",it->any}};
  }
  if (s.status()!=QSettings::NoError || (!siteExchange::valid(doc) &&
      (!selection.sites.isEmpty() || !doc["folders"].toObject().isEmpty() ||
       (templates.isEmpty() && rules.isEmpty())))) return {};
  return {{"version",1},{"sites",doc},{"extra",extra},{"templates",templates},{"smart",rules},{"defaults",defaults}};
}

struct Plan {
  QStringList entries,conflicts,missing;
  QVariantMap changes,before;
  QMap<QString,QMap<QString,QString>> secrets;
  bool valid=false;
};
inline Plan prepare(const QJsonObject &archive)
{
  Plan p;
  QSettings s;
  s.sync();
  if (archive["version"].toInt()!=1 || s.status()!=QSettings::NoError || !s.isWritable()) return {};
  for (QString key:{"sites","extra","templates","smart","defaults"}) if (!archive[key].isObject()) return {};
  const auto doc=archive["sites"].toObject(),extra=archive["extra"].toObject();
  const auto folders=doc["folders"].toObject(),defaults=archive["defaults"].toObject();
  const auto profiles=doc["profiles"].toArray();
  if ((!folders.isEmpty() || !profiles.isEmpty()) && !siteExchange::valid(doc)) return {};
  const auto presets=loadTransferPresets();
  auto checkPreset=[&](const QString &id) {
    if (!id.isEmpty() && !presets.contains(id)) p.missing<<id;
  };
  auto decode=[&](const QJsonObject &obj) {
    QVariantMap values;
    for (const auto &key:siteFields::keys()) if (obj.contains(key)) {
      if (key=="tags") values[key]=obj[key].toVariant().toStringList();
      else values[key]=obj[key].toVariant();
    }
    checkPreset(values.value("preset").toString());
    return values;
  };
  QSet<QString> templateIds;
  for (QString group:{"siteTemplates","smartFolders"}) {
    const bool smart=group=="smartFolders";
    const auto items=archive[smart?"smart":"templates"].toObject();
    QSet<QString> used;
    s.beginGroup(group);
    for (const auto &id:s.childGroups()) {
      used.insert(s.value(id+"/name").toString().toCaseFolded());
      if (!smart) templateIds.insert(id);
    }
    s.endGroup();
    for (const auto &id:items.keys()) {
      if (QUuid(id).isNull() || id.contains('/') || id.contains('\\')) return {};
      const auto obj=items[id].toObject();
      const auto name=obj["name"].toString(),prefix=group+"/"+id+"/";
      if (name.trimmed().isEmpty() || !siteImport::safe(name)) return {};
      if (used.contains(name.toCaseFolded()) || s.contains(prefix+"name")) p.conflicts<<name;
      used.insert(name.toCaseFolded());
      p.entries<<group+" / "+name;
      p.changes[prefix+"name"]=name;
      if (smart) {
        for (QString key:{"tag","host","protocol","any"}) p.changes[prefix+key]=obj[key].toVariant();
      } else {
        templateIds.insert(id);
        const auto values=decode(obj["fields"].toObject());
        for (auto it=values.begin();it!=values.end();++it) p.changes[prefix+it.key()]=it.value();
      }
    }
  }
  auto paths=s.value("siteFolders").toStringList();
  auto styles=folderStyle::read();
  for (const auto &path:folders.keys()) {
    p.entries<<FscText::tr("Folder")+" / "+path;
    auto style=folders[path].toObject().toVariantMap();
    if (defaults.contains(path)) {
      const auto obj=defaults[path].toObject();
      auto local=decode(obj);
      const auto id=obj["template"].toString();
      if (!id.isEmpty()) {
        local["template"]=id;
        if (!templateIds.contains(id)) p.missing<<id;
      }
      style["defaults"]=local;
    }
    if (styles.contains(path) && styles.value(path).toMap()!=style) p.conflicts<<path;
    if (!style.isEmpty()) styles[path]=style;
    if (!paths.contains(path)) paths.append(path);
  }
  if (!folders.isEmpty()) {
    p.changes["folderStyles"]=styles;
    p.changes["siteFolders"]=paths;
  }
  auto used=savedSiteNames();
  for (const auto &v:profiles) {
    auto obj=v.toObject();
    const auto name=obj.take("name").toString();
    if (!extra[name].isObject()) return {};
    const auto row=extra[name].toObject();
    if (used.contains(name,Qt::CaseInsensitive)) p.conflicts<<name;
    used.append(name);
    p.entries<<name;
    const auto prefix="sites/"+name+"/";
    const auto id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    p.changes[prefix+"siteId"]=id;
    for (const auto &k:obj.keys()) {
      if (k=="tags") p.changes[prefix+k]=obj[k].toVariant().toStringList();
      else p.changes[prefix+k]=obj[k].toVariant();
    }
    if (row["favorite"].toBool()) p.changes[prefix+"favorite"]=true;
    if (row.contains("note")) p.changes[prefix+"note"]=row["note"].toString();
    const auto preset=row["preset"].toString();
    if (!preset.isEmpty()) {
      checkPreset(preset);
      p.changes[siteFields::transferKey(id)]=preset;
    }
    for (const auto &key:passwords) if (row.contains(key)) {
      if (row[key].toString().isEmpty()) return {};
      p.secrets[name][key]=row[key].toString();
    }
  }
  for (const auto &key:p.changes.keys()) p.before[key]=s.value(key);
  p.valid=!p.entries.isEmpty() && p.conflicts.isEmpty() && p.missing.isEmpty();
  return p;
}

inline bool restore(QWidget *parent,Plan plan)
{
  if (!plan.valid) return false;
  QSettings s;
  auto unchanged=[&] {
    s.sync();
    if (!s.isWritable() || s.status()!=QSettings::NoError) return false;
    for (auto it=plan.before.begin();it!=plan.before.end();++it)
      if (s.value(it.key())!=it.value()) return false;
    return true;
  };
  if (!unchanged()) return false;
  if (!plan.secrets.isEmpty() && (!(secrets::masterEnabled() || secrets::keychainEnabled()) ||
      !secrets::unlock(parent) || !secrets::unlocked())) return false;
  QList<QPair<QString,QString>> created;
  auto rollback=[&] {
    for (const auto &item:created)
      if (!secrets::rollbackItem(item.first,item.second))
        QMessageBox::warning(parent,FscText::tr("Restore sites"),FscText::tr("Check the password store for an incomplete cleanup."));
    return false;
  };
  for (const auto &name:plan.secrets.keys()) {
    for (const auto &key:plan.secrets[name].keys()) {
      if (!secrets::canCreateItem(name,key)) return rollback();
      bool ok=false;
      const auto stored=secrets::toStored(name,key,plan.secrets[name][key],{},parent,&ok);
      if (!ok || !secrets::isProtected(stored)) return rollback();
      if (secrets::isInKeychain(stored)) created.append({name,key});
      const auto field="sites/"+name+"/"+key;
      plan.before[field]=QVariant();
      plan.changes[field]=stored;
    }
  }
  if (!unchanged()) return rollback();
  for (auto it=plan.changes.begin();it!=plan.changes.end();++it) s.setValue(it.key(),it.value());
  s.sync();
  if (s.status()==QSettings::NoError) return true;
  for (auto it=plan.before.begin();it!=plan.before.end();++it) {
    if (it.value().isValid()) s.setValue(it.key(),it.value());
    else s.remove(it.key());
  }
  s.sync();
  return rollback();
}

inline bool preview(QWidget *parent,const QJsonObject &archive)
{
  const auto plan=prepare(archive);
  if (plan.entries.isEmpty()) {
    QMessageBox::warning(parent,FscText::tr("Restore sites"),FscText::tr("Invalid backup or settings unavailable."));
    return false;
  }
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Restore sites"));
  QVBoxLayout layout(&dlg);
  QPlainTextEdit summary;
  summary.setReadOnly(true);
  summary.setPlainText(FscText::tr("Conflicts: %1\nMissing references: %2\nSites with saved passwords: %3\n\n%4")
    .arg(plan.conflicts.join(", "),plan.missing.join(", ")).arg(plan.secrets.size()).arg(plan.entries.join("\n")));
  layout.addWidget(&summary);
  QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  buttons.button(QDialogButtonBox::Ok)->setEnabled(plan.valid);
  layout.addWidget(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  dlg.resize(580,430);
  if (!dlg.exec()) return false;
  if (restore(parent,plan)) return true;
  QMessageBox::warning(parent,dlg.windowTitle(),FscText::tr("Restore failed. Check the protected password store and settings."));
  return false;
}

inline void backup(QWidget *parent,const QStringList &selected)
{
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Encrypted site backup"));
  QFormLayout layout(&dlg);
  QListWidget list;
  for (const auto &name:savedSiteNames()) {
    auto *item=new QListWidgetItem(name,&list);
    item->setCheckState(selected.isEmpty() || selected.contains(name)?Qt::Checked:Qt::Unchecked);
  }
  layout.addRow(&list);
  QCheckBox folders(FscText::tr("All folders and defaults")),smart(FscText::tr("Smart folders")),
    templates(FscText::tr("Connection templates")),notes(FscText::tr("Notes")),
    credentials(FscText::tr("Unlock and include saved passwords"));
  for (auto *box:{&folders,&smart,&templates,&notes,&credentials}) {
    box->setChecked(box!=&credentials);
    layout.addRow(box);
  }
  layout.addRow(new QLabel(FscText::tr("Private keys, commands and trust decisions are excluded.")));
  QLineEdit password,again;
  password.setEchoMode(QLineEdit::Password);
  again.setEchoMode(QLineEdit::Password);
  layout.addRow(FscText::tr("Backup password (12+ characters)"),&password);
  layout.addRow(FscText::tr("Repeat password"),&again);
  QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout.addRow(&buttons);
  auto update=[&] {
    buttons.button(QDialogButtonBox::Ok)->setEnabled(password.text().size()>=12 && password.text()==again.text());
  };
  for (auto *edit:{&password,&again}) QObject::connect(edit,&QLineEdit::textChanged,&dlg,update);
  update();
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  if (!dlg.exec()) return;
  Selection selection;
  for (int i=0;i<list.count();++i)
    if (list.item(i)->checkState()==Qt::Checked) selection.sites<<list.item(i)->text();
  selection.folders=folders.isChecked();
  selection.smart=smart.isChecked();
  selection.templates=templates.isChecked();
  selection.notes=notes.isChecked();
  selection.credentials=credentials.isChecked();
  const auto file=QFileDialog::getSaveFileName(parent,dlg.windowTitle(),"FreeSCP.fscbackup","*.fscbackup");
  if (file.isEmpty()) return;
  const auto sealed=siteArchive::seal(collect(parent,selection),password.text().toUtf8());
  if (sealed.isEmpty() || !siteExchange::write(file,sealed))
    QMessageBox::warning(parent,dlg.windowTitle(),FscText::tr("Backup failed. Check the selection, password store and destination."));
}

inline bool importBackup(QWidget *parent)
{
  const auto title=FscText::tr("Restore sites");
  const auto path=QFileDialog::getOpenFileName(parent,title,{},"*.fscbackup");
  if (path.isEmpty()) return false;
  QFile file(path);
  QByteArray data;
  if (QFileInfo(path).isFile() && file.open(QIODevice::ReadOnly)) data=file.read(siteArchive::limit+1);
  bool ok=false;
  const auto pass=QInputDialog::getText(parent,title,FscText::tr("Backup password"),QLineEdit::Password,{},&ok);
  if (!ok) return false;
  const auto doc=siteArchive::open(data,pass.toUtf8());
  if (file.error()!=QFile::NoError || doc.isEmpty()) {
    QMessageBox::warning(parent,title,FscText::tr("Wrong password or invalid backup."));
    return false;
  }
  return preview(parent,doc);
}
}
