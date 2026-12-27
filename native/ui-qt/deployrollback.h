#pragma once
namespace deployment {
namespace rollback {
inline QString target(const Plan &plan,QJsonObject item) {
  return QDir(plan.profile.path).filePath(item["path"].toString());
}
inline QString original(QJsonObject item) {
  return item["exists"].toBool()?item["mtime"].toString()+":"+item["mode"].toString():"missing";
}
inline bool matches(QString dst,QString stamp,QByteArray digest) {
  return !stamp.isEmpty() && protectedPaths::unambiguous(true,dst) && backup::stamp(dst)==stamp &&
    editguard::version(dst,true)==digest;
}
inline bool restored(QString dst,QJsonObject item) {
  return matches(dst,original(item),item["exists"].toBool()?item["sha256"].toString().toLatin1():QByteArray("missing"));
}
inline bool ready(const Plan &plan,QString id,int index,QJsonObject item) {
  auto key=backup::key(id);
  auto dst=target(plan,item);
  QSettings db;
  return plan.allowed() && !db.value(key+"done/"+QString::number(index)).toBool() &&
         writeGuard::allow(true,dst.toStdString()) &&
         matches(dst,db.value(key+"after/"+QString::number(index)).toString(),item["after"].toString().toLatin1());
}
inline bool restore(const Plan &plan,QString id,int index,QJsonObject item) {
  auto dst=target(plan,item);
  auto current=[&]{return ready(plan,id,index,item);};
  if (!current()) return false;
  if (!item["exists"].toBool()) {
    if (!engine::removeSftpEntry(plan.session,dst.toStdString(),false)) return false;
  } else {
    QTemporaryDir temp;
    if (!temp.isValid()) return false;
    QFile local(temp.filePath("payload"));
    auto bytes=QByteArray::fromBase64(item["data"].toString().toLatin1());
    if (editguard::digest(bytes)!=item["sha256"].toString().toLatin1() ||
        !local.open(QIODevice::WriteOnly) || local.write(bytes)!=bytes.size() || !local.flush()) return false;
    local.close();
    std::string error;
    auto stage=[&](QString path) {
      engine::RemoteProps props;
      props.setRights=props.setTime=true;
      props.octal=item["mode"].toString().toStdString();
      auto wall=QDateTime::fromSecsSinceEpoch(panellogic::wallSecondsSince1970(item["mtime"].toString().toLongLong()),QTimeZone::utc());
      props.modified=QDateTime(wall.date(),wall.time()).toSecsSinceEpoch();
      return current() && engine::remoteSetProperties(path.toStdString(),props) && restored(path,item);
    };
    if (!editguard::upload(local.fileName(),dst,item["after"].toString().toLatin1(),error,[&]{return !current();},stage))
      return false;
  }
  if (!plan.current() || !restored(dst,item)) return false;
  QSettings db;
  db.setValue(backup::key(id)+"done/"+QString::number(index),true);
  db.sync();
  return db.status()==QSettings::NoError;
}
}
class Restore final:public QDialog {
  const Plan &plan;
  QComboBox *runs=new QComboBox;
  QLabel *status=new QLabel;
  QPushButton *apply=new QPushButton(FscText::tr("Restore selected"));
  QJsonArray files;
  QString digest;
  void reload() {
    tree->clear();
    apply->setEnabled(false);
    auto id=runs->currentData().toString();
    QSettings db;
    auto key=backup::key(id);
    digest=db.value(key+"digest").toString();
    files=backup::load(plan.profile,id)["files"].toArray();
    int n=db.value(key+"verified").toInt();
    if (files.isEmpty() || n<=0 || n>files.size() || !plan.allowed()) {
      status->setText(FscText::tr("No verified changes available for this target."));return;
    }
    int pending=0;
    for (int i=0;i<files.size();++i) {
      auto item=files.at(i).toObject();
      bool done=db.value(key+"done/"+QString::number(i)).toBool();
      bool same=done && rollback::restored(rollback::target(plan,item),item);
      bool eligible=i<n && !done && rollback::ready(plan,id,i,item);
      bool remove=!item["exists"].toBool();
      auto label=i>=n?FscText::tr("Not verified"):same?FscText::tr("Restored"):
        !eligible?FscText::tr("Changed or blocked"):remove?FscText::tr("Remove new file"):FscText::tr("Restore");
      auto *row=new QTreeWidgetItem(tree,{label,item["path"].toString()});
      if (eligible) {
        row->setCheckState(0,remove?Qt::Unchecked:Qt::Checked);
        apply->setEnabled(true);
      } else row->setFlags(row->flags()&~Qt::ItemIsUserCheckable);
      if (i<n && !same) ++pending;
    }
    status->setText(FscText::tr("Pending: %1").arg(pending));
  }
  void execute() {
    auto id=runs->currentData().toString();
    QList<int> indices;
    deletionReview::Targets remove;
    QStringList names;
    for (int i=0;i<tree->topLevelItemCount();++i) {
      if (tree->topLevelItem(i)->checkState(0)!=Qt::Checked) continue;
      auto item=files.at(i).toObject();
      indices<<i;
      if (!item["exists"].toBool()) {
        remove.append({rollback::target(plan,item),plan.session});
        names<<item["path"].toString();
      }
    }
    if (indices.empty()) return;
    auto confirm=[&](QString text) {
      QMessageBox box(QMessageBox::Warning,windowTitle(),text,QMessageBox::Ok|QMessageBox::Cancel,this);
      box.setTextFormat(Qt::PlainText);
      box.setDefaultButton(QMessageBox::Cancel);
      return box.exec()==QMessageBox::Ok;
    };
    if (!confirm(plan.profile.summary()+"\n"+runs->currentText()+"\n"+FscText::tr("Restore selected"))) return;
    if (!remove.empty() && (!confirm(FscText::tr("Permanently delete the selected target files?")+"\n"+names.mid(0,12).join("\n")) ||
        !deletionReview::approve(this,remove,windowTitle(),[this]{return plan.allowed();}))) return;
    QSettings db;
    auto key=backup::key(id);
    if (db.value(key+"digest").toString()!=digest || backup::load(plan.profile,id).isEmpty()) {reload();return;}
    QStringList paths;
    for (int i:indices) paths<<files.at(i).toObject()["path"].toString();
    history::Record log(plan.profile,paths,history::original(id));
    if (log.db.status()!=QSettings::NoError) return;
    db.setValue(key+"restoring",true);
    db.sync();
    bool failed=db.status()!=QSettings::NoError;
    for (int i:indices) {
      if (failed || !rollback::restore(plan,id,i,files.at(i).toObject())) {failed=true;break;}
      log.verified();
    }
    if (!failed) log.outcome=history::Complete;
    reload();
    bool complete=!failed && !files.isEmpty();
    for (int i=0;i<db.value(key+"verified").toInt();++i)
      if (!db.value(key+"done/"+QString::number(i)).toBool() ||
          !rollback::restored(rollback::target(plan,files.at(i).toObject()),files.at(i).toObject())) {complete=false;break;}
    if (complete) db.remove(key+"restoring");
    if (failed) status->setText(FscText::tr("Restore stopped. Review pending files.")+" "+status->text());
  }
public:
  QTreeWidget *tree=new QTreeWidget;
  Restore(QWidget *parent,const Plan &p,QString selected={}):QDialog(parent),plan(p) {
    setWindowTitle(FscText::tr("Restore a deployment…"));
    resize(740,480);
    auto *layout=new QVBoxLayout(this);
    auto *header=new QLabel(plan.profile.summary()+"\n"+FscText::tr("Files only. Commands and database changes are not reversed."));
    for (auto *label:{header,status}) {label->setTextFormat(Qt::PlainText);label->setWordWrap(true);}
    layout->addWidget(header);
    layout->addWidget(runs);
    tree->setRootIsDecorated(false);
    tree->setAlternatingRowColors(true);
    tree->setHeaderLabels({FscText::tr("Action"),FscText::tr("Path")});
    tree->header()->setSectionResizeMode(0,QHeaderView::ResizeToContents);
    layout->addWidget(tree);
    layout->addWidget(status);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    apply->setObjectName("restoreSelected");
    apply->setAutoDefault(false);
    buttons->addButton(apply,QDialogButtonBox::ActionRole);
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(apply,&QPushButton::clicked,this,[this]{execute();});
    QSettings db;
    db.beginGroup("deploymentRuns");
    auto ids=db.childGroups();
    db.endGroup();
    for (auto id:ids) if ((selected.isEmpty() || selected==id) && db.value(backup::key(id)+"verified").toInt()>0) {
      auto obj=backup::load(plan.profile,id);
      if (!obj.isEmpty()) runs->addItem(obj["created"].toString()+" · "+id,id);
    }
    connect(runs,&QComboBox::currentIndexChanged,this,[this]{reload();});
    reload();
  }
};
}
