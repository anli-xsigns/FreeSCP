#pragma once
#include "editordrafts.h"
#include "editorpreview.h"

namespace history {
inline QString folder(){return drafts::dir()+"/versions";}
inline bool enabled(){return QSettings().value("history/enabled",false).toBool();}
inline int limit(QString name,int fallback,int maximum){
  return qBound(1,QSettings().value("history/"+name,fallback).toInt(),maximum);
}
inline QFileInfoList files(QString prefix="*"){
  return QDir(folder()).entryInfoList({prefix+".version"},QDir::Files|QDir::NoSymLinks,QDir::Name|QDir::Reversed);
}
struct Target {
  QString path,profile,site,endpoint;
  QString prefix() const {
    auto data=QJsonDocument(QJsonArray{path,site,endpoint}).toJson(QJsonDocument::Compact);
    return QCryptographicHash::hash(data,QCryptographicHash::Sha256).toHex()+"-";
  }
  QFileInfoList list() const {return files(prefix()+"*");}
};
struct Version {
  QString path,profile,site,endpoint;
  QDateTime time;
  QByteArray data;
};
inline bool read(const Target &t,QFileInfo info,const drafts::Key &key,Version &v){
  if(engine::credentialsLocked || info.isSymLink() || !info.fileName().startsWith(t.prefix()) ||
     info.size()>70*1024*1024) return false;
  QFile in(info.filePath());
  if(!in.open(QIODevice::ReadOnly)) return false;
  QByteArray raw=drafts::crypt(false,key,info.fileName(),in.readAll());
  QDataStream stream(raw);
  stream.setVersion(QDataStream::Qt_6_0);
  stream>>v.path>>v.profile>>v.site>>v.endpoint>>v.time>>v.data;
  return stream.status()==QDataStream::Ok && stream.atEnd() && v.time.isValid() &&
         v.path==t.path && v.site==t.site && v.endpoint==t.endpoint;
}
inline bool trim(){
  auto cutoff=QDateTime::currentDateTimeUtc().addDays(-limit("days",30,3650));
  qint64 budget=limit("MiB",128,4096)*1024LL*1024;
  int maximum=limit("count",20,500);
  QHash<QString,int> counts;
  bool ok=true;
  auto entries=files();
  std::stable_sort(entries.begin(),entries.end(),[](const QFileInfo &a,const QFileInfo &b){
    return a.lastModified()>b.lastModified();
  });
  for(auto f:entries){
    if(f.lastModified()<cutoff || ++counts[f.fileName().left(64)]>maximum || f.size()>budget)
      ok=QFile::remove(f.filePath()) && ok;
    else budget-=f.size();
  }
  return ok;
}
inline bool record(const Target &t,const QByteArray &data){
  if(!enabled()) return true;
  drafts::Key key;
  if(!drafts::prepare() || !QDir().mkpath(folder()) || QFileInfo(folder()).isSymLink() ||
     !key.unlock(true,true)) return false;
  QLockFile lock(folder()+"/history.lock");
  if(!lock.tryLock(500) || !trim()) return false;
  const auto prev=t.list();
  auto now=QDateTime::currentDateTimeUtc();
  auto serial=now.toMSecsSinceEpoch();
  if(!prev.isEmpty()){
    Version v;
    if(read(t,prev.first(),key,v) && v.data==data) return true;
    serial=qMax(serial,prev.first().fileName().mid(65,13).toLongLong()+1);
  }
  const auto id=t.prefix()+QString::number(serial)+"-"+QUuid::createUuid().toString(QUuid::WithoutBraces)+".version";
  QByteArray raw;
  QDataStream stream(&raw,QIODevice::WriteOnly);
  stream.setVersion(QDataStream::Qt_6_0);
  stream<<t.path<<t.profile<<t.site<<t.endpoint<<now<<data;
  auto encrypted=drafts::crypt(true,key,id,raw);
  if(encrypted.isEmpty() || encrypted.size()>limit("MiB",128,4096)*1024LL*1024) return false;
  QSaveFile out(folder()+"/"+id);
  return out.open(QIODevice::WriteOnly) && out.setPermissions(QFile::ReadOwner|QFile::WriteOwner) &&
    out.write(encrypted)==encrypted.size() && out.commit() && trim() && QFile::exists(folder()+"/"+id);
}
inline bool erase(const Target &t,QString name){
  drafts::Key key;
  QLockFile lock(folder()+"/history.lock");
  if(!key.unlock(false,true) || !lock.tryLock(500)) return false;
  bool ok=true;
  for(auto f:t.list()) if(name.isEmpty() || name==f.fileName()) ok=QFile::remove(f.filePath()) && ok;
  return ok;
}
inline void show(EditorWindow *ed,const Target &t,const std::optional<QByteArray> &current){
  QDialog dialog(ed);dialog.setWindowTitle(FscText::tr("Local version history"));dialog.resize(720,470);
  QVBoxLayout layout(&dialog);
  auto toggle=new QCheckBox(FscText::tr("Keep encrypted versions for this application profile"));
  toggle->setChecked(enabled());layout.addWidget(toggle);
  auto form=new QFormLayout;
  layout.addLayout(form);
  auto spin=[&](QString label,QString name,int value,int maximum){
    auto box=new QSpinBox;box->setRange(1,maximum);box->setValue(limit(name,value,maximum));
    form->addRow(label,box);return box;
  };
  auto days=spin(FscText::tr("Retention in days"),"days",30,3650);
  auto count=spin(FscText::tr("Versions per file"),"count",20,500);
  auto size=spin(FscText::tr("Profile limit (MiB)"),"MiB",128,4096);
  auto apply=new QPushButton(FscText::tr("Apply history settings"));form->addRow(apply);
  QLabel title;title.setTextFormat(Qt::PlainText);title.setText(t.profile+" · "+t.path);title.setWordWrap(true);
  layout.addWidget(&title);
  auto list=new QListWidget;layout.addWidget(list);
  auto target=new QComboBox;target->setObjectName("compareTarget");
  target->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  auto review=new QPushButton(FscText::tr("Compare selected version"));review->setObjectName("compareVersion");
  auto row=new QHBoxLayout;row->addWidget(target,1);row->addWidget(review);layout.addLayout(row);
  auto error=FscText::tr("Version storage is locked, unavailable or damaged.");
  auto refresh=[&]{
    list->clear();target->clear();target->addItem(FscText::tr("Current editor text"));drafts::Key key;
    auto entries=t.list();
    if(entries.isEmpty()) return;
    if(!key.unlock(false,true)){list->addItem(error);return;}
    for(auto f:entries){
      Version v;
      auto item=new QListWidgetItem(read(t,f,key,v)?v.time.toLocalTime().toString(Qt::ISODateWithMs)+" · "+v.profile+
          " · "+QString::number(v.data.size())+" B":error,list);
      item->setData(Qt::UserRole,f.fileName());
      target->addItem(item->text(),f.fileName());
    }
    list->setCurrentRow(0);
  };
  QObject::connect(review,&QPushButton::clicked,&dialog,[&]{
    auto item=list->currentItem();if(!item) return;
    auto name=item->data(Qt::UserRole).toString();
    drafts::Key key;
    Version past,reference;
    auto get=[&](QString id,Version &v)->std::optional<QString>{
      if(!read(t,QFileInfo(folder()+"/"+id),key,v)) return {};
      return EditorWindow::decodeText(v.data);
    };
    if(!key.unlock(false,true)){QMessageBox::warning(&dialog,dialog.windowTitle(),error);return;}
    auto after=get(name,past);
    bool live=target->currentIndex()==0;
    auto before=live?std::optional<QString>(ed->text()):get(target->currentData().toString(),reference);
    if(!after || !before){QMessageBox::warning(&dialog,dialog.windowTitle(),error);return;}
    auto text=ed->findChild<QPlainTextEdit*>();
    auto cursor=text->textCursor();cursor.select(QTextCursor::Document);
    if(editorpreview::review(&dialog,cursor,*before,*after,t.profile+" · "+t.path+"\n"+target->currentText(),item->text(),
        live && !text->isReadOnly(),true,[&]{
          Version check;
          return !text->isReadOnly() && key.unlock(false,true) && get(name,check)==after;
        })) dialog.accept();
  });
  QObject::connect(apply,&QPushButton::clicked,&dialog,[&]{
    QSettings settings;
    settings.setValue("history/enabled",toggle->isChecked());
    settings.setValue("history/days",days->value());settings.setValue("history/count",count->value());
    settings.setValue("history/MiB",size->value());
    bool ok=true;
    if(toggle->isChecked() && current) ok=record(t,*current);
    if(!files().isEmpty()){
      drafts::Key key;QLockFile lock(folder()+"/history.lock");
      if(!key.unlock(false,true) || !lock.tryLock() || !trim()) ok=false;
    }
    if(!ok) QMessageBox::warning(&dialog,dialog.windowTitle(),error);
    refresh();
  });
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  layout.addWidget(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  for(bool all:{false,true}){
    auto label=all?FscText::tr("Clear file history"):FscText::tr("Delete version");
    auto button=buttons.addButton(label,QDialogButtonBox::ActionRole);
    QObject::connect(button,&QPushButton::clicked,&dialog,[&,all,label]{
      if(!list->currentItem()) return;
      auto name=list->currentItem()->data(Qt::UserRole).toString();
      if(name.isEmpty() || QMessageBox::question(&dialog,label,label+"?",QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
      if(!erase(t,all?QString():name)) QMessageBox::warning(&dialog,label,error);
      refresh();
    });
  }
  QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,&dialog,[&]{if(engine::credentialsLocked) dialog.reject();});
  timer.start(250);refresh();dialog.exec();
}
inline void attach(EditorWindow *ed,const drafts::Record &draft,std::optional<QByteArray> initial){
  Target t{draft.path,draft.profile,draft.site,draft.endpoint};
  auto current=std::make_shared<std::optional<QByteArray>>(initial);
  ed->onSaved=[ed,t,current](const QByteArray &data){
    *current=data;
    if(!record(t,data)) ed->statusBar()->showMessage(FscText::tr("Local version could not be saved."),8000);
  };
  if(initial) ed->onSaved(*initial);
  auto action=new QAction(FscText::tr("Local version history"),ed);
  action->setObjectName("history");
  ed->findChild<QMenu*>()->addAction(action);
  QObject::connect(action,&QAction::triggered,ed,[ed,t,current]{show(ed,t,*current);});
}
}
