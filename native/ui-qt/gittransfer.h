#pragma once
#include "gitstatus.h"
#include "writeguard.h"
#include <QCryptographicHash>
#include <QProgressDialog>
#include <QDialogButtonBox>
#include <QTreeWidget>
#include <QTemporaryDir>
#include <QMessageBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QHeaderView>
#include <QPushButton>
#include <QLabel>
#include <QRegularExpression>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

namespace localGit {
struct Change {
  QString path,prior,kind,oid;
  QByteArray digest;
  bool local=false;
};
struct Plan {
  QString root,base,target,error;
  QList<Change> entries;
  std::shared_ptr<QTemporaryDir> stage;
  QStringList paths;
};
inline bool safePath(QString path) {
  if (path.isEmpty() || path.contains('\\') || path.contains(QChar::ReplacementCharacter)) return false;
  for (auto part:path.split('/')) {
    if (part.isEmpty() || part=="." || part==".." || part.trimmed()!=part ||
        part.compare(".git",Qt::CaseInsensitive)==0) return false;
    for (auto c:part) if (c.category()==QChar::Other_Control || c.category()==QChar::Other_Format) return false;
  }
  return true;
}
// Resolve each component under an already-open directory. A replaced symlink
// must not redirect the preview or staging read to a different tree.
inline bool workingFile(QString root,QString path,QByteArray &bytes) {
  if (!safePath(path)) return false;
  auto parts=path.split('/');
  int fd=::open(QFile::encodeName(root).constData(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
  for (int i=0;fd>=0 && i<parts.size();++i) {
    int child=::openat(fd,QFile::encodeName(parts[i]).constData(),O_NOFOLLOW|O_RDONLY|O_NONBLOCK|O_CLOEXEC|
                       (i+1<parts.size()?O_DIRECTORY:0));
    ::close(fd);
    fd=child;
  }
  if (fd<0) return false;
  struct stat st{};
  QFile file;
  if (::fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size>64*1024*1024 ||
      !file.open(fd,QIODevice::ReadOnly,QFileDevice::AutoCloseHandle)) {::close(fd);return false;}
  bytes=file.read(64*1024*1024+1);
  return file.error()==QFile::NoError && bytes.size()==st.st_size;
}
inline QString resolve(QString root,QString ref,Stop stop) {
  static const QRegularExpression valid("^[A-Za-z0-9_][A-Za-z0-9_./~^-]{0,200}$");
  QByteArray result;
  if (!valid.match(ref).hasMatch() || !run(root,{"rev-parse","--verify",ref+"^{commit}"},result,stop)) return {};
  const auto hash=QString::fromLatin1(result.trimmed());
  static const QRegularExpression oid("^[0-9a-f]{40}([0-9a-f]{24})?$");
  return oid.match(hash).hasMatch()?hash:QString();
}
inline Plan changes(QString directory,QString from,QString to,QStringList excluded,Stop stop) {
  Plan result;
  result.error=FscText::tr("Cannot read this repository, commit or file. Check the selection and limits.");
  QByteArray raw;
  if (!run(directory,{"rev-parse","--show-toplevel"},raw,stop) || !raw.endsWith('\n')) return result;
  raw.chop(1);
  result.root=QFile::decodeName(raw);
  if (!safeConfig(result.root,stop)) return result;
  result.base=resolve(result.root,from,stop);
  result.target=resolve(result.root,to,stop);
  if (result.base.isEmpty() || result.target.isEmpty()) return result;
  if (!run(result.root,{"ls-files","-u","-z"},raw,stop)) return result;
  if (!raw.isEmpty()) {result.error=FscText::tr("Resolve Git conflicts before transferring.");return result;}
  auto add=[&](Change item) {
    if (!safePath(item.path) || (!item.prior.isEmpty() && !safePath(item.prior))) return false;
    if (!excluded.isEmpty() && (QDir::match(excluded,item.path) || QDir::match(excluded,QFileInfo(item.path).fileName()))) return true;
    if (item.local) {
      QByteArray bytes;
      if (!workingFile(result.root,item.path,bytes)) return false;
      item.digest=QCryptographicHash::hash(bytes,QCryptographicHash::Sha256);
    }
    result.entries<<item;
    return result.entries.size()<=5000;
  };
  if (!run(result.root,{"diff","--no-ext-diff","--no-textconv","--raw","--no-abbrev","-z","-M",
                        result.base,result.target,"--"},raw,stop)) return result;
  auto fields=raw.split('\0');
  for (int i=0;i<fields.size()-1;) {
    auto header=fields[i++].split(' ');
    if (header.size()!=5 || i>=fields.size()-1 || header[4].isEmpty()) return result;
    Change item;
    item.path=QFile::decodeName(fields[i++]);
    const auto type=header[4][0];
    if (type=='R') {
      if (i>=fields.size()-1) return result;
      item.prior=item.path;
      item.path=QFile::decodeName(fields[i++]);
    }
    item.kind=type=='D'?FscText::tr("Deleted"):type=='A'?FscText::tr("New"):
              type=='R'?FscText::tr("Renamed"):FscText::tr("Modified");
    if (header[1]=="100644" || header[1]=="100755") item.oid=QString::fromLatin1(header[3]);
    else if (type!='D') item.kind=FscText::tr("Link or submodule skipped");
    if (!add(item)) return result;
  }
  if (!run(result.root,{"diff","--no-ext-diff","--no-textconv","--no-renames","--name-only","-z",
                        "--diff-filter=AMT",result.target,"--"},raw,stop)) return result;
  auto local=raw.split('\0');
  if (!run(result.root,{"ls-files","--others","--exclude-standard","-z"},raw,stop)) return result;
  local+=raw.split('\0');
  QSet<QString> done;
  for (const auto &entry:local) {
    if (*stop) return result;
    auto path=QFile::decodeName(entry);
    if (path.isEmpty() || done.contains(path)) continue;
    done.insert(path);
    if (!safePath(path)) return result;
    auto info=QFileInfo(QDir(result.root).filePath(path));
    if (info.isDir() || info.isSymLink()) continue;
    if (!add({path,{},FscText::tr("Working copy"),{},{},true})) return result;
  }
  result.error.clear();
  return result;
}
inline Plan stage(Plan plan,QString from,QString to,Stop stop) {
  plan.error=FscText::tr("Source changed or unavailable. Review the selection again.");
  QByteArray raw;
  if (!safeConfig(plan.root,stop) || resolve(plan.root,from,stop)!=plan.base || resolve(plan.root,to,stop)!=plan.target ||
      !run(plan.root,{"ls-files","-u","-z"},raw,stop) || !raw.isEmpty()) return plan;
  plan.stage=std::make_shared<QTemporaryDir>();
  if (!plan.stage->isValid()) return plan;
  qint64 total=0;
  QSet<QString> targets;
  for (const auto &entry:plan.entries) {
    if (*stop || !safePath(entry.path)) return plan;
    auto key=entry.path.normalized(QString::NormalizationForm_C).toCaseFolded();
    if (targets.contains(key)) return plan;
    targets.insert(key);
    QByteArray bytes;
    if (entry.local) {
      if (!workingFile(plan.root,entry.path,bytes) || QCryptographicHash::hash(bytes,QCryptographicHash::Sha256)!=entry.digest) return plan;
    } else if (entry.oid.isEmpty() || !run(plan.root,{"cat-file","blob",entry.oid},bytes,stop)) return plan;
    total+=bytes.size();
    if (total>512*1024*1024) return plan;
    QFile f(plan.stage->filePath(entry.path));
    if (!QDir().mkpath(QFileInfo(f).absolutePath()) || !f.open(QIODevice::NewOnly|QIODevice::WriteOnly) ||
        f.write(bytes)!=bytes.size() || !f.flush()) return plan;
    auto top=plan.stage->filePath(entry.path.section('/',0,0));
    if (!plan.paths.contains(top)) plan.paths<<top;
  }
  if (resolve(plan.root,from,stop)!=plan.base || resolve(plan.root,to,stop)!=plan.target) return plan;
  for (const auto &entry:plan.entries) if (entry.local) {
    QByteArray bytes;
    if (*stop || !workingFile(plan.root,entry.path,bytes) ||
        QCryptographicHash::hash(bytes,QCryptographicHash::Sha256)!=entry.digest) return plan;
  }
  plan.error.clear();
  return plan;
}
inline Plan background(QWidget *parent,std::function<Plan(Stop)> load) {
  auto stop=std::make_shared<std::atomic_bool>(false);
  auto task=std::make_shared<std::packaged_task<Plan()>>([load,stop]{return load(stop);});
  auto result=task->get_future();
  QProgressDialog progress(FscText::tr("Reading Git changes…"),FscText::tr("Cancel"),0,0,parent);
  progress.setWindowModality(Qt::WindowModal);
  QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,&progress,[&]{
    if (result.wait_for(std::chrono::milliseconds(0))==std::future_status::ready) progress.accept();
  });
  QThreadPool::globalInstance()->start([task]{(*task)();});
  timer.start(60);
  if (progress.exec()!=QDialog::Accepted) {*stop=true;return {{},{},{},FscText::tr("Cancelled")};}
  return result.get();
}
class Transfer final:public QDialog {
  QString directory;
  QDialogButtonBox *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
public:
  QLineEdit *from=new QLineEdit("HEAD~1"),*to=new QLineEdit("HEAD"),*exclude=new QLineEdit;
  QLabel *info=new QLabel;
  QTreeWidget *tree=new QTreeWidget;
  QPushButton *preview=new QPushButton(FscText::tr("Preview"));
  QPushButton *send=buttons->addButton(FscText::tr("Upload selected"),QDialogButtonBox::AcceptRole);
  Plan plan;
  Transfer(QWidget *parent,QString root,QString destination):QDialog(parent),directory(root) {
    resize(840,540);
    setWindowTitle(FscText::tr("Upload Git changes"));
    auto *layout=new QVBoxLayout(this);
    auto *target=new QLabel(destination);
    target->setTextFormat(Qt::PlainText);
    target->setWordWrap(true);
    layout->addWidget(target);
    auto *form=new QFormLayout;
    form->addRow(FscText::tr("Base commit"),from);
    form->addRow(FscText::tr("Target commit"),to);
    form->addRow(FscText::tr("Exclude patterns (;)"),exclude);
    layout->addLayout(form);
    layout->addWidget(preview);
    info->setTextFormat(Qt::PlainText);
    info->setWordWrap(true);
    info->setMinimumHeight(4*info->fontMetrics().lineSpacing());
    info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(info);
    tree->setHeaderLabels({FscText::tr("Change"),FscText::tr("Path"),FscText::tr("Previous path")});
    tree->setRootIsDecorated(false);
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    layout->addWidget(tree);
    layout->addWidget(new QLabel(FscText::tr("Old paths are never deleted. Select a working copy explicitly.")));
    layout->addWidget(buttons);
    send->setEnabled(false);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    for (auto *field:{from,to,exclude}) connect(field,&QLineEdit::textChanged,this,[this]{
      tree->clear();info->clear();send->setEnabled(false);
    });
    connect(preview,&QPushButton::clicked,this,[this]{
      tree->clear();
      send->setEnabled(false);
      auto masks=exclude->text().split(';',Qt::SkipEmptyParts);
      for (auto &mask:masks) mask=mask.trimmed();
      plan=background(this,[root=directory,a=from->text(),b=to->text(),skip=masks](Stop stop){
        return changes(root,a,b,skip,stop);
      });
      if (!plan.error.isEmpty()) {info->setText(plan.error);return;}
      info->setText(plan.root+"\n"+plan.base+" → "+plan.target);
      for (const auto &item:plan.entries) {
        auto *row=new QTreeWidgetItem(tree,{item.kind,item.path,item.prior});
        if (item.oid.isEmpty() && !item.local) row->setDisabled(true);
        else row->setCheckState(0,item.local?Qt::Unchecked:Qt::Checked);
      }
      send->setEnabled(!plan.entries.empty());
    });
    connect(send,&QPushButton::clicked,this,[this]{
      Plan choice=plan;
      choice.entries.clear();
      for (int i=0;i<tree->topLevelItemCount();++i)
        if (tree->topLevelItem(i)->checkState(0)==Qt::Checked) choice.entries.append(plan.entries[i]);
      if (choice.entries.isEmpty()) return;
      auto ready=background(this,[choice,a=from->text(),b=to->text()](Stop stop){return stage(choice,a,b,stop);});
      if (!ready.error.isEmpty()) {info->setText(ready.error);send->setEnabled(false);return;}
      plan=std::move(ready);
      accept();
    });
    connect(tree,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem *item,int){
      if (item->checkState(0)!=Qt::Checked) return;
      for (auto *other:tree->findItems(item->text(1),Qt::MatchExactly,1))
        if (other!=item && !other->isDisabled()) other->setCheckState(0,Qt::Unchecked);
    });
  }
};
}
