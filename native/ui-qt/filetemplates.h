#pragma once
#include "editguard.h"
#include <QTemporaryFile>
#include <QFileDialog>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>

namespace fileTemplates {
struct Item {
  QString id,label,name;
  QByteArray hash;
};
inline QString folder() {
  return portable::state(QStandardPaths::AppLocalDataLocation)+"/file-templates";
}
inline QString path(const Item &item) {
  return QDir(folder()).filePath(item.id+".template");
}
inline bool valid(const Item &item) {
  return !QUuid(item.id).isNull() && item.id==QUuid(item.id).toString(QUuid::WithoutBraces) && !item.label.trimmed().isEmpty() &&
         !item.name.trimmed().isEmpty() && item.name!="." && item.name!=".." &&
         !item.name.contains('/') && !item.name.contains(QChar::Null);
}
inline Item header(QFile &file) {
  const auto json=QJsonDocument::fromJson(file.readLine(16384)).object();
  return {file.fileName().section('/',-1).section('.',0,0),json["title"].toString(),
          json["name"].toString(),json["sha256"].toString().toLatin1()};
}
inline QList<Item> items() {
  QList<Item> entries;
  for (auto &name:QDir(folder()).entryList({"*.template"},QDir::Files|QDir::NoSymLinks)) {
    QFile file(QDir(folder()).filePath(name));
    if (!file.open(QIODevice::ReadOnly)) continue;
    const auto item=header(file);
    if (valid(item)) entries.append(item);
  }
  std::sort(entries.begin(),entries.end(),[](const Item &a,const Item &b){
    return a.label.localeAwareCompare(b.label)<0;
  });
  return entries;
}
inline bool copy(QFile &source,QFileDevice &dest,const QByteArray &hash) {
  QCryptographicHash check(QCryptographicHash::Sha256);
  qint64 count=0;
  while (!source.atEnd()) {
    auto bytes=source.read(65536);
    if (bytes.isEmpty() || dest.write(bytes)!=bytes.size()) return false;
    check.addData(bytes);
    count+=bytes.size();
  }
  return count>0 && source.error()==QFile::NoError && check.result().toHex()==hash && dest.flush();
}
inline bool store(Item item,const QString &source) {
  if (item.id.isEmpty()) item.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (QFileInfo(folder()).isSymLink() || QFileInfo(source)==QFileInfo(path(item)) ||
      !valid(item) || !QFileInfo(source).isFile() || !writeGuard::allow(false,path(item).toStdString()) ||
      !QDir().mkpath(folder()) || !QFile::setPermissions(folder(),QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)) return false;
  QFile input(source);
  if (!input.open(QIODevice::ReadOnly)) return false;
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!hash.addData(&input) || !input.seek(0)) return false;
  item.hash=hash.result().toHex();
  auto meta=QJsonDocument(QJsonObject{{"title",item.label},{"name",item.name},
      {"sha256",QString::fromLatin1(item.hash)}}).toJson(QJsonDocument::Compact)+'\n';
  QSaveFile dest(path(item));
  return meta.size()<16383 && dest.open(QIODevice::WriteOnly) &&
      dest.setPermissions(QFile::ReadOwner|QFile::WriteOwner) && dest.write(meta)==meta.size() &&
      copy(input,dest,item.hash) && dest.commit();
}
inline bool create(const Item &item,const QString &target,bool remote,std::string &error) {
  if (!valid(item) || !writeGuard::allow(remote,target.toStdString(),&error)) return false;
  QFile source(path(item));
  if (QFileInfo(source).isSymLink() || !source.open(QIODevice::ReadOnly) || header(source).hash!=item.hash) return false;
  QTemporaryFile temp(QDir(remote?QDir::tempPath():QFileInfo(target).path()).filePath(".freescp-new-XXXXXX"));
  if (!temp.open() || !copy(source,temp,item.hash)) return false;
  temp.close();
  if (temp.error()!=QFile::NoError) return false;
  if (!remote) {
    if (engine::renameToNew(temp.fileName().toStdString(),target.toStdString())!=0) return false;
    temp.setAutoRemove(false);
    return true;
  }
  if (!engine::editorSftp()) return false;
  const int session=engine::activeSessionId();
  return editguard::upload(temp.fileName(),target,"missing",error,
      [session]{return session!=engine::activeSessionId();},
      [&](QString staged){return editguard::version(staged,true)==item.hash;});
}
inline bool remove(const Item &item) {
  return valid(item) && writeGuard::allow(false,path(item).toStdString()) && QFile::remove(path(item));
}
inline void menu(QMenu *parent,QWidget *window,std::function<void(Item)> use,std::function<bool()> available) {
  auto *sub=parent->addMenu(FscText::tr("New from template"));
  QObject::connect(sub,&QMenu::aboutToShow,sub,[=]{
    sub->clear();
    const bool supported=available();
    const auto list=items();
    auto manage=[window](Item item) {
      const auto source=QFileDialog::getOpenFileName(window,FscText::tr("Choose a local file"));
      if (source.isEmpty()) return;
      bool ok=false;
      item.label=QInputDialog::getText(window,FscText::tr("File template"),FscText::tr("Display name"),
          QLineEdit::Normal,item.label.isEmpty()?QFileInfo(source).completeBaseName():item.label,&ok).trimmed();
      if (!ok) return;
      item.name=QInputDialog::getText(window,FscText::tr("File template"),FscText::tr("Suggested file name"),
          QLineEdit::Normal,item.name.isEmpty()?QFileInfo(source).fileName():item.name,&ok);
      if (ok && !store(item,source)) appMessage(window,FscText::tr("File template"),FscText::tr("Cannot save template. Select a non-empty file and check both names."));
    };
    if (!supported) sub->addAction(FscText::tr("Available locally and over SFTP"))->setEnabled(false);
    for (const auto &item:list)
      sub->addAction(QString(item.label).replace("&","&&"),[=]{use(item);})->setEnabled(supported);
    sub->addSeparator();
    sub->addAction(FscText::tr("Add template…"),[=]{manage({});});
    if (list.isEmpty()) return;
    auto *replace=sub->addMenu(FscText::tr("Replace template…"));
    auto *erase=sub->addMenu(FscText::tr("Remove template…"));
    for (const auto &item:list) {
      const auto label=QString(item.label).replace("&","&&");
      replace->addAction(label,[=]{manage(item);});
      erase->addAction(label,[=]{
        if (QMessageBox::question(window,FscText::tr("File template"),
            FscText::tr("Remove template “%1”?").arg(item.label),QMessageBox::Yes|QMessageBox::Cancel,
            QMessageBox::Cancel)==QMessageBox::Yes && !remove(item))
          appMessage(window,FscText::tr("File template"),FscText::tr("The operation failed."));
      });
    }
  });
}
}
