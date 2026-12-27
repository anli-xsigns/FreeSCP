#pragma once
#include "deletionreview.h"
#include "protectedpaths.h"
#include "propsdialog.h"
#include "localops.h"
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QTreeWidget>
#include <QFormLayout>
#include <QTabWidget>
#include <QLineEdit>
#include <QCheckBox>
#include <QPushButton>
#include <fcntl.h>
#include <unistd.h>

namespace batchProps {
struct Rule {
  int add=0,remove=0;
  QString owner,group;
  QDateTime time;
};
struct Fields {
  QLineEdit *add=nullptr,*remove=nullptr,*owner=nullptr,*group=nullptr;
  QCheckBox *change=nullptr;
  QDateTimeEdit *time=nullptr;
  QWidget *page(const PropsRequest &rq,QString prefix) {
    auto *widget=new QWidget;
    auto *form=new QFormLayout(widget);
    auto field=[&](QString name,QString label) {
      auto *edit=new QLineEdit;
      edit->setObjectName(prefix+name);
      edit->setPlaceholderText(FscText::tr("Unchanged"));
      form->addRow(label,edit);
      return edit;
    };
    if (rq.canChangeRights) {
      add=field("Add",FscText::tr("Set bits (octal)"));
      remove=field("Remove",FscText::tr("Clear bits (octal)"));
    }
    if (rq.canChangeOwner) owner=field("Owner",FscText::tr("Owner"));
    if (rq.canChangeGroup) group=field("Group",FscText::tr("Group"));
    if (rq.canChangeTime) {
      change=new QCheckBox(FscText::tr("Change modification time"));
      time=new QDateTimeEdit(QDateTime::currentDateTime());
      time->setDisplayFormat("yyyy-MM-dd HH:mm:ss");
      time->setEnabled(false);
      QObject::connect(change,&QCheckBox::toggled,time,&QWidget::setEnabled);
      form->addRow(change,time);
    }
    return widget;
  }
  bool read(Rule &rule) const {
    auto value=[](QLineEdit *e){return e?e->text().trimmed():QString();};
    auto mask=[&](QLineEdit *e) {
      const auto text=value(e);
      if (text.isEmpty()) return 0;
      return panellogic::validOctal(text.toStdString())?text.toInt(nullptr,8):-1;
    };
    rule={mask(add),mask(remove),value(owner),value(group),
          change && change->isChecked()?time->dateTime():QDateTime()};
    return rule.add>=0 && rule.remove>=0 && !(rule.add & rule.remove);
  }
};
struct State {
  bool folder=false;
  int mode=-1;
  QString owner,group;
  qint64 modified=0;
  bool precise=true;
  QString text() const {
    return (mode<0?QString("?"):QString::number(mode,8).rightJustified(4,'0'))+
      " · "+owner+" / "+group+" · "+(modified?QDateTime::fromSecsSinceEpoch(modified).toString(Qt::ISODate):"?");
  }
  bool operator==(const State &b) const {
    return folder==b.folder && mode==b.mode && owner==b.owner && group==b.group && modified==b.modified;
  }
};
inline QString inspect(const QString &path,int session,State &state) {
  const auto raw=path.toStdString();
  if (session && session!=engine::activeSessionId()) return FscText::tr("Disconnected");
  if (!protectedPaths::unambiguous(session,path)) return FscText::tr("Link or inaccessible path");
  if (session) {
    engine::DirEntry e;
    std::string error;
    const auto meta=transfer::inspectPath(path,true,error,nullptr,&e);
    if (!error.empty() || !meta.exists || meta.link) return FscText::tr("Link or inaccessible path");
    const auto wall=QDateTime::fromSecsSinceEpoch(panellogic::wallSecondsSince1970(e.mtimeSecs),QTimeZone::utc());
    state={e.isDir,panellogic::octalFromRights(e.rights),QString::fromStdString(e.ownerName),
           QString::fromStdString(e.groupName),
           e.mtimeSecs?QDateTime(wall.date(),wall.time()).toSecsSinceEpoch():0,e.mtimeHasSeconds};
  } else {
    LocalFileInfo info;
    struct stat st{};
    if (::lstat(raw.c_str(),&st) || (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) ||
        !localFileInfo(path,info)) return FscText::tr("Link or inaccessible path");
    state={bool(S_ISDIR(st.st_mode)),info.mode,info.owner,info.group,st.st_mtime};
    if (geteuid()!=0 && geteuid()!=st.st_uid) return FscText::tr("Permission denied");
  }
  return writeGuard::allow(session,raw)?QString():FscText::tr("Write blocked by directory protection");
}
struct Row {
  QString path;
  State before,after;
  QString exclusion;
  bool apply(int session) const {
    State current;
    if (!inspect(path,session,current).isEmpty() || !(before==current)) return false;
    const auto raw=path.toStdString();
    if (session) {
      engine::RemoteProps props;
      props.setRights=before.mode!=after.mode;
      props.octal=QString::number(after.mode,8).rightJustified(4,'0').toStdString();
      props.setOwner=before.owner!=after.owner;
      props.owner=after.owner.toStdString();
      props.setGroup=before.group!=after.group;
      props.group=after.group.toStdString();
      props.setTime=before.modified!=after.modified;
      props.modified=after.modified;
      if (!engine::remoteSetProperties(raw,props)) return false;
      if (props.setTime || props.setRights) {
        State verified;
        if (!inspect(path,session,verified).isEmpty()) return false;
        if (props.setRights && verified.mode!=after.mode) return false;
        if (props.setTime && qAbs(verified.modified-after.modified)>=(verified.precise?1:60)) return false;
      }
      return true;
    }
    QString error;
    if (before.mode!=after.mode && !localChmod(path,after.mode,&error)) return false;
    if (before.modified!=after.modified) {
      const timespec times[]={{0,UTIME_OMIT},{time_t(after.modified),0}};
      if (::utimensat(AT_FDCWD,raw.c_str(),times,AT_SYMLINK_NOFOLLOW)) return false;
    }
    return true;
  }
};
inline void run(QWidget *parent,const PropsRequest &rq,const PropsResult &initial,int session,
                std::function<void(QString,QString)> log) {
  Rule rules[2];
  bool recursive=initial.recursive;
  if (initial.batch) {
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("Batch rules…"));
    auto *layout=new QVBoxLayout(&dialog);
    auto *tabs=new QTabWidget;
    layout->addWidget(tabs);
    Fields fields[2];
    tabs->addTab(fields[0].page(rq,"file"),FscText::tr("Files"));
    if (rq.anyDirectory) tabs->addTab(fields[1].page(rq,"folder"),FscText::tr("Folders"));
    auto *nested=new QCheckBox(FscText::tr("Include subfolders"));
    nested->setObjectName("nested");
    nested->setVisible(rq.anyDirectory);
    layout->addWidget(nested);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    buttons->button(QDialogButtonBox::Ok)->setText(FscText::tr("Preview"));
    layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,[&]{
      if (fields[0].read(rules[0]) && fields[1].read(rules[1])) dialog.accept();
      else QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Enter non-overlapping octal masks."));
    });
    if (dialog.exec()!=QDialog::Accepted) return;
    recursive=nested->isChecked();
  } else {
    for (auto &rule:rules) {
      if (initial.rightsChanged) {
        rule.add=initial.octal.toInt(nullptr,8);
        if (&rule==&rules[1] && initial.addXToDirs) rule.add|=(rule.add&0444)>>2;
        rule.remove=07777 & ~rule.add;
      }
      if (initial.timeChanged) rule.time=initial.modified;
      if (initial.ownerChanged) rule.owner=initial.owner;
      if (initial.groupChanged) rule.group=initial.group;
    }
  }
  deletionReview::Targets targets;
  for (const auto &name:rq.names) {
    const auto path=QDir(rq.location).filePath(name);
    if (!protectedPaths::absolute(path) || name.contains('/') || name=="." || name=="..") return;
    targets.append(deletionReview::Target{path,session});
  }
  QStringList paths;
  {
    QProgressDialog progress(FscText::tr("Counting items…"),FscText::tr("Cancel"),0,0,parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(300);
    QElapsedTimer timer;
    timer.start();
    const auto scope=deletionReview::scan(targets,[&]{
      if (timer.elapsed()>50) { timer.restart(); QCoreApplication::processEvents(); }
      return progress.wasCanceled();
    },recursive,true);
    if (scope.cancelled || scope.blocked) return;
    if (scope.incomplete) {
      progress.hide();
      QMessageBox::warning(parent,FscText::tr("Properties"),FscText::tr("Incomplete count. Some items could not be inspected."));
      return;
    }
    for (auto i=scope.entries.cbegin();i!=scope.entries.cend();++i)
      paths.prepend(i.key().mid(i.key().indexOf(' ')+1)); // children before parents
  }
  while (!paths.isEmpty()) {
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("Properties"));
    auto *layout=new QVBoxLayout(&dialog);
    auto *tree=new QTreeWidget;
    tree->setObjectName("propertyPlan");
    tree->setHeaderLabels({FscText::tr("Path"),FscText::tr("Current"),FscText::tr("Planned"),FscText::tr("Status")});
    layout->addWidget(tree);
    QList<Row> rows;
    {
      QProgressDialog progress(FscText::tr("Preview"),FscText::tr("Cancel"),0,paths.size(),parent);
      progress.setWindowModality(Qt::WindowModal);
      for (const auto &path:paths) {
        progress.setValue(rows.size());
        if (progress.wasCanceled()) return;
        Row row;
        row.path=path;
        row.exclusion=inspect(path,session,row.before);
        row.after=row.before;
        if (row.exclusion.isEmpty()) {
          const auto &rule=rules[row.before.folder];
          if (rule.add || rule.remove) {
            if (row.before.mode<0) row.exclusion=FscText::tr("Permission denied");
            else row.after.mode=(row.before.mode|rule.add)&~rule.remove;
          }
          if (!rule.owner.isEmpty()) row.after.owner=rule.owner;
          if (!rule.group.isEmpty()) row.after.group=rule.group;
          if (rule.time.isValid()) row.after.modified=rule.time.toSecsSinceEpoch();
          if (row.before==row.after) row.exclusion=FscText::tr("Unchanged");
        }
        auto *item=new QTreeWidgetItem(tree,{path,row.before.text(),row.after.text(),row.exclusion});
        if (row.exclusion.isEmpty()) item->setCheckState(0,Qt::Checked);
        else item->setDisabled(true);
        rows.append(row);
      }
    }
    for (int i=0;i<4;++i) tree->resizeColumnToContents(i);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Apply|QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    QObject::connect(buttons->button(QDialogButtonBox::Apply),&QPushButton::clicked,&dialog,&QDialog::accept);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    dialog.resize(960,460);
    if (dialog.exec()!=QDialog::Accepted) return;
    paths.clear();
    QProgressDialog progress(FscText::tr("Properties"),FscText::tr("Cancel"),0,rows.size(),parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(250);
    for (int i=0;i<rows.size();++i) {
      const auto &row=rows[i];
      progress.setValue(i);
      const bool selected=row.exclusion.isEmpty() && tree->topLevelItem(i)->checkState(0)==Qt::Checked;
      QString status=FscText::tr("Skipped");
      if (selected && !progress.wasCanceled()) {
        if (row.apply(session)) status=FscText::tr("Success");
        else { status=FscText::tr("Failed"); paths.append(row.path); }
      } else if (selected) paths.append(row.path);
      log(row.path,status);
    }
    progress.hide();
    if (paths.isEmpty() || QMessageBox::question(parent,FscText::tr("Properties"),
         FscText::tr("Review %1 unfinished items again?").arg(paths.size()),
         QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
  }
}
}
