#pragma once
#include "translations.h"
#include "writeguard.h"
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMap>
#include <QTreeWidget>
#include <QHeaderView>
#include <QFormLayout>
#include <QVBoxLayout>
#include <QLineEdit>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QMessageBox>
#include <QDesktopServices>
#include <QInputDialog>
#include <QFileDialog>
#include <QUrl>
#include <QUuid>
#include <QScopeGuard>
#include <QRegularExpression>
#include <cstring>
#include <vector>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>
#ifdef Q_OS_MACOS
#include <sys/mount.h>
#else
#include <mntent.h>
#include <sys/vfs.h>
#endif

namespace shares {
inline bool leaf(QString value) {
  if (value.isEmpty() || value=="." || value==".." || value.contains('/') || value.contains('\\') ||
      value.contains(':') || value.contains(QChar::ReplacementCharacter)) return false;
  for (auto c:value) if (c.category()==QChar::Other_Control || c.category()==QChar::Other_Format) return false;
  return true;
}
struct Profile {
  QString host,share,folder,user,mountPoint;
  bool valid() const {
    static const QRegularExpression server("^[A-Za-z0-9][A-Za-z0-9.-]{0,252}$");
    if (!mountPoint.isEmpty()) {
      if (!mountPoint.startsWith('/') || host.isEmpty() || !share.startsWith('/') ||
          QDir::cleanPath(mountPoint)!=mountPoint || QDir::cleanPath(share)!=share) return false;
    } else if (!server.match(host).hasMatch() || host.contains("..") || !leaf(share) ||
        !leaf(user) || user.contains('@')) return false;
    if (!folder.isEmpty()) for (auto part:folder.split('/')) if (!leaf(part)) return false;
    return true;
  }
  QUrl url() const {
    QUrl u;
    u.setScheme("smb");u.setHost(host);u.setUserName(user);u.setPath("/"+share);
    return u;
  }
  QString label() const {return user+"@"+host+"/"+share+(folder.isEmpty()?QString():"/"+folder);}
};
inline QList<Profile> saved() {
  QList<Profile> out;
  for (auto value:QSettings().value("shares/smb").toList()) {
    auto fields=value.toStringList();
    if (fields.size()!=4) continue;
    Profile p{fields[0],fields[1],fields[2],fields[3]};
    if (p.valid()) out<<p;
  }
  return out;
}
inline bool store(Profile p,bool remove=false) {
  if (!p.valid()) return false;
  QVariantList list;
  for (auto prior:saved()) if (prior.label()!=p.label())
    list.append(QStringList{prior.host,prior.share,prior.folder,prior.user});
  if (!remove) list.append(QStringList{p.host,p.share,p.folder,p.user});
  QSettings db;
  db.setValue("shares/smb",list);
  db.sync();
  return db.status()==QSettings::NoError;
}
struct Mount {
  QString path;
  bool readOnly=false;
  bool gvfs=false;
};
struct Export {
  Profile profile;
  bool ro;
  QString label() const {
    return profile.host+":"+profile.share+" → "+profile.mountPoint+(ro?" · "+FscText::tr("Read-only"):" · "+FscText::tr("Read/write"));
  }
};
inline QList<Export> exports() {
  QList<Export> result;
  auto add=[&](QString src,QString dir,bool ro) {
    int colon=src.indexOf(":/");
    if (colon<=0 || dir.isEmpty()) return;
    Profile p{src.left(colon),src.mid(colon+1),{},{},dir};
    if (p.valid()) result.append({p,ro});
  };
#ifdef Q_OS_MACOS
  int count=getfsstat(nullptr,0,MNT_NOWAIT);
  if (count<0) return {};
  std::vector<struct statfs> rows(count+8);
  int n=getfsstat(rows.data(),int(rows.size()*sizeof(struct statfs)),MNT_NOWAIT);
  for (int i=0;i<n && i<int(rows.size());++i) {
    const auto &row=rows[i];
    if (QByteArray(row.f_fstypename)=="nfs")
      add(QFile::decodeName(row.f_mntfromname),QFile::decodeName(row.f_mntonname),row.f_flags&MNT_RDONLY);
  }
#else
  FILE *table=setmntent("/proc/self/mounts","r");
  if (!table) return {};
  struct mntent entry{};
  char buffer[32768];
  while (getmntent_r(table,&entry,buffer,sizeof(buffer))) {
    auto type=QByteArray(entry.mnt_type);
    if (type=="nfs" || type=="nfs4") add(QFile::decodeName(entry.mnt_fsname),
      QFile::decodeName(entry.mnt_dir),QByteArray(entry.mnt_opts).split(',').contains("ro"));
  }
  endmntent(table);
#endif
  return result;
}
inline QList<Mount> find(const Profile &profile) {
  QList<Mount> result;
  if (!profile.valid()) return result;
  if (!profile.mountPoint.isEmpty()) {
    for (const auto &item:exports()) if (item.profile.mountPoint==profile.mountPoint) {
      if (item.profile.host!=profile.host || item.profile.share!=profile.share) return {};
      result.append({profile.mountPoint,item.ro,false});
    }
    return result;
  }
  auto add=[&](QString host,QString share,QString user,QString path,bool ro,bool gvfs=false) {
    if (host.compare(profile.host,Qt::CaseInsensitive)==0 && share.normalized(QString::NormalizationForm_C)==
        profile.share.normalized(QString::NormalizationForm_C) && user==profile.user && path.startsWith('/'))
      result<<Mount{path,ro,gvfs};
  };
#ifdef Q_OS_MACOS
  struct statfs *rows=nullptr;
  const int count=getmntinfo(&rows,MNT_NOWAIT);
  for (int i=0;i<count;++i) {
    auto &row=rows[i];
    if (QByteArray(row.f_fstypename)!="smbfs") continue;
    QUrl u("smb:"+QString::fromUtf8(row.f_mntfromname));
    if (!u.isValid() || u.path().count('/')!=1) continue;
    add(u.host(),u.path().mid(1),u.userName(),QFile::decodeName(row.f_mntonname),row.f_flags&MNT_RDONLY);
  }
#else
  FILE *table=setmntent("/proc/self/mounts","r");
  if (!table) return {};
  auto closeTable=qScopeGuard([&]{endmntent(table);});
  struct mntent entry{};
  char buffer[32768];
  while (getmntent_r(table,&entry,buffer,sizeof(buffer))) {
    const auto type=QByteArray(entry.mnt_type);
    const auto dir=QFile::decodeName(entry.mnt_dir);
    if (type=="fuse.gvfsd-fuse") {
      for (auto name:QDir(dir).entryList({"smb-share:*"},QDir::Dirs|QDir::NoDotAndDotDot)) {
        QMap<QString,QString> fields;
        for (auto field:name.mid(10).split(',')) fields[field.section('=',0,0)]=QUrl::fromPercentEncoding(field.section('=',1).toUtf8());
        add(fields["server"],fields["share"],fields["user"],dir+"/"+name,false,true);
      }
    }
    if (type!="cifs" && type!="smb3") continue;
    auto parts=QFile::decodeName(entry.mnt_fsname).split('/');
    if (parts.size()!=4 || !parts.first().isEmpty() || !parts[1].isEmpty()) continue;
    QString user;
    const auto opts=QString::fromUtf8(entry.mnt_opts).split(',');
    for (auto opt:opts) if (opt.startsWith("username=")) user=opt.mid(9);
    if (!opts.contains("multiuser")) add(parts[2],parts[3],user,dir,opts.contains("ro"));
  }
#endif
  return result;
}
struct Entry {
  QString name;
  bool folder;
  qint64 bytes;
  ino_t inode;
};
struct Folder {
  Profile profile;
  Mount mount;
  QString relative;
  int fd=-1;
  dev_t device{};
  ino_t inode{};
  QList<Entry> entries;
  Folder()=default;
  Folder(const Folder &)=delete;
  ~Folder(){if (fd>=0) ::close(fd);}
  QString path() const {return relative.isEmpty()?mount.path:mount.path+"/"+relative;}
  bool current() const {
    struct stat st{};
    auto matches=find(profile);
    return fd>=0 && matches.size()==1 && matches.first().path==mount.path &&
      matches.first().readOnly==mount.readOnly && !::lstat(QFile::encodeName(path()).constData(),&st) &&
      S_ISDIR(st.st_mode) && st.st_dev==device && st.st_ino==inode;
  }
  bool open(Profile p,QString sub) {
    auto matches=find(p);
    if (matches.size()!=1) return false;
    const auto chosen=matches.first();
    constexpr int flags=O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW;
    int next=::open(QFile::encodeName(chosen.path).constData(),flags);
    if (next<0) return false;
    auto cleanup=qScopeGuard([&]{if (next>=0) ::close(next);});
    struct stat st{};
    struct statfs fs{};
    if (::fstat(next,&st) || ::fstatfs(next,&fs)) return false;
#ifdef Q_OS_MACOS
    if (QByteArray(fs.f_fstypename)!=(p.mountPoint.isEmpty()?"smbfs":"nfs")) return false;
#else
    if (!p.mountPoint.isEmpty()) {if (quint32(fs.f_type)!=0x6969U) return false;}
    else if (quint32(fs.f_type)!=(chosen.gvfs?0x65735546U:0xff534d42U) && quint32(fs.f_type)!=0xfe534d42U) return false;
#endif
    auto dev=st.st_dev;
    if (!sub.isEmpty()) for (auto part:sub.split('/')) {
      if (!leaf(part)) return false;
      int child=::openat(next,QFile::encodeName(part).constData(),flags);
      if (child<0) return false;
      ::close(next);next=child;
      if (::fstat(next,&st) || st.st_dev!=dev) return false;
    }
    auto *dir=::fdopendir(::dup(next));
    if (!dir) return false;
    auto release=qScopeGuard([&]{::closedir(dir);});
    QList<Entry> list;
    for (;;) {
      errno=0;
      auto *entry=::readdir(dir);
      if (!entry) {if (errno) return false;break;}
      auto name=QFile::decodeName(entry->d_name);
      if (!leaf(name) || QFile::encodeName(name)!=entry->d_name) continue;
      struct stat item{};
      if (::fstatat(next,entry->d_name,&item,AT_SYMLINK_NOFOLLOW)) return false;
      if (item.st_dev==dev && (S_ISREG(item.st_mode) || S_ISDIR(item.st_mode)))
        list.append({name,bool(S_ISDIR(item.st_mode)),item.st_size,item.st_ino});
    }
    const auto confirmed=find(p);
    struct stat live{};
    if (confirmed.size()!=1 || confirmed.first().path!=chosen.path || confirmed.first().readOnly!=chosen.readOnly ||
        ::lstat(QFile::encodeName(sub.isEmpty()?chosen.path:chosen.path+"/"+sub).constData(),&live) ||
        live.st_dev!=st.st_dev || live.st_ino!=st.st_ino) return false;
    if (fd>=0) ::close(fd);
    fd=next;next=-1;
    device=dev;inode=st.st_ino;profile=p;mount=chosen;relative=sub;entries=list;
    return true;
  }
  bool allowed(QString name) const {
    return !mount.readOnly && leaf(name) && current() && writeGuard::allow(false,(path()+"/"+name).toStdString());
  }
  bool same(Entry item) const {
    struct stat st{};
    return leaf(item.name) && current() && !::fstatat(fd,QFile::encodeName(item.name).constData(),&st,AT_SYMLINK_NOFOLLOW) &&
      st.st_dev==device && st.st_ino==item.inode && (item.folder?S_ISDIR(st.st_mode):S_ISREG(st.st_mode));
  }
  bool rename(Entry item,QString name) const {
    if (!same(item) || !allowed(item.name) || !allowed(name)) return false;
    auto from=QFile::encodeName(item.name),to=QFile::encodeName(name);
#ifdef Q_OS_MACOS
    if (!::renameatx_np(fd,from.constData(),fd,to.constData(),RENAME_EXCL)) return true;
    if (errno!=ENOTSUP || item.folder) return false;
    // Some smbfs servers reject exclusive rename. Never fall back to
    // overwriting renameat. A failed copy or read-back keeps the source.
    int src=::openat(fd,from.constData(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC);
    if (src<0) return false;
    auto closeSource=qScopeGuard([&]{::close(src);});
    struct stat before{},after{},created{},target{};
    if (::fstat(src,&before) || !S_ISREG(before.st_mode) || before.st_ino!=item.inode ||
        before.st_size!=item.bytes || before.st_dev!=device) return false;
    int dest=::openat(fd,to.constData(),O_RDWR|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if (dest<0) return false;
    auto closeTarget=qScopeGuard([&]{::close(dest);});
    QByteArray bytes(65536,0),check(65536,0);
    for (off_t pos=0;pos<before.st_size;) {
      auto n=::pread(src,bytes.data(),bytes.size(),pos);
      if (n<=0 || ::write(dest,bytes.constData(),n)!=n) return false;
      pos+=n;
    }
    if (::fsync(dest) || ::fstat(dest,&created) || created.st_size!=before.st_size) return false;
    for (off_t pos=0;pos<before.st_size;) {
      auto n=::pread(src,bytes.data(),bytes.size(),pos);
      if (n<=0 || ::pread(dest,check.data(),n,pos)!=n || std::memcmp(bytes.constData(),check.constData(),n)) return false;
      pos+=n;
    }
    if (::fstat(src,&after) || before.st_size!=after.st_size || before.st_mtimespec.tv_sec!=after.st_mtimespec.tv_sec ||
        before.st_mtimespec.tv_nsec!=after.st_mtimespec.tv_nsec ||
        ::fstatat(fd,to.constData(),&target,AT_SYMLINK_NOFOLLOW) || created.st_ino!=target.st_ino ||
        created.st_dev!=target.st_dev || created.st_size!=target.st_size || !allowed(name)) return false;
    return remove(item);
#else
    return !::renameat2(fd,from.constData(),fd,to.constData(),RENAME_NOREPLACE);
#endif
  }
  bool remove(Entry item) const {
    return same(item) && allowed(item.name) && !::unlinkat(fd,QFile::encodeName(item.name).constData(),item.folder?AT_REMOVEDIR:0);
  }
  bool copy(QString local,QString name,bool upload) const {
    if (!leaf(name) || !current() || !QDir::isAbsolutePath(local) ||
        !(upload?allowed(name):writeGuard::allow(false,local.toStdString()))) return false;
    auto remote=QFile::encodeName(name),disk=QFile::encodeName(local);
    QFile in,out;
    auto src=::openat(upload?AT_FDCWD:fd,(upload?disk:remote).constData(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
    if (src<0) return false;
    auto release=qScopeGuard([&]{::close(src);});
    struct stat info{};
    if (::fstat(src,&info) || !S_ISREG(info.st_mode) || !in.open(src,QIODevice::ReadOnly)) return false;
    int dest=::openat(upload?fd:AT_FDCWD,(upload?remote:disk).constData(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    if (dest<0) return false;
    auto closeOutput=qScopeGuard([&]{::close(dest);});
    if (!out.open(dest,QIODevice::WriteOnly)) return false;
    qint64 n=0;
    for (;;) {
      auto bytes=in.read(131072);
      if (bytes.isEmpty()) break;
      if (out.write(bytes)!=bytes.size()) return false;
      n+=bytes.size();
    }
    return n==info.st_size && in.error()==QFile::NoError && out.flush() && !::fsync(dest);
  }
};
}

namespace shares {
class Browser final:public QDialog {
  QList<Profile> profiles;
  QComboBox *savedProfiles=new QComboBox;
  QLineEdit *host=new QLineEdit,*share=new QLineEdit,*folder=new QLineEdit,*user=new QLineEdit;
  QLabel *status=new QLabel,*location=new QLabel;
  QPushButton *up=new QPushButton(FscText::tr("Parent directory"));
  QPushButton *upload=new QPushButton(FscText::tr("Upload"));
  QPushButton *download=new QPushButton(FscText::tr("Download"));
  QPushButton *rename=new QPushButton(FscText::tr("Rename"));
  QPushButton *remove=new QPushButton(FscText::tr("Delete"));
  Profile form() const {return {host->text(),share->text(),folder->text(),user->text()};}
  void fill(int index) {
    auto p=profiles.value(index-1);
    host->setText(p.host);share->setText(p.share);folder->setText(p.folder);user->setText(p.user);
  }
  void refresh(int index=0) {
    profiles=saved();
    QSignalBlocker guard(savedProfiles);
    savedProfiles->clear();
    savedProfiles->addItem(FscText::tr("New profile"));
    for (const auto &p:profiles) savedProfiles->addItem(p.label());
    savedProfiles->setCurrentIndex(index<0?int(profiles.size()):index);
    fill(savedProfiles->currentIndex());
  }
  void enable() {
    bool active=current.fd>=0;
    bool writable=active && !current.mount.readOnly;
    auto item=tree->currentItem();
    up->setEnabled(active && !current.relative.isEmpty());
    upload->setEnabled(writable);
    download->setEnabled(item && !selected().folder);
    rename->setEnabled(writable && item);
    remove->setEnabled(writable && item);
  }
  Entry selected() const {return current.entries.value(tree->indexOfTopLevelItem(tree->currentItem()));}
  void finish(bool ok) {
    if (!ok) status->setText(FscText::tr("Operation failed. Check the connection and permissions. A partial copy may remain."));
    else navigate(current.profile,current.relative);
  }
public:
  Folder current;
  QTreeWidget *tree=new QTreeWidget;
  bool navigate(Profile p,QString path) {
    if (!current.open(p,path)) {
      status->setText(FscText::tr("Matching share unavailable. Check the account, folder and system login."));
      return false;
    }
    status->clear();
    location->setText(current.path()+(current.mount.readOnly?" · "+FscText::tr("Read-only"):QString()));
    tree->clear();
    for (const auto &item:current.entries)
      new QTreeWidgetItem(tree,{item.name,item.folder?FscText::tr("Folder"):QLocale().formattedDataSize(item.bytes)});
    enable();
    return true;
  }
  explicit Browser(QWidget *parent=nullptr):QDialog(parent) {
    setWindowTitle(FscText::tr("SMB shares"));
    resize(740,590);
    auto *layout=new QVBoxLayout(this);
    layout->addWidget(savedProfiles);
    auto *fields=new QFormLayout;
    fields->addRow(FscText::tr("Server"),host);
    fields->addRow(FscText::tr("Share"),share);
    fields->addRow(FscText::tr("Subfolder"),folder);
    fields->addRow(FscText::tr("User name"),user);
    layout->addLayout(fields);
    auto row=[&] {auto *line=new QHBoxLayout;layout->addLayout(line);return line;};
    auto *actions=row();
    auto button=[&](QString title,auto fn) {
      auto *b=new QPushButton(title);
      actions->addWidget(b);
      connect(b,&QPushButton::clicked,this,fn);
    };
    button(FscText::tr("Save"),[this]{
      if (store(form())) {refresh(-1);status->clear();}
      else status->setText(FscText::tr("Check server, share, subfolder and user."));
    });
    button(FscText::tr("Remove"),[this]{
      if (savedProfiles->currentIndex()>0 && QMessageBox::question(this,windowTitle(),
        FscText::tr("Remove this profile only? Files and connections will be kept."),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes &&
        store(profiles.at(savedProfiles->currentIndex()-1),true)) refresh();
    });
    button(FscText::tr("System login"),[this]{
      auto p=form();
      if (!p.valid()) {status->setText(FscText::tr("Check server, share, subfolder and user."));return;}
      if (!shares::find(p).empty()) {navigate(p,p.folder);return;}
      status->setText(QDesktopServices::openUrl(p.url())?FscText::tr("After system login, choose Open."):
        FscText::tr("System login unavailable"));
    });
    button(FscText::tr("Open"),[this]{auto p=form();navigate(p,p.folder);});
    layout->addWidget(location);
    for (auto *label:{status,location}) {label->setWordWrap(true);label->setTextFormat(Qt::PlainText);}
    tree->setRootIsDecorated(false);
    tree->setAlternatingRowColors(true);
    tree->setHeaderLabels({FscText::tr("Name"),FscText::tr("Size")});
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
    tree->header()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
    layout->addWidget(tree);
    auto *tools=row();
    for (auto *b:{up,upload,download,rename,remove}) tools->addWidget(b);
    layout->addWidget(status);
    connect(savedProfiles,&QComboBox::currentIndexChanged,this,&Browser::fill);
    connect(tree,&QTreeWidget::currentItemChanged,this,[this]{enable();});
    connect(tree,&QTreeWidget::itemActivated,this,[this]{
      auto item=selected();
      if (item.folder && current.same(item)) navigate(current.profile,current.relative.isEmpty()?item.name:current.relative+"/"+item.name);
    });
    connect(up,&QPushButton::clicked,this,[this]{navigate(current.profile,current.relative.section('/',0,-2));});
    connect(upload,&QPushButton::clicked,this,[this]{
      auto local=QFileDialog::getOpenFileName(this,FscText::tr("Upload"));
      if (!local.isEmpty()) finish(current.copy(local,QFileInfo(local).fileName(),true));
    });
    connect(download,&QPushButton::clicked,this,[this]{
      auto item=selected();
      auto local=QFileDialog::getSaveFileName(this,FscText::tr("Download"),QDir::home().filePath(item.name));
      if (!local.isEmpty()) finish(current.same(item) && current.copy(local,item.name,false));
    });
    connect(rename,&QPushButton::clicked,this,[this]{
      auto item=selected();
      auto name=QInputDialog::getText(this,FscText::tr("Rename"),FscText::tr("Name"),QLineEdit::Normal,item.name);
      if (!name.isEmpty() && name!=item.name) finish(current.rename(item,name));
    });
    connect(remove,&QPushButton::clicked,this,[this]{
      auto item=selected();
      QMessageBox box(QMessageBox::Warning,windowTitle(),FscText::tr("Permanently delete this item?")+"\n"+current.path()+"/"+item.name,
                      QMessageBox::Yes|QMessageBox::Cancel,this);
      box.setTextFormat(Qt::PlainText);
      box.setDefaultButton(QMessageBox::Cancel);
      if (box.exec()==QMessageBox::Yes) finish(current.remove(item));
    });
    for (auto *b:findChildren<QPushButton*>()) b->setAutoDefault(false);
    refresh();enable();
  }
};
}
