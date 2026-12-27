#pragma once
#include "siteimport.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

namespace siteExchange {
constexpr int limit=8*1024*1024;
inline const QStringList strings={"host","user","folder","localDir","remoteDir","s3Region","tabColor","symbol",
                                  "proxyHost","proxyUser","proxyExceptions","tunnelHost","tunnelUser"};
inline const QStringList flags={"tls","ftpExplicitTls","ftpPassive","s3Virtual","utf8Names","serverCrLf",
                                "adjustDst","detectServerOffset","proxyLocalhost","tunnel"};
inline const QMap<QString,QPair<int,int>> numbers={
  {"protocol",{0,4}},{"port",{1,65535}},{"timeout",{5,6000}},{"serverOffsetMinutes",{-1440,1440}},
  {"pingType",{0,2}},{"ftpPingType",{0,2}},{"pingInterval",{1,3600}},{"ftpPingInterval",{1,3600}},
  {"proxyMethod",{0,4}},{"proxyPort",{0,65535}},{"tunnelPort",{0,65535}}
};

inline QJsonObject collect(QStringList names,const QString &root)
{
  QSettings s;
  QJsonArray profiles;
  QJsonObject folders;
  const auto styles=s.value("folderStyles").toMap();
  auto addPath=[&](QString path) {
    while (!path.isEmpty() && !folders.contains(path)) {
      const auto style=styles.value(path).toMap();
      QJsonObject entry;
      for (QString k:{"color","symbol"}) if (style.contains(k)) entry[k]=style[k].toString();
      folders[path]=entry;
      path=path.section('/',0,-2);
    }
  };
  if (!root.isEmpty()) {
    auto inside=[&](const QString &p){return p==root || p.startsWith(root+"/");};
    addPath(root);
    for (const auto &p:s.value("siteFolders").toStringList()) if (inside(p)) addPath(p);
    for (const auto &name:savedSiteNames())
      if (inside(s.value("sites/"+name+"/folder").toString())) names.append(name);
  }
  names.removeDuplicates();
  for (const auto &name:names) {
    s.beginGroup("sites/"+name);
    if (s.contains("sshJumpRoute")) {s.endGroup();continue;}
    QJsonObject obj{{"name",name},{"protocol",0},{"port",22}};
    for (const auto &k:strings) if (s.contains(k)) obj[k]=s.value(k).toString();
    for (const auto &k:flags) if (s.contains(k)) obj[k]=s.value(k).toBool();
    for (const auto &k:numbers.keys()) if (s.contains(k)) obj[k]=s.value(k).toInt();
    // Never export local command proxies or the associated program.
    if (obj.value("proxyMethod").toInt()==5) obj.remove("proxyMethod");
    obj["tags"]=QJsonArray::fromStringList(s.value("tags").toStringList());
    addPath(s.value("folder").toString());
    profiles.append(obj);
    s.endGroup();
  }
  return {{"format","FreeSCP-sites"},{"version",1},{"folders",folders},{"profiles",profiles}};
}

inline bool valid(const QJsonObject &doc)
{
  if (doc.size()!=4 || doc["format"]!="FreeSCP-sites" || doc["version"].toInt()!=1 ||
      !doc["profiles"].isArray() || !doc["folders"].isObject()) return false;
  const auto folders=doc["folders"].toObject();
  const auto profiles=doc["profiles"].toArray();
  if ((profiles.isEmpty() && folders.isEmpty()) || profiles.size()>2000 || folders.size()>4000) return false;
  for (auto it=folders.begin();it!=folders.end();++it) {
    const auto parts=it.key().split('/');
    if (!it.value().isObject() || parts.size()>40) return false;
    for (const auto &part:parts) if (!siteImport::leaf(part)) return false;
    const auto style=it.value().toObject();
    for (const auto &k:style.keys())
      if ((k!="color" && k!="symbol") || !style[k].isString() || !siteImport::safe(style[k].toString())) return false;
  }
  for (const auto &v:profiles) {
    const auto o=v.toObject();
    const auto host=o["host"].toString();
    const auto folder=o["folder"].toString();
    if (!siteImport::leaf(o["name"].toString()) || !siteImport::leaf(host) || host.contains('@') ||
        host.contains(' ') || !o.contains("protocol") || !o.contains("port") ||
        (!folder.isEmpty() && !folders.contains(folder))) return false;
    for (const auto &k:o.keys()) {
      if (k=="tags") {
        if (!o[k].isArray()) return false;
        for (const auto &tag:o[k].toArray()) if (!tag.isString() || !siteImport::safe(tag.toString())) return false;
      } else if (k=="name" || strings.contains(k)) {
        if (!o[k].isString() || !siteImport::safe(o[k].toString())) return false;
      } else if (flags.contains(k)) {
        if (!o[k].isBool()) return false;
      } else if (numbers.contains(k)) {
        const auto range=numbers.value(k);
        const int n=o[k].toInt(range.first-1);
        if (n<range.first || n>range.second) return false;
      } else return false;
    }
  }
  return true;
}

inline bool preview(QWidget *parent,QJsonObject doc,bool importing)
{
  if (!valid(doc)) return false;
  const auto existing=savedSiteNames();
  const auto folders=doc["folders"].toObject();
  const auto profiles=doc["profiles"].toArray();
  QDialog dlg(parent);
  dlg.setWindowTitle(importing?FscText::tr("Import FreeSCP sites"):FscText::tr("Export FreeSCP sites"));
  auto *layout=new QVBoxLayout(&dlg);
  auto *warning=new QLabel(FscText::tr("Host and user names are readable. Credentials, keys, commands, notes and trust decisions are excluded. Existing folder styles are kept."));
  warning->setWordWrap(true);
  layout->addWidget(warning);
  auto *table=new QTableWidget(profiles.size()+folders.size(),4);
  table->setHorizontalHeaderLabels({FscText::tr("Name"),FscText::tr("Folder"),FscText::tr("Host"),FscText::tr("User")});
  layout->addWidget(table);
  int row=0;
  auto add=[&](const QStringList &fields,bool editable) {
    int col=0;
    for (const auto &value:fields) {
      auto *item=new QTableWidgetItem(value);
      if (!editable || col!=0) item->setFlags(item->flags() & ~Qt::ItemIsEditable);
      table->setItem(row,col++,item);
    }
    ++row;
  };
  for (const auto &v:profiles) {
    const auto o=v.toObject();
    add({o["name"].toString(),o["folder"].toString(),o["host"].toString(),o["user"].toString()},importing);
  }
  for (const auto &path:folders.keys()) add({{},path,{},{}},false);
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  auto *status=new QLabel;
  layout->addWidget(status);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto check=[&] {
    QSignalBlocker block(table);
    QSet<QString> used;
    if (importing) for (const auto &name:existing) used.insert(name.toCaseFolded());
    bool ok=true;
    for (int i=0;i<profiles.size();++i) {
      auto *item=table->item(i,0);
      const auto name=item->text();
      const bool conflict=!siteImport::leaf(name) || name.trimmed()!=name || used.contains(name.toCaseFolded());
      item->setBackground(conflict?QBrush(Qt::red):QBrush());
      if (conflict) ok=false;
      used.insert(name.toCaseFolded());
    }
    status->setText(ok?QString():FscText::tr("Rename highlighted sites before importing."));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
  };
  QObject::connect(table,&QTableWidget::itemChanged,&dlg,check);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  check();
  dlg.resize(760,440);
  if (!dlg.exec()) return false;
  if (!importing) return true;
  QSettings s;
  s.sync();
  if (s.status()!=QSettings::NoError || savedSiteNames()!=existing) return false;
  auto paths=s.value("siteFolders").toStringList();
  auto styles=s.value("folderStyles").toMap();
  for (const auto &path:folders.keys()) {
    if (!paths.contains(path)) paths.append(path);
    if (!styles.contains(path)) styles[path]=folders[path].toObject().toVariantMap();
  }
  s.setValue("folderStyles",styles);
  s.setValue("siteFolders",paths);
  for (int i=0;i<profiles.size();++i) {
    const auto prefix="sites/"+table->item(i,0)->text()+"/";
    auto obj=profiles[i].toObject();
    obj.remove("name");
    s.setValue(prefix+"siteId",QUuid::createUuid().toString(QUuid::WithoutBraces));
    for (const auto &k:obj.keys()) {
      if (k=="tags") s.setValue(prefix+k,obj[k].toVariant().toStringList());
      else s.setValue(prefix+k,obj[k].toVariant());
    }
  }
  s.sync();
  return s.status()==QSettings::NoError;
}
inline bool write(const QString &path,const QByteArray &bytes) {
  QSaveFile out(path);
  return out.open(QIODevice::WriteOnly) && out.setPermissions(QFile::ReadOwner|QFile::WriteOwner)
    && out.write(bytes)==bytes.size() && out.commit();
}
}
