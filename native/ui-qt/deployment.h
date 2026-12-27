#pragma once
#include "logindialog.h"
#include "production.h"
#include "transferdialog.h"
#include "queuestore.h"
#include "protectedpaths.h"
#include "translations.h"
#include <QComboBox>
#include <QLineEdit>
#include <QFormLayout>
#include <QLabel>
#include <QDialog>
#include <QPushButton>
#include <QMessageBox>

#include "deploychecks.h"

namespace deployment {
inline QStringList environments() {
  return {FscText::tr("Development"),FscText::tr("Staging"),FscText::tr("Production")};
}
inline QString fingerprint(const engine::ConnectOptions &o) {
  struct Endpoint {std::string host,user;int port;engine::Protocol protocol;bool tls,explicitTls;};
  return transfer::endpointId(Endpoint{o.host,o.user,o.port,o.protocol,o.tls,o.ftpExplicitTls});
}
struct Site {
  QString name,id,endpoint,address;
};
inline QList<Site> sites() {
  QList<Site> all;
  for (auto name:savedSiteNames()) {
    engine::ConnectOptions o;
    if (!siteMetadata(name,o) || o.host.empty() || QUuid(QString::fromStdString(o.siteId)).isNull()) continue;
    all.append({name,QString::fromStdString(o.siteId),fingerprint(o),
      protocolName(o.protocol)+" · "+QString::fromStdString(o.user)+"@"+QString::fromStdString(o.host)+":"+QString::number(o.port)});
  }
  return all;
}
struct Profile {
  QString id,name,root,site,endpoint,path,preset,exclude;
  int environment=0;
  int backup=0;
  Checks checks;
  bool backupEnabled() const {return backup==1 || protectedTarget();}
  bool protectedTarget() const {return environment==2 || production::marked(site);}
  Site resolve() const {
    Site found;
    for (auto s:sites()) if (s.id==site) {
      if (s.endpoint!=endpoint || !found.id.isEmpty()) return {};
      found=s;
    }
    return found;
  }
  bool valid() const {
    return checks.valid() && (backup==0 || backup==1) && !name.trimmed().isEmpty() && QFileInfo(root).isDir() && QFileInfo(root).canonicalFilePath()==root &&
      protectedPaths::absolute(path) && environment>=0 && environment<=2 && !resolve().id.isEmpty() &&
      (preset.isEmpty() || loadTransferPresets().contains(preset));
  }
  QString label() const {return name+" · "+environments().value(environment)+" · "+path;}
  QString summary() const {
    auto ref=resolve();
    return label()+"\n"+(ref.id.isEmpty()?FscText::tr("Connection missing or changed"):ref.address)+"\n"+root+" → "+path+
        (protectedTarget()?"\n"+FscText::tr("Production"):QString());
  }
  bool matches(QString activeSite,QString activeEndpoint,int session) const {
    return session>0 && valid() && activeSite==site && endpoint==activeEndpoint &&
      (!protectedTarget() || (production::marked(site) && production::permitted(site,session)));
  }
};
inline QList<Profile> read() {
  QList<Profile> result;
  const auto all=QSettings().value("deployment/profiles").toMap();
  for (auto it=all.begin();it!=all.end();++it) {
    auto m=it.value().toMap();
    if (QUuid(it.key()).isNull()) continue;
    result.append({it.key(),m["name"].toString(),m["root"].toString(),m["site"].toString(),
      m["endpoint"].toString(),m["path"].toString(),m["preset"].toString(),m["exclude"].toString(),m.value("environment",-1).toInt(),m.value("backup",0).toInt(),
      {m["required"].toString(),m["url"].toString(),m.value("status",200).toInt(),m.value("seconds",5).toInt()}});
  }
  return result;
}
inline bool store(Profile &p,bool remove=false) {
  QSettings db;
  auto all=db.value("deployment/profiles").toMap();
  if (!p.id.isEmpty() && !all.contains(p.id)) return false;
  if (remove) {
    if (p.id.isEmpty()) return false;
    all.remove(p.id);
  } else {
    if (!p.valid()) return false;
    if (p.environment==2 && !production::marked(p.site) && !production::set(p.site,true)) return false;
    if (p.id.isEmpty()) p.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    all[p.id]=QVariantMap{{"name",p.name},{"root",p.root},{"site",p.site},{"endpoint",p.endpoint},
        {"path",p.path},{"preset",p.preset},{"exclude",p.exclude},{"environment",p.environment},{"backup",p.backup},
        {"required",p.checks.files},{"url",p.checks.url},{"status",p.checks.status},{"seconds",p.checks.seconds}};
  }
  db.setValue("deployment/profiles",all);
  db.sync();
  return db.status()==QSettings::NoError;
}
class Editor final:public QDialog {
  QList<Site> available=sites();
  QList<Profile> profiles;
  QString initialRoot,initialSite,initialPath;
  QComboBox *saved=new QComboBox,*env=new QComboBox,*connection=new QComboBox,*preset=new QComboBox;
  QLineEdit *name=new QLineEdit,*root=new QLineEdit,*path=new QLineEdit,*exclude=new QLineEdit;
  QLabel *target=new QLabel;
  QPushButton *open=new QPushButton(FscText::tr("Open folders")),*copy=new QPushButton(FscText::tr("Duplicate")),
              *remove=new QPushButton(FscText::tr("Remove")),*save=new QPushButton(FscText::tr("Save"));
  QComboBox *backup=new QComboBox;
  Checks checks;
  Profile form() const {
    auto site=available.value(connection->currentIndex()-1);
    return {saved->currentData().toString(),name->text().trimmed(),root->text(),site.id,site.endpoint,
            path->text(),preset->currentData().toString(),exclude->text(),env->currentIndex(),backup->currentIndex(),checks};
  }
  void updateTarget() {
    const auto p=form();
    target->setText(p.summary());
    const bool existing=!p.id.isEmpty();
    const auto original=profiles.value(saved->currentIndex()-1);
    open->setEnabled(existing && p.valid() && preset->currentIndex()>=0 && p.site==original.site && p.endpoint==original.endpoint &&
      p.path==original.path && p.root==original.root && p.name==original.name && p.exclude==original.exclude &&
      p.preset==original.preset && p.environment==original.environment && p.backup==original.backup && p.checks==original.checks);
    preview->setEnabled(open->isEnabled());
    remove->setEnabled(existing);
    copy->setEnabled(existing);
    save->setEnabled(p.valid() && preset->currentIndex()>=0);
  }
  void select(int index) {
    auto p=profiles.value(index-1);
    if (!index) {p.root=initialRoot;p.site=initialSite;p.path=initialPath;}
    name->setText(p.name);
    root->setText(p.root);
    env->setCurrentIndex(p.environment);
    checks=p.checks;
    backup->setCurrentIndex(p.backup);
    connection->setCurrentIndex(0);
    for (int i=0;i<available.size();++i)
      if (available[i].id==p.site && (!index || p.endpoint==available[i].endpoint)) connection->setCurrentIndex(i+1);
    path->setText(p.path);
    exclude->setText(p.exclude);
    preset->setCurrentIndex(p.preset.isEmpty()?0:preset->findData(p.preset));
    updateTarget();
  }
  void reload(QString id={}) {
    profiles=read();
    QSignalBlocker guard(saved);
    saved->clear();
    saved->addItem(FscText::tr("New profile"));
    for (auto &p:profiles) saved->addItem(p.label(),p.id);
    saved->setCurrentIndex(qMax(0,saved->findData(id)));
    select(saved->currentIndex());
  }
public:
  Profile chosen;
  bool review=false;
  QPushButton *preview=new QPushButton(FscText::tr("Preview"));
  Editor(QWidget *parent,QString project,QString site,QString destination):QDialog(parent),
      initialRoot(QFileInfo(project).canonicalFilePath()),initialSite(site),initialPath(destination) {
    setWindowTitle(FscText::tr("Deployment profiles"));
    resize(620,440);
    auto *layout=new QVBoxLayout(this);
    layout->addWidget(saved);
    env->addItems(environments());
    connection->addItem(FscText::tr("Select connection"));
    for (const auto &s:available) connection->addItem(s.name+" · "+s.address,s.id);
    preset->addItem(FscText::tr("Default transfer settings"));
    const auto templates=loadTransferPresets();
    for (auto i=templates.begin();i!=templates.end();++i) preset->addItem(i->name,i.key());
    auto *formLayout=new QFormLayout;
    formLayout->addRow(FscText::tr("Name"),name);
    formLayout->addRow(FscText::tr("Project root"),root);
    formLayout->addRow(FscText::tr("Environment"),env);
    formLayout->addRow(FscText::tr("Connection"),connection);
    formLayout->addRow(FscText::tr("Target path"),path);
    formLayout->addRow(FscText::tr("Transfer preset"),preset);
    formLayout->addRow(FscText::tr("Exclude patterns (;)"),exclude);
    backup->addItems({FscText::tr("Production only"),FscText::tr("Always")});
    formLayout->addRow(FscText::tr("Local backup"),backup);
    auto *configure=new QPushButton(FscText::tr("Deployment checks"));
    formLayout->addRow(configure);
    connect(configure,&QPushButton::clicked,this,[this]{if (checks.edit(this)) updateTarget();});
    layout->addLayout(formLayout);
    target->setWordWrap(true);
    target->setTextFormat(Qt::PlainText);
    layout->addWidget(target,1);
    auto *actions=new QHBoxLayout;
    layout->addLayout(actions);
    for (auto *b:{save,copy,remove,open,preview}) {actions->addWidget(b);b->setAutoDefault(false);}
    connect(saved,&QComboBox::currentIndexChanged,this,&Editor::select);
    for (auto *field:{name,root,path,exclude}) connect(field,&QLineEdit::textChanged,this,[this]{updateTarget();});
    for (auto *field:{env,connection,preset,backup}) connect(field,&QComboBox::currentIndexChanged,this,[this]{updateTarget();});
    connect(save,&QPushButton::clicked,this,[this]{
      auto p=form();
      if (p.environment==2 && !production::marked(p.site) && QMessageBox::question(this,windowTitle(),
          FscText::tr("Enable production protection for this saved connection? It stays enabled if the profile changes or is removed."),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
      if (store(p)) reload(p.id);
      else target->setText(FscText::tr("Cannot save this profile."));
    });
    connect(copy,&QPushButton::clicked,this,[this]{
      QSignalBlocker guard(saved);
      saved->setCurrentIndex(0);
      updateTarget();
      name->setFocus();
    });
    connect(remove,&QPushButton::clicked,this,[this]{
      auto p=form();
      if (QMessageBox::question(this,windowTitle(),FscText::tr("Remove this profile only? Files and connections will be kept."),
           QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes && store(p,true)) reload();
    });
    connect(preview,&QPushButton::clicked,this,[this]{review=true;open->click();});
    connect(open,&QPushButton::clicked,this,[this]{
      updateTarget();
      if (open->isEnabled()) {chosen=form();accept();}
    });
    reload();
  }
};
}
