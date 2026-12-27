#pragma once
#include "workspace.h"
#include "editordrafts.h"
#include "scheduledjob.h"
#include "queuestore.h"

namespace recovery {
struct Session {
  QString marker,layout;
  std::unique_ptr<QLockFile> lock;
  bool crashed=false,interrupted=false;
  workspace::Layout tabs;
  QStringList ids;
  QByteArray last;
  QDateTime timestamp;
  static bool replace(QString path,QByteArray data) {
    QSaveFile f(path);
    return f.open(QFile::WriteOnly) && f.setPermissions(QFile::ReadOwner|QFile::WriteOwner) &&
      f.write(data)==data.size() && f.commit();
  }
  bool start(QString dir) {
    if (dir.isEmpty() || !QDir().mkpath(dir)) return false;
    marker=dir+"/workspace-running";
    layout=dir+"/workspace-tabs.json";
    lock=std::make_unique<QLockFile>(marker+".lock");
    lock->setStaleLockTime(0);
    if (!lock->tryLock()) return false;
    QFile f(marker);
    crashed=f.exists();
    timestamp=QFileInfo(f).lastModified();
    interrupted=f.open(QFile::ReadOnly) && f.read(16)=="review";
    f.close();
    if (crashed) {
      QFile snapshot(layout);
      if (snapshot.open(QFile::ReadOnly) && snapshot.size()<=4*1024*1024) {
        timestamp=QFileInfo(snapshot).lastModified();
        auto rows=QJsonDocument::fromJson(snapshot.readAll()).array();
        for (auto row:rows) {
          auto data=QJsonDocument(QJsonArray{row}).toJson(QJsonDocument::Compact);
          tabs+=workspace::decode(data);
        }
      }
    }
    return replace(marker,crashed?"review":"running");
  }
  bool save(const workspace::Layout &windows) {
    if (!lock || !lock->isLocked()) return false;
    auto data=workspace::encode(windows);
    if (last==data) return true;
    if (data.size()>4*1024*1024 || !replace(layout,data)) return false;
    last=data;return true;
  }
  void clean() {
    if (lock && lock->isLocked()) {QFile::remove(layout);QFile::remove(marker);lock.reset();}
  }
  void preview(QWidget *parent,QList<transfer::Job> &jobs) {
    QDialog box(parent);
    box.setObjectName("recoveryPreview");
    box.setWindowTitle(FscText::tr("Recover after unexpected exit"));
    auto *body=new QVBoxLayout(&box);
    auto *summary=new QLabel(FscText::tr("Last checkpoint: %1").arg(timestamp.toLocalTime().toString("yyyy-MM-dd HH:mm:ss")));
    body->addWidget(summary);
    if (interrupted) body->addWidget(new QLabel(FscText::tr("Previous recovery interrupted. Nothing starts automatically.")));
    auto *tree=new QTreeWidget;
    tree->setHeaderHidden(true);
    tree->setTextElideMode(Qt::ElideMiddle);
    body->addWidget(tree);
    auto group=[tree](QString title){
      auto *row=new QTreeWidgetItem(tree,{title});row->setExpanded(true);return row;
    };
    auto entry=[](QTreeWidgetItem *section,QString title,bool available=true){
      auto *row=new QTreeWidgetItem(section,{title});
      row->setToolTip(0,title);row->setCheckState(0,Qt::Unchecked);row->setDisabled(!available);
    };
    auto *panels=group(FscText::tr("Tabs"));
    for (const auto &t:tabs) {
      auto name=t.local?FscText::tr("Local"):workspace::profileName(t.profile);
      entry(panels,name+" · "+t.left+" ⇄ "+t.right,!name.isEmpty());
    }
    auto *draftsGroup=group(FscText::tr("Editor drafts"));
    QStringList keys;
    drafts::Key key;
    auto files=drafts::files();
    bool unlocked=!files.isEmpty() && key.unlock(false);
    for (const auto &file:files) {
      drafts::Record r;
      r.id=QFileInfo(file).baseName();
      keys.append(r.id);
      if (unlocked && r.read(key))
        entry(draftsGroup,r.profile+" · "+r.path+" · "+r.when.toLocalTime().toString("yyyy-MM-dd HH:mm:ss"));
      else entry(draftsGroup,FscText::tr("Draft locked or missing: %1").arg(r.id),false);
    }
    auto *waiting=group(FscText::tr("Pending transfers"));
    for (auto &j:jobs) entry(waiting,QFileInfo(j.source).fileName()+" · "+j.source+" → "+j.destination);
    auto *note=new QLabel(FscText::tr("Selected transfers remain paused for review. Unselected drafts stay on disk."));
    note->setWordWrap(true);body->addWidget(note);
    auto *buttons=new QDialogButtonBox;
    auto *resume=buttons->addButton(FscText::tr("Restore selected"),QDialogButtonBox::AcceptRole);
    auto *skip=buttons->addButton(FscText::tr("Start empty"),QDialogButtonBox::RejectRole);
    QObject::connect(resume,&QPushButton::clicked,&box,&QDialog::accept);
    QObject::connect(skip,&QPushButton::clicked,&box,&QDialog::reject);
    body->addWidget(buttons);box.resize(730,440);
    for (;;) {
      bool take=box.exec()==QDialog::Accepted;
      auto chosen=[take](QTreeWidgetItem *section,int i){
        auto *row=section->child(i);
        return take && !row->isDisabled() && row->checkState(0)==Qt::Checked;
      };
      int omitted=0;
      for (int i=0;i<jobs.size();++i) if (!chosen(waiting,i)) ++omitted;
      if (omitted && QMessageBox::question(parent,box.windowTitle(),
          FscText::tr("Remove %1 unselected transfers from the queue? Files will not be deleted.").arg(omitted),
          QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) continue;
      for (int i=tabs.size()-1;i>=0;--i) if (!chosen(panels,i)) tabs.removeAt(i);
      for (int i=0;i<keys.size();++i) if (chosen(draftsGroup,i)) ids.append(keys[i]);
      for (int i=jobs.size()-1;i>=0;--i) {
        auto &j=jobs[i];
        if (j.startAt) transfer::timed::forget(j);
        if (!chosen(waiting,i)) {jobs.removeAt(i);continue;}
        j.interrupted=true;j.confirm=true;j.pause->individual=true;
      }
      return;
    }
  }
};
}
