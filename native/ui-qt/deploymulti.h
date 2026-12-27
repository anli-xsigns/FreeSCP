#pragma once
#include "deploypreview.h"
#include "transferlimits.h"
#include <QCheckBox>

namespace deployment::multi {
struct Connection {
  QString site,endpoint,server;
  int session;
};
struct Destination {
  Profile profile;
  Connection connection;
  Plan plan;
  QList<File> changes;
  QString status;
  bool success=false;
};
struct Session {
  int prior=engine::activeSessionId();
  explicit Session(int id) {
    auto index=engine::sessionIndex(id);
    if (index>=0) engine::switchSession(index);
  }
  ~Session() {
    auto index=engine::sessionIndex(prior);
    if (index>=0) engine::switchSession(index);
  }
};
inline bool overlap(const Destination &a,const Destination &b) {
  if (a.connection.server!=b.connection.server) return false;
  auto folder=[](QString path) {return protectedPaths::folded(path=="/"?path:path+"/");};
  auto x=folder(a.profile.path),y=folder(b.profile.path);
  return x.startsWith(y) || y.startsWith(x);
}
inline bool prepare(QList<Destination> &batch) {
  QMap<QString,QByteArray> expected;
  qint64 bytes=0;
  for (int i=0;i<batch.size();++i) {
    auto &d=batch[i];
    auto &p=d.profile;
    auto &c=d.connection;
    for (int j=0;j<i;++j) if (overlap(d,batch[j])) return false;
    if (p.root!=batch.first().profile.root || !p.matches(c.site,c.endpoint,c.session)) return false;
    Session session(c.session);
    d.plan=scan(p,c.session);
    d.changes.clear();
    if (!d.plan.error.isEmpty() || !d.plan.allowed()) return false;
    QMap<QString,QByteArray> inventory;
    for (const auto &file:std::as_const(d.plan.files)) {
      if (file.kind==Kind::Conflict) return false;
      bytes+=file.source.size()+file.target.size();
      if (bytes>128*1024*1024) return false;
      if (file.kind==Kind::Excluded || file.kind==Kind::Remote) continue;
      inventory[file.path]=editguard::digest(file.source);
      if (file.selectable()) d.changes<<file;
    }
    if (i && inventory!=expected) return false;
    expected=inventory;
  }
  return !expected.isEmpty();
}
inline int wave(const QList<Destination> &batch,int start,const transfer::Limits &limits,bool parallel) {
  QHash<QString,int> used;
  int n=start;
  while (n<batch.size() && n-start<(parallel?limits.global:1)) {
    auto server=batch[n].connection.server;
    auto max=limits.perServer(server);
    if (max && used.value(server)>=max) break;
    ++used[server];
    ++n;
  }
  return n;
}
inline bool run(QList<Destination> &batch,const transfer::Limits &limits,bool parallel) {
  bool stop=false;
  for (auto &d:batch) {d.status=FscText::tr("Skipped");d.success=false;}
  for (int first=0;!stop && first<batch.size();) {
    const int end=wave(batch,first,limits,parallel);
    int next=first;
    // Only the upload to the temporary sibling runs off-thread. While it
    // is in flight the owner may start the next member of this bounded wave.
    std::function<void()> start=[&] {
      if (stop || next>=end) return;
      auto &d=batch[next++];
      Session session(d.connection.session);
      QStringList done;
      QString error;
      if (!d.plan.allowed()) error=stale();
      else if (d.changes.empty()) {
        auto fresh=scan(d.profile,d.connection.session);
        if (!fresh.error.isEmpty() || fresh.files.size()!=d.plan.files.size()) error=stale();
        else for (int i=0;i<fresh.files.size();++i)
          if (!fresh.files[i].same(d.plan.files[i])) {error=stale();break;}
        history::Record log(d.profile,{});
        if (error.isEmpty()) error=verify(d.plan,log);
        if (error.isEmpty()) log.outcome=history::Complete;
      } else {
        error=execute(d.plan,d.changes,done,{},nullptr,next<end?start:std::function<void()>{},true);
      }
      d.success=error.isEmpty();
      if (!d.success) stop=true;
      d.status=FscText::tr("Verified changes: %1").arg(done.size())+(error.isEmpty()?QString():" · "+error);
    };
    while (!stop && next<end) start();
    first=end;
  }
  return !stop;
}
class Dialog final:public QDialog {
  QList<Destination> available;
  QCheckBox *parallel=new QCheckBox(FscText::tr("Parallel uploads within transfer limits"));
  QLabel *info=new QLabel;
  QPushButton *review=new QPushButton(FscText::tr("Preview"));
  QPushButton *apply=new QPushButton(FscText::tr("Deploy selected"));
  transfer::Limits limits;
  QList<Destination> batch;
  QList<int> selected;
  void reset() {
    batch.clear();
    selected.clear();
    apply->setEnabled(false);
    for (int i=0;i<tree->topLevelItemCount();++i) {
      auto *row=tree->topLevelItem(i);
      qDeleteAll(row->takeChildren());
      row->setText(3,{});
      row->setText(2,available[i].profile.backupEnabled()?FscText::tr("Local backup"):FscText::tr("None"));
    }
    info->setText(FscText::tr("Open the matching SFTP tabs first. Select one project root. No deletions or commands."));
  }
  void preview() {
    reset();
    for (int i=0;i<available.size();++i) if (tree->topLevelItem(i)->checkState(0)==Qt::Checked) {
      batch<<available[i];selected<<i;
    }
    if (batch.empty() || !prepare(batch)) {
      info->setText(FscText::tr("Check access, conflicts, overlapping targets, source filters and size limits."));return;
    }
    for (int i=0;i<batch.size();++i) {
      const auto &d=batch[i];
      auto *row=tree->topLevelItem(selected[i]);
      qint64 bytes=0;
      for (const auto &file:d.changes) {
        new QTreeWidgetItem(row,{file.path,kindName(file.kind),QLocale().formattedDataSize(file.source.size())});
        bytes+=file.target.size();
      }
      if (!d.profile.checks.empty()) for (auto check:d.profile.checks.summary().split('\n',Qt::SkipEmptyParts))
        new QTreeWidgetItem(row,{FscText::tr("Deployment checks"),check});
      row->setText(3,QString::number(d.changes.size()));
      if (d.profile.backupEnabled()) row->setText(2,FscText::tr("Local backup")+"\n"+
          QLocale().formattedDataSize(backup::estimate(d.changes.size(),bytes)));
      row->setExpanded(true);
    }
    info->setText(batch.first().profile.root+"\n"+FscText::tr("Binary uploads. Local backups are unencrypted and kept for 30 days after completion.")+"\n"+backup::root());
    apply->setEnabled(true);
  }
public:
  QTreeWidget *tree=new QTreeWidget;
  Dialog(QWidget *parent,QList<Connection> connections,transfer::Limits caps):QDialog(parent),limits(caps) {
    resize(930,560);
    setWindowTitle(FscText::tr("Deploy to multiple servers"));
    auto *layout=new QVBoxLayout(this);
    tree->setHeaderLabels({FscText::tr("Project"),FscText::tr("Target"),FscText::tr("Local backup"),FscText::tr("Result")});
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    tree->setAlternatingRowColors(true);
    tree->header()->setStretchLastSection(false);
    tree->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    auto profiles=read();
    std::sort(profiles.begin(),profiles.end(),[](const Profile &a,const Profile &b) {
      return std::tie(a.environment,a.name,a.path,a.site)<std::tie(b.environment,b.name,b.path,b.site);
    });
    for (const auto &p:profiles) {
      Connection match{};
      for (const auto &c:connections) if (c.site==p.site && c.endpoint==p.endpoint) {
        match=c;
        if (p.matches(c.site,c.endpoint,c.session)) break;
      }
      const auto title=p.name+"\n"+environments().value(p.environment);
      auto *row=new QTreeWidgetItem(tree,{title,p.resolve().address+"\n"+p.path,
        p.backupEnabled()?FscText::tr("Local backup"):FscText::tr("None")});
      available<<Destination{p,match};
      row->setCheckState(0,Qt::Unchecked);
      if (p.protectedTarget() && p.environment!=2) row->setText(0,row->text(0)+" · "+FscText::tr("Production"));
      if (!p.matches(match.site,match.endpoint,match.session)) {
        row->setDisabled(true);
        row->setText(1,FscText::tr("Locked")+" · "+row->text(1));
      }
    }
    layout->addWidget(tree);
    info->setTextFormat(Qt::PlainText);
    info->setWordWrap(true);
    layout->addWidget(info);
    layout->addWidget(parallel);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    for (auto *b:{review,apply}) {buttons->addButton(b,QDialogButtonBox::ActionRole);b->setAutoDefault(false);}
    layout->addWidget(buttons);
    reset();
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(tree,&QTreeWidget::itemChanged,this,[this](QTreeWidgetItem*,int column){if (!column) reset();});
    connect(review,&QPushButton::clicked,this,[this]{preview();});
    connect(apply,&QPushButton::clicked,this,[this]{
      if (QMessageBox::question(this,windowTitle(),FscText::tr("Deploy to %1 selected targets?").arg(batch.size()),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
      apply->setEnabled(false);
      run(batch,limits,parallel->isChecked());
      QSignalBlocker block(tree);
      for (int i=0;i<batch.size();++i) {
        auto *row=tree->topLevelItem(selected[i]);
        row->setText(3,batch[i].status);
        if (batch[i].success) row->setCheckState(0,Qt::Unchecked);
      }
    });
  }
};
}
