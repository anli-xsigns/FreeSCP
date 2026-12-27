#pragma once
#include "deployment.h"
#include "gittransfer.h"
#include "editguard.h"
#include "deletionreview.h"
#include <QPlainTextEdit>
#include <QTextBlock>
#include <QSplitter>
#include <QScrollBar>
#include <QRegularExpression>
#include <QScopeGuard>
#include <filesystem>

namespace deployment {
enum class Kind { Added,Changed,Same,Excluded,Conflict,Remote };
inline QString kindName(Kind k) {
  switch (k) {
    case Kind::Added:return FscText::tr("New");
    case Kind::Changed:return FscText::tr("Modified");
    case Kind::Same:return FscText::tr("Unchanged");
    case Kind::Excluded:return FscText::tr("Excluded");
    case Kind::Remote:return FscText::tr("Only on target");
    default:return FscText::tr("Conflict");
  }
}
struct File {
  QString path;
  QByteArray source,target;
  QString mode;
  qint64 mtime=0;
  transfer::Metadata local,remote;
  Kind kind=Kind::Conflict;
  bool selectable() const {return kind==Kind::Added || kind==Kind::Changed || kind==Kind::Remote;}
  bool same(const File &other) const {
    return mode==other.mode && mtime==other.mtime && path==other.path && kind==other.kind && local.sameAs(other.local) && remote.sameAs(other.remote) &&
           source==other.source && target==other.target;
  }
};
struct Plan {
  Profile profile;
  int session;
  QList<File> files;
  QString error;
  QString settings;
  bool production;
  bool current() const {
    if (engine::credentialsLocked || session!=engine::activeSessionId() || !engine::editorSftp() ||
        profile.protectedTarget()!=production || !profile.valid()) return false;
    for (const auto &p:read()) if (p.id==profile.id)
      return p.site==profile.site && p.endpoint==profile.endpoint && p.path==profile.path && p.root==profile.root &&
             p.preset==profile.preset && p.exclude==profile.exclude && p.environment==profile.environment && p.backup==profile.backup && p.checks==profile.checks;
    return false;
  }
  bool allowed() const {
    return current() && engine::sessionWriteAllowed() && (!production ||
      (production::marked(profile.site) && production::permitted(profile.site,session)));
  }
};
inline QString stale() {return FscText::tr("Source, destination or protection changed. Review the new state.");}
inline bool readBytes(const QString &path,const transfer::Metadata &meta,QByteArray &bytes) {
  if (meta.size<0 || meta.size>16*1024*1024 || meta.link || meta.folder || !meta.exists) return false;
  if (!meta.size && editguard::version(path,true)!=editguard::digest({})) return false;
  if (meta.size && !engine::readSftpPrefix(path.toStdString(),meta.size,[&](const char *data,size_t n){
        bytes.append(data,qsizetype(n));
      })) return false;
  std::string error;
  return bytes.size()==meta.size && transfer::inspectPath(path,true,error).sameAs(meta) && error.empty();
}
inline Plan scan(const Profile &p,int session,std::function<bool()> stop=[] {return false;}) {
  Plan plan{p,session,{},{},{},p.protectedTarget()};
  plan.error=FscText::tr("Cannot read the complete SFTP project. Check access and size limits.");
  if (!plan.current() || !protectedPaths::unambiguous(true,p.path)) return plan;
  const auto settings=p.preset.isEmpty()?profileTransfers(p.site):loadTransferPresets().value(p.preset).settings;
  plan.settings=QString::fromStdString(settings.fileMask)+":"+QString::number(settings.excludeHidden);
  QStringList patterns=p.exclude.split(';',Qt::SkipEmptyParts);
  for (auto &part:patterns) part=part.trimmed();
  qint64 total=0;
  int count=0;
  std::function<bool(QString,bool,bool,int)> walk;
  walk=[&](QString relative,bool local,bool remote,int depth) {
    if (depth>32 || stop() || engine::activeSessionId()!=session) return false;
    QString left=QDir(p.root).filePath(relative),right=QDir(p.path).filePath(relative);
    QMap<QString,QSet<QString>> names;
    QSet<QString> here,there;
    auto record=[&](const QString &name,bool server) {
      if (!localGit::safePath(name) && name.compare(".git",Qt::CaseInsensitive)!=0) return false;
      if (name.contains('/') || (server?there:here).contains(name) || ++count>10000) return false;
      names[protectedPaths::folded(name)].insert(name);
      (server?there:here).insert(name);
      return true;
    };
    if (local) {
      QFileInfo info(left);
      if (!info.isDir() || info.isSymLink() || !info.isReadable()) return false;
      std::error_code ec;
      std::filesystem::directory_iterator it(left.toStdString(),ec),end;
      while (!ec && it!=end) {
        if (!record(QString::fromStdString(it->path().filename().string()),false)) return false;
        it.increment(ec);
      }
      if (ec) return false;
    }
    if (remote) {
      std::string error;
      for (const auto &entry:engine::listRemoteDir(right.toStdString(),&error,true))
        if (!entry.isParent && !record(QString::fromStdString(entry.name),true)) return false;
      if (!error.empty()) return false;
    }
    for (const auto &group:names) for (const auto &name:group) {
      if (stop() || engine::activeSessionId()!=session) return false;
      File item;
      item.path=relative.isEmpty()?name:relative+"/"+name;
      const auto src=QDir(p.root).filePath(item.path),dst=QDir(p.path).filePath(item.path);
      if (name.compare(".git",Qt::CaseInsensitive)==0 || (settings.excludeHidden && name.startsWith('.')) ||
          (!patterns.empty() && (QDir::match(patterns,name) || QDir::match(patterns,item.path)))) {
        item.kind=Kind::Excluded;plan.files<<item;continue;
      }
      std::string error;
      item.local=transfer::inspectPath(src,false,error);
      engine::DirEntry details;
      if (there.contains(name)) item.remote=transfer::inspectPath(dst,true,error,nullptr,&details);
      auto &a=item.local,&b=item.remote;
      if (group.size()>1 || !error.empty() || a.exists!=here.contains(name) || b.exists!=there.contains(name) ||
          a.link || b.link || a.partial || b.partial || (a.exists && b.exists && a.folder!=b.folder)) {
        plan.files<<item;continue;
      }
      if (!settings.fileMask.empty()) {
        engine::DirEntry e;
        e.name=name.toStdString();e.isDir=a.folder || b.folder;e.size=a.exists?a.size:b.size;
        std::vector<bool> included;
        if (!engine::matchFileMask(settings.fileMask,{e},included,&error) || included.empty()) return false;
        if (!included.front()) {item.kind=Kind::Excluded;plan.files<<item;continue;}
      }
      if (a.folder || b.folder) {
        if (!walk(item.path,a.exists,b.exists,depth+1)) return false;
        continue;
      }
      if (a.size>16*1024*1024 || b.size>16*1024*1024 ||
          (a.exists && (!QFileInfo(src).isFile() || !localGit::workingFile(p.root,item.path,item.source))) ||
          (b.exists && !readBytes(dst,b,item.target))) {
        item.source.clear();item.target.clear();plan.files<<item;continue;
      }
      total+=item.source.size()+item.target.size();
      if (total>128*1024*1024) return false;
      item.kind=!a.exists?Kind::Remote:!b.exists?Kind::Added:item.source==item.target?Kind::Same:Kind::Changed;
      if (item.selectable() && (!protectedPaths::check(true,dst.toStdString()) ||
          !protectedPaths::unambiguous(true,dst))) item.kind=Kind::Conflict;
      if (p.backupEnabled() && item.selectable() && b.exists) {
        item.mode=QString::fromStdString(engine::remoteFileOctal(dst.toStdString()));
        item.mtime=details.mtimeSecs;
        if (!QRegularExpression("^[0-7]{3,4}$").match(item.mode).hasMatch() || !item.mtime) item.kind=Kind::Conflict;
      }
      plan.files<<item;
    }
    return true;
  };
  if (walk({},true,true,0) && plan.current()) plan.error.clear();
  return plan;
}

inline bool sourceCurrent(const Plan &plan,const File &item) {
  if (!plan.allowed() || !item.selectable()) return false;
  auto src=QDir(plan.profile.root).filePath(item.path),dst=QDir(plan.profile.path).filePath(item.path);
  if (!protectedPaths::unambiguous(false,src) || !writeGuard::allow(true,dst.toStdString()) || !protectedPaths::unambiguous(true,dst)) return false;
  std::string error;
  QByteArray data;
  if (!transfer::inspectPath(src,false,error).sameAs(item.local) ||
      (item.local.exists && (!localGit::workingFile(plan.profile.root,item.path,data) || data!=item.source))) return false;
  return error.empty();
}
inline bool unchanged(const Plan &plan,const File &item) {
  if (!sourceCurrent(plan,item)) return false;
  auto dst=QDir(plan.profile.path).filePath(item.path);
  std::string error;
  QByteArray data;
  engine::DirEntry details;
  return transfer::inspectPath(dst,true,error,nullptr,&details).sameAs(item.remote) &&
         (item.mode.isEmpty() || (item.mtime==details.mtimeSecs && item.mode.toStdString()==engine::remoteFileOctal(dst.toStdString()))) && error.empty() &&
         (!item.remote.exists || (readBytes(dst,item.remote,data) && data==item.target));
}
inline bool parents(const Plan &plan,const File &file) {
  auto dir=plan.profile.path;
  auto parts=file.path.split('/');
  parts.removeLast();
  for (auto name:parts) {
    std::string error;
    auto next=QDir(dir).filePath(name);
    auto m=transfer::inspectPath(next,true,error);
    if (!error.empty() || m.link || (m.exists && !m.folder)) return false;
    if (!m.exists) {
      if (!plan.allowed() || !writeGuard::allow(true,next.toStdString())) return false;
      engine::listRemoteDir(dir.toStdString(),&error);
      if (!error.empty() || !engine::remoteMakeDir(name.toStdString(),&error)) return false;
    }
    dir=next;
  }
  return true;
}
}
#include "deploybackup.h"
#include "deploycommands.h"
#include "deployhistory.h"
namespace deployment {
inline QString verify(const Plan &plan,history::Record &log) {
  const auto &checks=plan.profile.checks;
  if (checks.empty()) return {};
  QStringList report;
  bool passed=true;
  auto note=[&](QString name,QString error) {
    report<<history::now()+" · "+name+" · "+(error.isEmpty()?FscText::tr("OK"):error);
    if (!log.update("checks",report) || !error.isEmpty()) passed=false;
  };
  for (const auto &item:checks.entries()) {
    if (!plan.current()) return stale();
    auto dst=QDir(plan.profile.path).filePath(item.first);
    std::string error;
    if (!protectedPaths::unambiguous(true,dst)) {note(item.first,FscText::tr("Cannot verify file"));continue;}
    auto meta=transfer::inspectPath(dst,true,error);
    QString result;
    if (!error.empty() || meta.folder || meta.link) result=FscText::tr("Cannot verify file");
    else if (!meta.exists) result=FscText::tr("Missing file");
    else if (!item.second.isEmpty()) {
      auto hash=editguard::version(dst,true);
      if (hash.size()!=64) result=FscText::tr("Cannot verify file");
      else if (hash!=item.second.toLatin1()) result=FscText::tr("Checksum mismatch");
    }
    note(item.first+(item.second.isEmpty()?QString():" · SHA-256"),result);
  }
  if (!checks.url.isEmpty()) {
    if (!plan.current()) return stale();
    note("HEAD "+QUrl(checks.url).host()+" · "+QString::number(checks.status),checks.http());
  }
  if (!passed) return FscText::tr("Deployment checks failed.")+"\n"+report.join("\n");
  return {};
}
inline QString execute(const Plan &plan,const QList<File> &selected,QStringList &completed,
                       const hooks::Steps &steps={},QWidget *parent=nullptr,std::function<void()> concurrent={},bool whole=false) {
  history::Record log(plan.profile,history::changes(selected));
  if (log.db.status()!=QSettings::NoError) return FscText::tr("Cannot write deployment history.");
  for (const auto &step:steps) log.update(step.after?"after":"before",FscText::tr("Pending"));
  if (!plan.error.isEmpty() || selected.empty() || !plan.allowed()) return stale();
  auto consistent=[&] {
    auto fresh=scan(plan.profile,plan.session);
    if (!fresh.error.isEmpty() || fresh.settings!=plan.settings) return false;
    QHash<QString,const File*> byName;
    for (const auto &file:std::as_const(fresh.files)) byName.insert(file.path,&file);
    if ((whole || !steps.empty()) && fresh.files.size()!=plan.files.size()) return false;
    for (const auto &item:(steps.empty() && !whole?selected:plan.files)) {
      const auto *current=byName.value(item.path);
      if (!current || !current->same(item)) return false;
    }
    return true;
  };
  for (const auto &item:selected) if (!item.selectable()) return stale();
  if (!consistent()) return stale();
  backup::Run run;
  auto failed=FscText::tr("Backup verification failed. Deployment stopped.");
  if (!run.save(plan,selected)) return failed;
  if (!run.id.isEmpty() && !log.update("backup",run.id)) return failed;
  auto commandsFor=[&](bool after) {
    if (std::none_of(steps.begin(),steps.end(),[&](const hooks::Step &s){return s.after==after;})) return true;
    auto field=after?"after":"before";
    if (!log.update(field,FscText::tr("Unknown"))) return false;
    if (!hooks::run(steps,after,plan,parent)) {log.outcome=history::Unknown;return false;}
    return log.update(field,FscText::tr("Completed"));
  };
  if (!run.id.isEmpty() && !consistent()) return stale();
  if (!commandsFor(false))
    return FscText::tr("Pre-deployment command stopped or outcome unknown. No transfer started.");
  if (!steps.empty() && !consistent()) return stale();
  const auto prior=engine::remoteCurrentDir();
  auto restore=qScopeGuard([&]{if (engine::activeSessionId()==plan.session) engine::listRemoteDir(prior);});
  QTemporaryDir staging;
  if (!staging.isValid()) return FscText::tr("Temporary folder unavailable");
  for (const auto &item:selected) {
    const auto target=QDir(plan.profile.path).filePath(item.path);
    std::string error;
    if (!sourceCurrent(plan,item) || !parents(plan,item) || !unchanged(plan,item)) return stale()+"\n"+item.path;
    bool ok=false;
    if (item.kind==Kind::Remote) {
      ok=engine::removeSftpEntry(plan.session,target.toStdString(),false);
    } else {
      QFile local(staging.filePath("payload"));
      if (!local.open(QIODevice::WriteOnly|QIODevice::Truncate) || local.write(item.source)!=item.source.size() || !local.flush())
        return FscText::tr("Cannot write temporary file.");
      local.close();
      auto expected=item.remote.exists?editguard::digest(item.target):QByteArray("missing");
      ok=editguard::upload(local.fileName(),target,expected,error,[&]{return !plan.allowed();},
        [&](QString path){return editguard::version(path,true)==editguard::digest(item.source);},
        std::exchange(concurrent,{}));
    }
    if (!ok || editguard::version(target,true)!=(item.kind==Kind::Remote?QByteArray("missing"):editguard::digest(item.source))) {
      log.outcome=completed.empty()?history::Unknown:history::Partial;
      return FscText::tr("Deployment stopped. Check the target before continuing.")+"\n"+item.path;
    }
    completed<<item.path;
    log.verified();
    if (!run.record(completed.size(),completed.size()==selected.size(),target,item.kind==Kind::Remote)) return failed;
  }
  if (!commandsFor(true))
    return FscText::tr("Files verified. Post-deployment command stopped or outcome unknown. Check before retrying.");
  auto checks=verify(plan,log);
  if (!checks.isEmpty()) return checks;
  log.outcome=history::Complete;
  if (!run.id.isEmpty()) backup::expire(plan.profile);
  return {};
}

}
#include "deployrollback.h"
namespace deployment {
class Preview final:public QDialog {
  Plan plan;
  QLabel *summary=new QLabel;
  QLabel *result=new QLabel;
  QPushButton *compare=new QPushButton(FscText::tr("Compare"));
  QPushButton *apply=new QPushButton(FscText::tr("Deploy selected"));
  bool applied=false;
  hooks::Picker *picker=new hooks::Picker;
  void totals() {
    qint64 size=0,original=0;
    int count=0,deletions=0;
    for (int i=0;i<tree->topLevelItemCount();++i) if (tree->topLevelItem(i)->checkState(0)==Qt::Checked) {
      auto &file=plan.files[i];
      ++count;
      original+=file.target.size();
      if (file.kind==Kind::Remote) ++deletions;
      else size+=file.source.size();
    }
    summary->setText(FscText::tr("Selected: %1 · Upload: %2 · Delete: %3").arg(count).arg(QLocale().formattedDataSize(size)).arg(deletions));
    if (plan.profile.backupEnabled()) summary->setText(summary->text()+"\n"+
      FscText::tr("Local backup · about %1 · 30 days after completion · unencrypted").arg(
        QLocale().formattedDataSize(backup::estimate(count,original)))+"\n"+backup::root());
    apply->setEnabled(!applied && count && plan.error.isEmpty() && plan.allowed());
  }
  void difference() {
    const int i=tree->indexOfTopLevelItem(tree->currentItem());
    if (i<0) return;
    const auto &item=plan.files[i];
    if (item.kind!=Kind::Changed) return;
    QDialog dialog(this);
    dialog.setWindowTitle(item.path);
    dialog.resize(920,540);
    auto *layout=new QVBoxLayout(&dialog);
    auto *split=new QSplitter;
    layout->addWidget(split);
    QPlainTextEdit *previous=nullptr;
    for (bool local:{true,false}) {
      auto bytes=local?item.source:item.target;
      auto text=QString::fromUtf8(bytes);
      if (bytes.size()>512*1024 || bytes.contains('\0') || text.toUtf8()!=bytes) {
        result->setText(FscText::tr("Comparison requires UTF-8 text up to 512 KiB."));return;
      }
      auto *pane=new QWidget;
      auto *column=new QVBoxLayout(pane);
      column->addWidget(new QLabel(local?FscText::tr("Working copy"):FscText::tr("Target")));
      auto *edit=new QPlainTextEdit(text);
      edit->setReadOnly(true);
      edit->setLineWrapMode(QPlainTextEdit::NoWrap);
      column->addWidget(edit);
      split->addWidget(pane);
      if (previous) {
        auto *a=previous->verticalScrollBar(),*b=edit->verticalScrollBar();
        connect(a,&QScrollBar::valueChanged,b,&QScrollBar::setValue);
        connect(b,&QScrollBar::valueChanged,a,&QScrollBar::setValue);
        const auto left=previous->toPlainText().split('\n'),right=edit->toPlainText().split('\n');
        for (auto *view:{previous,edit}) {
          QList<QTextEdit::ExtraSelection> marks;
          for (int n=0;n<view->document()->blockCount() && n<10000;++n) if (left.value(n)!=right.value(n)) {
            QTextEdit::ExtraSelection mark;
            mark.cursor=QTextCursor(view->document()->findBlockByNumber(n));
            mark.format.setProperty(QTextFormat::FullWidthSelection,true);
            mark.format.setBackground(view->palette().alternateBase());
            mark.format.setFontWeight(QFont::Bold);
            marks<<mark;
          }
          view->setExtraSelections(marks);
        }
      }
      previous=edit;
    }
    dialog.exec();
  }
public:
  QTreeWidget *tree=new QTreeWidget;
  Preview(QWidget *parent,const Profile &profile,int id):QDialog(parent),plan{profile,id} {
    resize(830,510);
    setWindowTitle(FscText::tr("Deployment preview"));
    auto *layout=new QVBoxLayout(this);
    auto *header=new QLabel(profile.summary()+"\n"+FscText::tr("Working copy")+" · SFTP · "+
      FscText::tr("Binary uploads, new files 0600. Only file filters from the preset apply."));
    for (auto *label:{header,result,summary}) {
      label->setTextFormat(Qt::PlainText);
      label->setWordWrap(true);
    }
    layout->addWidget(header);
    if (!profile.checks.empty()) {
      auto *list=new QPlainTextEdit(profile.checks.summary());
      list->setReadOnly(true);
      list->setMaximumHeight(95);
      layout->addWidget(list);
      auto *again=new QPushButton(FscText::tr("Recheck only"));
      layout->addWidget(again,0,Qt::AlignLeft);
      again->setAutoDefault(false);
      connect(again,&QPushButton::clicked,this,[this] {
        if (!plan.current()) {result->setText(stale());return;}
        history::Record log(plan.profile,{FscText::tr("Recheck only")});
        auto error=verify(plan,log);
        if (error.isEmpty()) log.outcome=history::Complete;
        result->setText(error.isEmpty()?FscText::tr("OK"):error);
      });
    }
    tree->setRootIsDecorated(false);
    tree->setAlternatingRowColors(true);
    tree->setHeaderLabels({FscText::tr("Change"),FscText::tr("Path"),FscText::tr("Working copy"),FscText::tr("Target")});
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    tree->header()->setSectionResizeMode(1,QHeaderView::Stretch);
    tree->setTextElideMode(Qt::ElideMiddle);
    layout->addWidget(tree);
    layout->addWidget(picker);
    layout->addWidget(summary);
    layout->addWidget(result);
    auto *rollback=new QPushButton(FscText::tr("Restore a deployment…"));
    rollback->setAutoDefault(false);
    layout->addWidget(rollback,0,Qt::AlignLeft);
    connect(rollback,&QPushButton::clicked,this,[this] {
      if (!plan.allowed()) {reload();return;}
      Restore dialog(this,plan);
      dialog.exec();
      reload();
    });
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    auto *refresh=buttons->addButton(FscText::tr("Refresh"),QDialogButtonBox::ActionRole);
    buttons->addButton(compare,QDialogButtonBox::ActionRole);
    buttons->addButton(apply,QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    apply->setObjectName("deploy");
    compare->setObjectName("compareFiles");
    refresh->setObjectName("refreshPreview");
    summary->setObjectName("deployTotals");
    result->setObjectName("deployResult");
    for (auto *b:{apply,compare,refresh}) b->setAutoDefault(false);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(refresh,&QPushButton::clicked,this,[this]{reload();});
    connect(tree,&QTreeWidget::itemChanged,this,[this]{totals();});
    connect(tree,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *item){
      auto i=tree->indexOfTopLevelItem(item);
      compare->setEnabled(i>=0 && plan.files[i].kind==Kind::Changed);
    });
    connect(compare,&QPushButton::clicked,this,[this]{difference();});
    connect(apply,&QPushButton::clicked,this,[this]{
      QList<File> selected;
      deletionReview::Targets removed;
      QStringList names;
      for (int i=0;i<tree->topLevelItemCount();++i) if (tree->topLevelItem(i)->checkState(0)==Qt::Checked) {
        const auto &file=plan.files[i];
        if (!file.selectable()) return;
        selected<<file;
        if (file.kind==Kind::Remote) {
          removed.append({QDir(plan.profile.path).filePath(file.path),plan.session});
          names<<file.path;
        }
      }
      if (selected.isEmpty() || !plan.allowed() || applied) return;
      auto confirm=[&](QString prompt) {
        QMessageBox box(QMessageBox::Warning,windowTitle(),plan.profile.summary()+"\n"+prompt,
                        QMessageBox::Ok|QMessageBox::Cancel,this);
        box.setTextFormat(Qt::PlainText);
        box.setDefaultButton(QMessageBox::Cancel);
        return box.exec()==QMessageBox::Ok;
      };
      auto cancelled=[&] {
        history::Record log(plan.profile,history::changes(selected));
        log.outcome=history::Cancelled;
      };
      if (!confirm(summary->text()+"\n"+plan.profile.checks.summary())) return cancelled();
      if (!removed.empty() && (!confirm(FscText::tr("Permanently delete the selected target files?")+"\n"+names.mid(0,12).join("\n")) ||
          !deletionReview::approve(this,removed,windowTitle(),[this]{return plan.allowed();}))) return cancelled();
      auto steps=picker->take();
      if (!steps.empty()) {
        QString text;
        if (!hooks::prepare(steps,plan,selected,text)) {result->setText(FscText::tr("Cannot prepare commands."));return;}
        if (!commands::confirm(this,text,true)) return cancelled();
      }
      applied=true;
      apply->setEnabled(false);
      QStringList completed;
      auto error=execute(plan,selected,completed,steps,this);
      reload();
      result->setText(FscText::tr("Verified changes: %1").arg(completed.size())+"\n"+error+"\n"+result->text());
    });
    reload();
  }
  void reload() {
    QSignalBlocker block(tree);
    tree->clear();
    compare->setEnabled(false);
    applied=false;
    plan=scan(plan.profile,plan.session);
    if (plan.error.isEmpty()) for (const auto &item:plan.files) {
      auto *row=new QTreeWidgetItem(tree,{kindName(item.kind),item.path,
        item.local.exists?QString::number(item.local.size):"—",item.remote.exists?QString::number(item.remote.size):"—"});
      row->setToolTip(1,item.path.toHtmlEscaped());
      if (item.selectable()) row->setCheckState(0,item.kind==Kind::Remote?Qt::Unchecked:Qt::Checked);
      else row->setFlags(row->flags() & ~Qt::ItemIsUserCheckable);
    }
    result->setText(!plan.error.isEmpty()?plan.error:plan.allowed()?QString():FscText::tr("Action blocked. Check the session and write access."));
    totals();
  }
};
}
