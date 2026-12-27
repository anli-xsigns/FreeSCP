#pragma once
#include <QSpinBox>
#include <QDateEdit>

namespace deployment::history {
enum Outcome { Unknown,Complete,Partial,Stopped,Cancelled };
inline QStringList outcomes() {
  return {FscText::tr("Unknown"),FscText::tr("Completed"),FscText::tr("Partial"),FscText::tr("Stopped"),FscText::tr("Cancelled")};
}
inline QString source(const Profile &p) {
  auto stop=std::make_shared<std::atomic_bool>(false);
  auto fallback=FscText::tr("Working copy");
  QByteArray raw;
  if (!localGit::run(p.root,{"rev-parse","--show-toplevel"},raw,stop)) return fallback;
  if (!raw.endsWith('\n') || !localGit::safeConfig(QFile::decodeName(raw.chopped(1)),stop)) return fallback;
  auto commit=localGit::resolve(p.root,"HEAD",stop);
  if (commit.isEmpty()) return fallback;
  if (!localGit::run(p.root,{"status","--porcelain=v1","-z","--ignored","--ignore-submodules=all","--","."},raw,stop))
    return commit+" · "+FscText::tr("Unknown");
  return commit+" · "+(raw.isEmpty()?FscText::tr("Unchanged"):FscText::tr("Local changes"));
}
inline QString key(QString id) {return "deploymentHistory/"+id+"/";}
inline QString now() {return QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs);}
inline QStringList ids() {
  QSettings db;
  db.beginGroup("deploymentHistory");
  auto all=db.childGroups();
  std::sort(all.begin(),all.end(),[&](QString a,QString b) {
    return db.value(a+"/start").toString()>db.value(b+"/start").toString();
  });
  return all;
}
inline int limit() {return qBound(1,QSettings().value("deploymentLimit",50).toInt(),200);}
inline void trim(int keep) {
  QSettings db;
  for (auto id:ids().mid(keep)) db.remove("deploymentHistory/"+id);
}
struct Record {
  QString id=QUuid::createUuid().toString(QUuid::WithoutBraces);
  QString prefix=key(id);
  QSettings db;
  Outcome outcome=Stopped;
  int count=0;
  Record(const Profile &p,QStringList paths,QString parent={}) {
    db.setValue(prefix+"start",now());
    db.setValue(prefix+"profile",p.id);
    db.setValue(prefix+"project",p.name);
    db.setValue(prefix+"env",p.environment);
    db.setValue(prefix+"endpoint",p.endpoint);
    db.setValue(prefix+"site",p.resolve().name);
    db.setValue(prefix+"root",p.root);
    db.setValue(prefix+"target",p.path);
    db.setValue(prefix+"source",parent.isEmpty()?source(p):FscText::tr("Restore"));
    db.setValue(prefix+"original",parent);
    db.setValue(prefix+"paths",paths);
    db.sync();
  }
  bool update(QString name,QVariant value) {
    db.setValue(prefix+name,value);
    db.sync();
    return db.status()==QSettings::NoError;
  }
  void verified() {update("verified",++count);}
  ~Record() {
    db.setValue(prefix+"end",now());
    update("outcome",int(outcome==Stopped && count?Partial:outcome));
    trim(limit());
  }
};
inline QStringList changes(const QList<File> &files) {
  QStringList paths;
  for (const auto &item:files) paths<<kindName(item.kind)+" · "+item.path;
  return paths;
}
inline QString original(QString backup) {
  QSettings db;
  for (const auto &id:ids()) if (db.value(key(id)+"backup").toString()==backup) return id;
  return backup;
}
class Dialog final:public QDialog {
  QPlainTextEdit *details=new QPlainTextEdit;
  QSpinBox *maximum=new QSpinBox;
  QPushButton *restore=new QPushButton(FscText::tr("Restore a deployment…"));
  void detail() {
    auto row=tree->currentItem();
    details->clear();
    restore->setEnabled(false);
    if (!row) return;
    QSettings db;
    auto id=row->data(0,Qt::UserRole).toString();
    db.beginGroup("deploymentHistory/"+id);
    auto verified=db.value("verified").toInt();
    QStringList lines{id,db.value("start").toString()+" → "+db.value("end","?").toString(),
      db.value("root").toString()+" · "+db.value("source").toString(),
      db.value("site").toString()+" · "+db.value("target").toString()+" · "+db.value("endpoint").toString().left(12),
      FscText::tr("Local backup")+" · "+db.value("backup","—").toString(),
      FscText::tr("Before deployment")+" · "+db.value("before","—").toString(),
      FscText::tr("After deployment")+" · "+db.value("after","—").toString(),
      FscText::tr("Verified changes: %1").arg(verified)};
    if (!db.value("original").toString().isEmpty()) lines<<FscText::tr("Original run")+" · "+db.value("original").toString();
    lines+=db.value("checks").toStringList();
    int i=0;
    for (auto path:db.value("paths").toStringList()) lines<<(i++<verified?"✓ ":"· ")+path;
    details->setPlainText(lines.join("\n"));
    restore->setEnabled(!db.value("backup").toString().isEmpty() && verified>0);
  }
public:
  QLineEdit *project=new QLineEdit;
  QComboBox *environment=new QComboBox,*outcome=new QComboBox;
  QDateEdit *from=new QDateEdit(QDate(2000,1,1)),*to=new QDateEdit(QDate::currentDate());
  QTreeWidget *tree=new QTreeWidget;
  QString chosen;
  void reload() {
    tree->clear();
    QSettings db;
    for (auto id:ids()) {
      db.beginGroup("deploymentHistory/"+id);
      auto name=db.value("project").toString();
      auto n=db.value("env").toInt(),status=db.value("outcome",0).toInt();
      auto date=QDateTime::fromString(db.value("start").toString(),Qt::ISODateWithMs).toLocalTime();
      db.endGroup();
      if (!name.contains(project->text(),Qt::CaseInsensitive) ||
          (environment->currentIndex() && environment->currentIndex()!=n+1) ||
          (outcome->currentIndex() && outcome->currentIndex()!=status+1) ||
          date.date()<from->date() || date.date()>to->date()) continue;
      auto *row=new QTreeWidgetItem(tree,{date.toString("yyyy-MM-dd HH:mm:ss"),name,environments().value(n),outcomes().value(status)});
      row->setData(0,Qt::UserRole,id);
    }
    tree->setCurrentItem(tree->topLevelItem(0));
    detail();
  }
  Dialog(QWidget *parent):QDialog(parent) {
    setWindowTitle(FscText::tr("Deployment history"));
    resize(860,610);
    auto *layout=new QVBoxLayout(this);
    auto *filters=new QHBoxLayout;
    project->setPlaceholderText(FscText::tr("Project"));
    environment->addItem(FscText::tr("All environments"));
    environment->addItems(environments());
    outcome->addItem(FscText::tr("All results"));
    outcome->addItems(outcomes());
    filters->addWidget(project);
    for (auto box:{environment,outcome}) {
      filters->addWidget(box);
      connect(box,&QComboBox::currentIndexChanged,this,[this]{reload();});
    }
    layout->addLayout(filters);
    auto *dates=new QHBoxLayout;
    for (auto date:{from,to}) {
      dates->addWidget(new QLabel(date==from?FscText::tr("From"):FscText::tr("To")));
      dates->addWidget(date);
      date->setDisplayFormat("yyyy-MM-dd");
      date->setCalendarPopup(true);
      connect(date,&QDateEdit::dateChanged,this,[this]{reload();});
    }
    layout->addLayout(dates);
    tree->setRootIsDecorated(false);
    tree->setAlternatingRowColors(true);
    tree->setHeaderLabels({FscText::tr("Start"),FscText::tr("Project"),FscText::tr("Environment"),FscText::tr("Result")});
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    tree->header()->setSectionResizeMode(1,QHeaderView::Stretch);
    layout->addWidget(tree);
    details->setReadOnly(true);
    layout->addWidget(details);
    auto *bottom=new QHBoxLayout;
    bottom->addWidget(new QLabel(FscText::tr("Keep runs")));
    maximum->setRange(1,200);
    maximum->setValue(limit());
    bottom->addWidget(maximum);
    auto *clear=new QPushButton(FscText::tr("Clear history"));
    bottom->addWidget(clear);
    bottom->addStretch();
    bottom->addWidget(restore);
    layout->addLayout(bottom);
    auto *close=new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(close);
    for (auto *button:{clear,restore}) button->setAutoDefault(false);
    connect(close,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(project,&QLineEdit::textChanged,this,[this]{reload();});
    connect(tree,&QTreeWidget::currentItemChanged,this,[this]{detail();});
    connect(maximum,&QSpinBox::editingFinished,this,[this]{
      QSettings().setValue("deploymentLimit",maximum->value());trim(limit());reload();
    });
    connect(clear,&QPushButton::clicked,this,[this]{
      if (QMessageBox::question(this,windowTitle(),FscText::tr("Clear all deployment history? Backups are kept."),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes) {trim(0);reload();}
    });
    connect(restore,&QPushButton::clicked,this,[this]{
      if (!tree->currentItem()) return;
      chosen=tree->currentItem()->data(0,Qt::UserRole).toString();
      accept();
    });
    reload();
  }
};
}
