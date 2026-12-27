#pragma once
#include "networkshares.h"
#include <QThread>
#include <atomic>
#include <memory>

namespace shares {
inline QList<Profile> savedNfs() {
  QList<Profile> result;
  for (auto value:QSettings().value("shares/nfs").toList()) {
    auto a=value.toStringList();
    if (a.size()!=4 || a[2].isEmpty()) continue;
    Profile p{a[0],a[1],a[3],{},a[2]};
    if (p.valid()) result<<p;
  }
  return result;
}
inline bool saveNfs(Profile p,bool remove=false) {
  if (p.mountPoint.isEmpty() || !p.valid() || (!remove && find(p).size()!=1)) return false;
  QVariantList list;
  auto fields=[](const Profile &v){return QStringList{v.host,v.share,v.mountPoint,v.folder};};
  for (auto old:savedNfs()) if (fields(old)!=fields(p)) list.append(fields(old));
  if (!remove) list.append(fields(p));
  QSettings db;
  db.setValue("shares/nfs",list);
  db.sync();
  return db.status()==QSettings::NoError;
}
class Nfs final:public QDialog {
  using Pointer=std::shared_ptr<Folder>;
  QList<Profile> choices;
  Pointer view;
  QLabel *status=new QLabel,*location=new QLabel;
  QLineEdit *sub=new QLineEdit;
  QComboBox *mounts=new QComboBox;
  QPushButton *cancel=new QPushButton(FscText::tr("Cancel"));
  QPushButton *up=new QPushButton(FscText::tr("Parent directory"));
  QPushButton *upload=new QPushButton(FscText::tr("Upload"));
  QPushButton *download=new QPushButton(FscText::tr("Download"));
  QPushButton *rename=new QPushButton(FscText::tr("Rename"));
  QPushButton *remove=new QPushButton(FscText::tr("Delete"));
  quint64 serial=0;
  bool pending=false;
  inline static std::atomic_int jobs{0};
  Profile choice() const {
    auto p=choices.value(mounts->currentIndex());
    p.folder=sub->text();
    return p;
  }
  void refresh() {
    QSignalBlocker guard(mounts);
    mounts->clear();choices.clear();
    for (auto p:savedNfs()) {
      mounts->addItem(FscText::tr("Saved")+" · "+p.host+":"+p.share+" → "+p.mountPoint+"/"+p.folder);
      choices<<p;
    }
    for (auto e:exports()) {mounts->addItem(e.label());choices<<e.profile;}
    sub->setText(choices.value(0).folder);
  }
  Entry selected() const {return view?view->entries.value(tree->indexOfTopLevelItem(tree->currentItem())):Entry{};}
  void enable() {
    bool writable=!pending && view && !view->mount.readOnly;
    auto *row=tree->currentItem();
    up->setEnabled(!pending && view && !view->relative.isEmpty());
    upload->setEnabled(writable);
    download->setEnabled(!pending && row && !selected().folder);
    rename->setEnabled(writable && row);
    remove->setEnabled(writable && row);
    cancel->setEnabled(pending);
  }
  void abort() {
    ++serial;
    if (pending) status->setText(FscText::tr("View cancelled. Check any writes already started."));
    pending=false;
    enable();
  }
  void operate(std::function<bool(Folder&)> action) {
    if (!view || pending) return;
    auto old=view;
    load(old->profile,old->relative,[old,action]{return old->current() && action(*old);});
  }
public:
  QTreeWidget *tree=new QTreeWidget;
  void load(Profile p,QString path,std::function<bool()> before={}) {
    abort();
    if (jobs>=4) {status->setText(FscText::tr("Too many pending requests"));return;}
    auto matches=shares::find(p);
    if (p.mountPoint.isEmpty() || matches.size()!=1) {
      status->setText(FscText::tr("NFS export missing or changed. Check the mount point."));return;
    }
    ++jobs;
    pending=true;
    enable();
    status->setText(FscText::tr("Loading…"));
    const auto request=serial;
    auto next=std::make_shared<Folder>();
    auto *thread=QThread::create([p,path,next,before] {
      auto release=qScopeGuard([]{--jobs;});
      if (!before || before()) next->open(p,path);
    });
    connect(thread,&QThread::finished,thread,&QObject::deleteLater);
    connect(thread,&QThread::finished,this,[this,next,request] {
      if (serial!=request) return;
      pending=false;
      if (next->fd<0 || shares::find(next->profile).size()!=1) {
        status->setText(FscText::tr("Operation failed. Check the connection and permissions. A partial copy may remain."));
      } else {
        tree->clear();
        view=next;
        location->setText(Export{view->profile,view->mount.readOnly}.label()+"\n"+view->path());
        for (auto &item:view->entries) new QTreeWidgetItem(tree,{item.name,item.folder?FscText::tr("Folder"):QLocale().formattedDataSize(item.bytes)});
        status->clear();
      }
      enable();
    });
    thread->start();
  }
  explicit Nfs(QWidget *parent=nullptr):QDialog(parent) {
    resize(780,490);
    setWindowTitle(FscText::tr("NFS mounts"));
    auto *layout=new QVBoxLayout(this);
    mounts->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    layout->addWidget(mounts);
    sub->setPlaceholderText(FscText::tr("Subfolder"));
    layout->addWidget(sub);
    auto *actions=new QHBoxLayout;
    layout->addLayout(actions);
    auto button=[&](QString name,auto fn) {
      auto *b=new QPushButton(name);
      actions->addWidget(b);
      connect(b,&QPushButton::clicked,this,fn);
    };
    button(FscText::tr("Refresh"),[this]{abort();refresh();});
    button(FscText::tr("Save"),[this]{
      if (saveNfs(choice())) refresh();
      else status->setText(FscText::tr("NFS export missing or changed. Check the mount point."));
    });
    button(FscText::tr("Remove"),[this]{
      if (mounts->currentIndex()>=0 && mounts->currentIndex()<savedNfs().size() &&
          QMessageBox::question(this,windowTitle(),FscText::tr("Remove this profile only? Files and connections will be kept."),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes &&
          saveNfs(choices.at(mounts->currentIndex()),true)) refresh();
    });
    button(FscText::tr("Open"),[this]{auto p=choice();load(p,p.folder);});
    actions->addWidget(cancel);
    for (auto *label:{location,status}) {label->setTextFormat(Qt::PlainText);label->setWordWrap(true);}
    layout->addWidget(location);
    tree->setRootIsDecorated(false);
    tree->setAlternatingRowColors(true);
    tree->setHeaderLabels({FscText::tr("Name"),FscText::tr("Size")});
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    layout->addWidget(tree);
    auto *tools=new QHBoxLayout;
    for (auto *b:{up,upload,download,rename,remove}) tools->addWidget(b);
    layout->addLayout(tools);
    layout->addWidget(status);
    connect(cancel,&QPushButton::clicked,this,&Nfs::abort);
    connect(mounts,&QComboBox::currentIndexChanged,this,[this](int index){abort();sub->setText(choices.value(index).folder);});
    connect(sub,&QLineEdit::textEdited,this,[this]{abort();});
    connect(tree,&QTreeWidget::currentItemChanged,this,[this]{enable();});
    connect(tree,&QTreeWidget::itemActivated,this,[this]{
      auto item=selected();
      if (view && !pending && item.folder) load(view->profile,view->relative.isEmpty()?item.name:view->relative+"/"+item.name);
    });
    connect(up,&QPushButton::clicked,this,[this]{load(view->profile,view->relative.section('/',0,-2));});
    for (bool send:{true,false}) connect(send?upload:download,&QPushButton::clicked,this,[this,send]{
      auto item=selected();
      auto local=QInputDialog::getText(this,windowTitle(),FscText::tr("Absolute local file path"));
      if (!local.isEmpty()) operate([=](Folder &dir){
        return (send || dir.same(item)) && dir.copy(local,send?QFileInfo(local).fileName():item.name,send);
      });
    });
    connect(rename,&QPushButton::clicked,this,[this]{
      auto item=selected();
      auto name=QInputDialog::getText(this,windowTitle(),FscText::tr("Name"),QLineEdit::Normal,item.name);
      if (!name.isEmpty() && name!=item.name) operate([=](Folder &dir){return dir.rename(item,name);});
    });
    connect(remove,&QPushButton::clicked,this,[this]{
      auto item=selected();
      QMessageBox box(QMessageBox::Warning,windowTitle(),FscText::tr("Permanently delete this item?")+"\n"+view->path()+"/"+item.name,
                      QMessageBox::Yes|QMessageBox::Cancel,this);
      box.setTextFormat(Qt::PlainText);
      box.setDefaultButton(QMessageBox::Cancel);
      if (box.exec()==QMessageBox::Yes) operate([=](Folder &dir){return dir.remove(item);});
    });
    for (auto *b:findChildren<QPushButton*>()) b->setAutoDefault(false);
    refresh();enable();
  }
};
}
