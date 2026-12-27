#pragma once
#include "editordrafts.h"
#include "offlinequeue.h"
#include "secrets.h"

namespace offlineList {
constexpr int capacity=8*1024*1024;
constexpr int days=7;
inline QString folder() {return portable::state(QStandardPaths::AppLocalDataLocation)+"/offline-lists/"+drafts::scope();}
inline QString hash(QString value) {return QCryptographicHash::hash(value.toUtf8(),QCryptographicHash::Sha256).toHex();}
inline QString name(const deployment::Site &site,QString path) {
  return hash(site.id)+"-"+hash(site.endpoint+"\n"+path)+".list";
}
inline bool permitted(const deployment::Site &site) {
  if (!secrets::unlocked() || site.id.isEmpty()) return false;
  transfer::Job probe;probe.site=site.id;probe.endpoint=site.endpoint;
  return offline::profile(probe);
}
inline bool enabled() {return QSettings().value("offline/listings",false).toBool();}
inline bool prepare() {
  if (!secrets::unlocked() || !QDir().mkpath(folder()) || QFileInfo(folder()).isSymLink() ||
      QFileInfo(folder()).ownerId()!=getuid()) return false;
  return QFile::setPermissions(folder(),QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
}
inline bool prune(QString clear={},qint64 incoming=0,QString replaced={}) {
  QDir dir(folder());
  if (QFileInfo(folder()).isSymLink()) return false;
  auto cutoff=QDateTime::currentDateTimeUtc().addDays(-days);
  qint64 total=incoming;
  for (auto file:dir.entryInfoList({"*.list"},QDir::Files|QDir::NoSymLinks,QDir::Time)) {
    if (file.fileName()==replaced) continue;
    if ((!clear.isEmpty() && file.fileName().startsWith(hash(clear)+"-")) || file.lastModified()<cutoff ||
        total+file.size()>capacity) {
      if (!dir.remove(file.fileName())) return false;
    } else total+=file.size();
  }
  return true;
}
inline bool capture(deployment::Site site,QString path,const std::vector<engine::DirEntry> &rows) {
  if (!enabled() || !permitted(site) || !(path=="/" || offline::valid(path)) ||
      rows.size()>50000 || !prepare()) return false;
  QJsonArray array;
  qint64 estimate=0;
  for (const auto &r:rows) {
    if (r.isParent) continue;
    auto file=QString::fromStdString(r.name);
    if (file=="." || file==".." || file.contains('/') || file.isEmpty() || file.toStdString()!=r.name) continue;
    estimate+=r.name.size()+r.modified.size()+80;
    if (estimate>capacity) return false;
    array.append(QJsonArray{file,qint64(r.size),r.isDir,r.isLink,QString::fromStdString(r.modified)});
  }
  QJsonObject record{{"path",path},{"site",site.id},{"endpoint",site.endpoint},
                     {"time",QDateTime::currentSecsSinceEpoch()},{"items",array}};
  drafts::Key key;
  if (!key.unlock(true)) return false;
  auto id=name(site,path);
  auto bytes=drafts::crypt(true,key,"listing/"+id,QJsonDocument(record).toJson(QJsonDocument::Compact));
  if (bytes.isEmpty() || bytes.size()>capacity || !prune({},bytes.size(),id)) return false;
  QSaveFile out(folder()+"/"+id);
  return permitted(site) && out.open(QFile::WriteOnly) && out.setPermissions(QFile::ReadOwner|QFile::WriteOwner)
      && out.write(bytes)==bytes.size() && out.commit();
}
inline QList<QJsonObject> read(deployment::Site site) {
  QList<QJsonObject> result;
  if (!enabled() || !permitted(site) || !prune()) return result;
  drafts::Key key;
  if (!key.unlock(false)) return result;
  auto now=QDateTime::currentSecsSinceEpoch();
  for (auto id:QDir(folder()).entryList({hash(site.id)+"-*.list"},QDir::Files|QDir::NoSymLinks,QDir::Time)) {
    QFile f(folder()+"/"+id);
    if (!f.open(QFile::ReadOnly) || f.size()>capacity) continue;
    auto obj=QJsonDocument::fromJson(drafts::crypt(false,key,"listing/"+id,f.readAll())).object();
    auto when=obj["time"].toInteger();
    if (obj["site"]==site.id && obj["endpoint"]==site.endpoint && when<=now && now-when<days*86400 &&
        id==name(site,obj["path"].toString())) result.append(obj);
  }
  return result;
}
class Browser:public QDialog {
public:
  QComboBox *profile=new QComboBox,*paths=new QComboBox;
  QLineEdit *filter=new QLineEdit;
  QLabel *stamp=new QLabel,*message=new QLabel;
  QTreeWidget *tree=new QTreeWidget;
  QPushButton *download=nullptr;
  QList<deployment::Site> sites;
  QList<QJsonObject> listings;
  QCheckBox *cache=new QCheckBox(FscText::tr("Remember listings for 7 days (8 MiB total)"));
  std::function<bool(transfer::Job)> submit;
  deployment::Site selected() const {return sites.value(profile->currentIndex());}
  void showList() {
    tree->clear();download->setEnabled(false);
    auto obj=listings.value(paths->currentIndex());
    stamp->setText(FscText::tr("Offline · no saved listing"));
    if (obj.isEmpty() || !permitted(selected())) return;
    auto time=QDateTime::fromSecsSinceEpoch(obj["time"].toInteger());
    stamp->setText(FscText::tr("Offline · retrieved %1").arg(time.toString("yyyy-MM-dd HH:mm:ss")));
    tree->setSortingEnabled(false);
    for (auto value:obj["items"].toArray()) {
      auto item=value.toArray();
      auto path=QDir(paths->currentText()).filePath(item[0].toString());
      bool folder=item[2].toBool(),link=item[3].toBool();
      int index=folder && !link?paths->findText(path):-1;
      QString type=link?FscText::tr("Link"):!folder?FscText::tr("File"):index>=0?
        FscText::tr("Folder"):FscText::tr("Folder · unknown");
      auto *row=new QTreeWidgetItem(tree,{item[0].toString(),type,{},item[4].toString()});
      if (!folder) row->setData(2,Qt::DisplayRole,item[1].toInteger());
      row->setData(0,Qt::UserRole,index);
      if (!folder && !link) row->setData(1,Qt::UserRole,path);
      row->setIcon(0,style()->standardIcon(folder?QStyle::SP_DirIcon:QStyle::SP_FileIcon));
      row->setHidden(!row->text(0).contains(filter->text(),Qt::CaseInsensitive));
    }
    tree->setSortingEnabled(true);
  }
  void reload() {
    QSignalBlocker blocked(paths);
    paths->clear();tree->clear();filter->clear();
    listings=read(selected());
    for (auto entry:listings) paths->addItem(entry["path"].toString());
    paths->setCurrentIndex(listings.isEmpty()?-1:0);
    showList();
  }
  bool queue(QString directory) {
    auto *row=tree->currentItem();
    if (!row || row->isHidden() || directory.isEmpty() || !permitted(selected())) return false;
    transfer::Job job;
    auto path=row->data(1,Qt::UserRole).toString();
    return !path.isEmpty() && offline::prepare(job,selected(),false,directory,path,QDateTime::currentSecsSinceEpoch(),false)
      && submit && submit(job);
  }
  explicit Browser(QWidget *parent):QDialog(parent) {
    setWindowTitle(FscText::tr("Offline folders"));
    auto *box=new QVBoxLayout(this);box->addWidget(cache);
    cache->setChecked(enabled());
    auto *bar=new QHBoxLayout;box->addLayout(bar);
    for (auto *combo:{profile,paths}) {
      combo->setMinimumContentsLength(12);
      combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    }
    bar->addWidget(profile,1);
    auto *clear=new QPushButton(FscText::tr("Clear profile cache"));bar->addWidget(clear);
    box->addWidget(paths);box->addWidget(stamp);
    filter->setPlaceholderText(FscText::tr("Filter by name"));box->addWidget(filter);
    tree->setHeaderLabels({FscText::tr("Name"),FscText::tr("Type"),FscText::tr("Bytes"),FscText::tr("Modified")});
    tree->setRootIsDecorated(false);tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);tree->sortByColumn(0,Qt::AscendingOrder);
    box->addWidget(tree);
    auto *bottom=new QHBoxLayout;box->addLayout(bottom);
    message->setWordWrap(true);bottom->addWidget(message,1);
    download=new QPushButton(FscText::tr("Queue download"));bottom->addWidget(download);
    for (auto *b:{download,clear}) b->setAutoDefault(false);
    if (secrets::unlocked()) sites=deployment::sites();
    for (auto s:sites) profile->addItem(s.name+" · "+s.address);
    connect(cache,&QCheckBox::toggled,this,[this](bool on){
      drafts::Key key;
      if (on && (!prepare() || !key.unlock(true))) {
        cache->setChecked(false);
        message->setText(FscText::tr("Unlock protected storage to cache listings."));return;
      }
      QSettings().setValue("offline/listings",on);
      reload();
    });
    connect(clear,&QPushButton::clicked,this,[this]{
      if (permitted(selected()) && QMessageBox::question(this,windowTitle(),
          FscText::tr("Clear all saved listings for this profile?"),QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes) {
        if (!prune(selected().id)) message->setText(FscText::tr("Could not clear listings."));
        reload();
      }
    });
    connect(profile,&QComboBox::currentIndexChanged,this,[this]{reload();});
    connect(paths,&QComboBox::currentIndexChanged,this,[this]{showList();});
    connect(tree,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *row){
      int index=row->data(0,Qt::UserRole).toInt();
      if (index>=0) paths->setCurrentIndex(index);
    });
    connect(filter,&QLineEdit::textChanged,this,[this](QString text){
      for (int i=0;i<tree->topLevelItemCount();++i) {
        auto *row=tree->topLevelItem(i);
        row->setHidden(!row->text(0).contains(text,Qt::CaseInsensitive));
      }
      tree->setCurrentItem(nullptr);
    });
    connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *row){
      download->setEnabled(row && !row->data(1,Qt::UserRole).toString().isEmpty());
    });
    connect(download,&QPushButton::clicked,this,[this]{
      auto path=QFileDialog::getExistingDirectory(this);
      if (!path.isEmpty()) message->setText(queue(path)?FscText::tr("Download queued"):FscText::tr("Could not save pending transfers"));
    });
    auto *timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{
      if (!secrets::unlocked()) {listings.clear();tree->clear();paths->clear();profile->clear();reject();}
    });
    timer->start(250);reload();resize(680,450);
  }
};
}
