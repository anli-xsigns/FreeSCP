#pragma once
#include "writeguard.h"
#include "transferspace.h"
#include "editguard.h"
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QInputDialog>
#include <QListWidget>
#include <QSettings>
#include <QSpinBox>
#include <QJsonDocument>
#include <QJsonArray>

namespace versions {
inline QString scope(bool remote) {
  if (!remote) return "versions/local/";
  engine::ConnectOptions o;
  if (!engine::connectedSession(engine::activeSession(),&o)) return {};
  QJsonArray fields{QString::fromStdString(o.host),o.port,QString::fromStdString(o.user),
                    int(o.protocol),o.tls,o.ftpExplicitTls};
  return "versions/"+QString::fromLatin1(editguard::digest(QJsonDocument(fields).toJson()))+"/";
}
inline bool safeDir(QString dir,bool remote) {
  if (!dir.startsWith('/') || QDir::cleanPath(dir)!=dir) return false;
  while (dir!="/") {
    std::string error;
    auto info=transfer::inspectPath(dir,remote,error);
    if (!error.empty() || info.link || !info.folder) return false;
    dir=QFileInfo(dir).path();
  }
  return true;
}
inline QStringList ids(QString key) {
  QSettings s;
  s.beginGroup(key+"records");
  auto keys=s.childKeys();
  keys.sort();
  return keys;
}
struct Record {
  QString target,copy,time;
  qint64 size=0;
  QByteArray hash;
  bool valid() const {
    return target.startsWith('/') && copy.startsWith('/') && hash.size()==64 &&
           QDir::cleanPath(target)==target && QDir::cleanPath(copy)==copy &&
           QFileInfo(copy).fileName().startsWith("freescp-version-") &&
           !QUuid(QFileInfo(copy).fileName().mid(16)).isNull();
  }
  static Record read(QString key,QString id) {
    auto data=QSettings().value(key+"records/"+id).toStringList();
    return {data.value(0),data.value(1),data.value(2),data.value(3).toLongLong(),data.value(4).toLatin1()};
  }
  bool persist(QString key) const {
    QSettings s;
    auto seq=s.value(key+"sequence",0).toLongLong()+1;
    s.setValue(key+"sequence",seq);
    const auto id=QString::number(seq).rightJustified(20,'0')+"-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
    s.setValue(key+"records/"+id,QStringList{target,copy,time,QString::number(size),QString::fromLatin1(hash)});
    s.sync();
    return s.status()==QSettings::NoError;
  }
};

inline bool copyOut(QString source,bool remote,QString local) {
  if (!remote) return QFile::copy(source,local);
  engine::TransferSettings settings;
  settings.mode=0;
  settings.resume=2;
  std::string error;
  return engine::downloadFromRemote(source.toStdString(),QFileInfo(local).path().toStdString(),&error,false,&settings)
         && QFileInfo(local).isFile() && !QFileInfo(local).isSymLink();
}
class Backup {
  QString key,dir;
  bool remote;
  QList<Record> captured;
public:
  explicit Backup(bool server) : key(scope(server)), remote(server) {
    if (!key.isEmpty()) dir=QSettings().value(key+"directory").toString();
  }
  bool enabled() const {return !dir.isEmpty();}
  QString directory() const {return dir;}
  bool take(QString path,QByteArray expected={},const transfer::Metadata *approved=nullptr) {
    if (key.isEmpty()) return false;
    if (!enabled()) return true;
    path=QDir::cleanPath(path);
    std::string error;
    auto meta=transfer::inspectPath(path,remote,error);
    if (!error.empty() || meta.link || meta.folder || (approved && !meta.sameAs(*approved))) return false;
    if (!meta.exists) return expected.isEmpty() || expected=="missing";
    if (!remote && !QFileInfo(path).isFile()) return false;
    if (!safeDir(dir,remote) || !safeDir(QFileInfo(path).path(),remote)) return false;
    if (QFileInfo(path).fileName().startsWith("freescp-version-")) {
      for (const auto &id : ids(key)) if (Record::read(key,id).copy==path) return false;
    }
    const auto name="freescp-version-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
    Record r{path,QDir(dir).filePath(name),QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs),
             meta.size,editguard::version(path,remote)};
    if (!r.valid() || (!expected.isEmpty() && r.hash!=expected) ||
        editguard::version(r.copy,remote)!="missing") return false;
    if (!remote) {
      if (!writeGuard::allow(false,r.copy.toStdString())) return false;
      QFile in(path),out(r.copy);
      if (!in.open(QIODevice::ReadOnly) || !out.open(QIODevice::NewOnly|QIODevice::WriteOnly)) return false;
      auto cleanup=qScopeGuard([&]{out.remove();});
      if (!out.setPermissions(QFile::ReadOwner|QFile::WriteOwner)) return false;
      while (!in.atEnd()) {
        auto bytes=in.read(256*1024);
        if (bytes.isEmpty() || out.write(bytes)!=bytes.size()) return false;
      }
      if (!out.flush()) return false;
      out.close();
      cleanup.dismiss();
    } else {
      QTemporaryDir temp;
      const auto file=temp.filePath(QFileInfo(path).fileName());
      if (!temp.isValid() || !copyOut(path,true,file) || editguard::version(file,false)!=r.hash) return false;
      engine::TransferSettings settings;
      settings.mode=0;
      settings.resume=2;
      settings.setRights=true;
      settings.rightsOctal="600";
      settings.targetName=name.toStdString();
      if (!engine::uploadToRemote(file.toStdString(),dir.toStdString(),&error,false,&settings)) return false;
    }
    if (editguard::version(r.copy,remote)!=r.hash || editguard::version(path,remote)!=r.hash ||
        !r.persist(key)) return false;
    captured<<r;
    return true;
  }
  bool capture(const QMap<QString,transfer::Metadata> &targets,const QString &destination,
               const QString &source,bool fromServer,bool folder,qint64 writing,QString &problem,QByteArray expected={}) {
    if (!enabled()) return true;
    if (folder && (destination==dir || dir.startsWith(destination+"/") ||
        (remote==fromServer && (source==dir || dir.startsWith(source+"/"))))) return false;
    transferSpace::Need need;
    for (const auto &meta:targets) if (meta.exists) {
      need.add(meta.size);
      if (remote) need.temporary=qMax(need.temporary,meta.size);
    }
    if (need.bytes || !need.complete) {
      const auto parent=QFileInfo(destination).path();
      if (remote || QStorageInfo(dir).device()==QStorageInfo(parent).device()) need.add(writing);
      const auto space=transferSpace::check(need,dir,remote?engine::activeSessionId():0);
      if (space.shortfall()) {problem=space.text();return false;}
      if (need.temporary) {
        const auto local=transferSpace::check({need.temporary},QDir::tempPath(),0);
        if (local.shortfall()) {problem=local.text();return false;}
      }
    }
    for (auto it=targets.cbegin();it!=targets.cend();++it) {
      problem=it.key();
      if (!take(it.key(),expected,&it.value())) return false;
    }
    // A later sibling can take time to save. Revalidate the whole set.
    for (const auto &r:captured) {
      problem=r.target;
      if (editguard::version(r.target,remote)!=r.hash) return false;
    }
    return true;
  }
  void finish() {
    if (captured.isEmpty() || key!=scope(remote)) return;
    QSettings settings;
    const int keep=qBound(1,settings.value(key+"keep",5).toInt(),1000);
    for (const auto &item : std::as_const(captured)) {
      if (editguard::version(item.target,remote).size()!=64) continue;
      auto list=ids(key);
      int count=0;
      while (!list.isEmpty()) {
        auto id=list.takeLast();
        auto r=Record::read(key,id);
        if (!r.valid() || r.target!=item.target || !safeDir(QFileInfo(r.copy).path(),remote) ||
            editguard::version(r.copy,remote)!=r.hash || ++count<=keep) continue;
        std::string error;
        if (!writeGuard::allow(remote,r.copy.toStdString())) continue;
        if (remote ? engine::remoteDelete(r.copy.toStdString(),&error,true) : QFile::remove(r.copy))
          settings.remove(key+"records/"+id);
      }
    }
    captured.clear();
  }
};

inline bool restore(QWidget *parent,bool remote,Record r,QString dest) {
  if (!writeGuard::allow(remote,dest.toStdString())) return false;
  if (!r.valid() || !safeDir(QFileInfo(r.copy).path(),remote) || !dest.startsWith('/') ||
      QDir::cleanPath(dest)!=dest || !safeDir(QFileInfo(dest).path(),remote)) return false;
  auto prior=editguard::version(dest,remote);
  if (prior.isEmpty() || dest==r.copy) return false;
  if (dest!=r.target && prior!="missing") return false;
  if (dest==r.target && QMessageBox::question(parent,FscText::tr("Restore version"),
       FscText::tr("Replace the current file with the selected version?")+"\n"+dest,
       QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return false;
  QTemporaryDir temp;
  auto source=temp.filePath(QFileInfo(r.copy).fileName());
  if (!temp.isValid() || !copyOut(r.copy,remote,source) || editguard::version(source,false)!=r.hash) return false;
  Backup backup(remote);
  if ((prior!="missing" && !backup.enabled()) || !backup.take(dest,prior)) return false;
  if (remote) {
    const auto upload=temp.filePath(QFileInfo(dest).fileName());
    std::string error;
    if (!QFile::rename(source,upload) || !editguard::upload(upload,dest,prior,error)) return false;
  } else {
    QFile input(source);
    QSaveFile output(dest);
    if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) return false;
    while (!input.atEnd()) {
      auto bytes=input.read(256*1024);
      if (bytes.isEmpty() || output.write(bytes)!=bytes.size()) return false;
    }
    if (editguard::version(dest,false)!=prior || !output.commit()) return false;
  }
  if (editguard::version(dest,remote)!=r.hash) return false;
  backup.finish();
  return true;
}
}

namespace versions {
inline void manage(QWidget *parent,bool remote) {
  const auto key=scope(remote);
  if (key.isEmpty()) return;
  QDialog dialog(parent);
  dialog.setWindowTitle(remote ? FscText::tr("Server file versions") : FscText::tr("Local file versions"));
  auto layout=new QVBoxLayout(&dialog);
  QSettings settings;
  auto check=new QCheckBox(FscText::tr("Back up files before replacing them on this side"));
  auto dir=new QLineEdit(settings.value(key+"directory").toString());
  dir->setPlaceholderText(FscText::tr("Existing absolute backup folder"));
  check->setChecked(!dir->text().isEmpty());
  auto keep=new QSpinBox;
  keep->setRange(1,1000);
  keep->setValue(settings.value(key+"keep",5).toInt());
  keep->setPrefix(FscText::tr("Versions per file  "));
  auto save=new QPushButton(FscText::tr("Save settings"));
  save->setObjectName("saveVersions");
  auto status=new QLabel;
  status->setWordWrap(true);
  status->setTextFormat(Qt::PlainText);
  auto list=new QListWidget;
  layout->addWidget(check);
  layout->addWidget(dir);
  layout->addWidget(keep);
  layout->addWidget(save);
  layout->addWidget(status);
  layout->addWidget(list);
  auto refresh=[&] {
    list->clear();
    for (auto id : ids(key)) {
      auto r=Record::read(key,id);
      if (!r.valid()) continue;
      auto *item=new QListWidgetItem(QString("%1 · %2 bytes · %3").arg(r.time).arg(r.size).arg(r.target));
      item->setData(Qt::UserRole,id);
      item->setToolTip(r.copy.toHtmlEscaped());
      list->insertItem(0,item);
    }
  };
  refresh();
  QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
    if (check->isChecked() && !safeDir(dir->text(),remote)) {
      status->setText(FscText::tr("Choose an existing absolute directory without symbolic links."));
      return;
    }
    settings.setValue(key+"directory",check->isChecked()?dir->text():QString());
    settings.setValue(key+"keep",keep->value());
    settings.sync();
    status->setText(settings.status()==QSettings::NoError ? FscText::tr("Saved") : FscText::tr("Cannot save settings."));
  });
  auto buttons=new QDialogButtonBox(QDialogButtonBox::Close);
  layout->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  for (bool original : {true,false}) {
    auto button=buttons->addButton(original ? FscText::tr("Restore…") : FscText::tr("Save separately…"),QDialogButtonBox::ActionRole);
    button->setAutoDefault(false);
    QObject::connect(button,&QPushButton::clicked,&dialog,[&,original] {
      if (!list->currentItem()) return;
      auto r=Record::read(key,list->currentItem()->data(Qt::UserRole).toString());
      QString dest=r.target;
      if (!original) {
        dest=QInputDialog::getText(&dialog,FscText::tr("Save separately"),FscText::tr("New absolute file path"),QLineEdit::Normal,r.target+".copy");
        if (dest.isEmpty() || dest==r.target) return;
      }
      status->setText(restore(&dialog,remote,r,dest) ? FscText::tr("Restored") :
          FscText::tr("Not restored. Check access, conflicts, backup settings and version contents."));
      refresh();
    });
  }
  dialog.resize(680,420);
  dialog.exec();
}
}
