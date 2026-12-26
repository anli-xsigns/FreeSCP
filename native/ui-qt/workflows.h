#pragma once
#include "customcommands.h"
#include "directorypairs.h"
#include "syncdialog.h"
#include "syncprofiles.h"
#include "synclog.h"
#include <QListWidget>
#include <QScopedValueRollback>
#include <QCryptographicHash>

namespace workflows {
struct Context {
  QString scope,connection,label;
  directorySync::Profile profile;
  int session;
  FilePanel *left,*right;
  std::function<bool()> current;
};
struct Step {
  QString key,title;
  directoryPairs::Pair folders;
  directorySync::NamedPair sync;
  commands::Command command;
};
struct Flow { QString id,name,connection; QStringList keys,titles; };
inline QString digest(const QStringList &fields) {
  return QString::fromLatin1(QCryptographicHash::hash(QJsonDocument(QJsonArray::fromStringList(fields))
    .toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
}
inline QList<Step> choices(const Context &ctx) {
  QList<Step> steps;
  for (const auto &p:directoryPairs::read(ctx.scope)) {
    Step s;
    s.key="pair/"+digest({ctx.scope,p.name,p.local,p.remote});
    s.title=FscText::tr("Open")+"  "+p.name+"   "+p.local+" ↔ "+p.remote;
    s.folders=p;
    steps.append(s);
  }
  for (const auto &p:directorySync::namedPairs()) {
    if (!p.valid() || p.refs!=QStringList{"local",ctx.profile.key+"@"+ctx.profile.endpoint}) continue;
    Step s;
    s.key="sync/"+digest({p.id,p.name,p.left,p.right,p.scope()});
    const auto arrow=p.options.direction==directorySync::Direction::Upload?" → ":
        p.options.direction==directorySync::Direction::Download?" ← ":" ↔ ";
    s.title=FscText::tr("Synchronize")+"  "+p.name+"   "+p.left+arrow+p.right;
    s.sync=p;
    steps.append(s);
  }
  for (const auto &c:commands::list()) {
    if (!commands::valid(c)) continue;
    Step s;
    s.key="command/"+digest(QStringList{c.id,c.name,c.program,QString::number(c.remote)}+c.args);
    s.title=commands::location(c.remote)+"  "+c.name;
    s.command=c;
    steps.append(s);
  }
  return steps;
}
inline QList<Flow> read() {
  QSettings s;
  s.beginGroup("projectFlows");
  QList<Flow> out;
  for (const auto &id:s.childGroups()) {
    if (QUuid(id).isNull()) continue;
    s.beginGroup(id);
    Flow f{id,s.value("name").toString(),s.value("connection").toString(),
      s.value("keys").toStringList(),s.value("titles").toStringList()};
    s.endGroup();
    if (!f.keys.isEmpty() && f.keys.size()==f.titles.size()) out.append(f);
  }
  return out;
}
inline bool save(Flow &f) {
  f.name=f.name.trimmed();
  if (f.name.isEmpty() || f.keys.isEmpty() || f.keys.size()!=f.titles.size()) return false;
  for (const auto &other:read())
    if (other.id!=f.id && other.connection==f.connection &&
        other.name.compare(f.name,Qt::CaseInsensitive)==0) return false;
  if (f.id.isEmpty()) f.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (QUuid(f.id).isNull()) return false;
  QSettings s;
  s.beginGroup("projectFlows/"+f.id);
  s.setValue("name",f.name);
  s.setValue("connection",f.connection);
  s.setValue("keys",f.keys);
  QStringList titles;
  for (const auto &title:f.titles) titles<<syncLog::clean(title);
  s.setValue("titles",titles);
  s.sync();
  return s.status()==QSettings::NoError;
}
inline Step lookup(const Context &ctx,const QString &key) {
  for (const auto &s:choices(ctx)) if (s.key==key) return s;
  return {};
}
inline QString missing() { return FscText::tr("Missing or changed reference"); }
inline QString preview(const Context &ctx,const Flow &f,bool &ok) {
  ok=ctx.current() && f.connection==ctx.connection && !f.keys.isEmpty();
  QString text=f.name+"   "+ctx.label;
  QString local=ctx.left->path(),remote=ctx.right->path();
  for (int i=0;i<f.keys.size();++i) {
    const auto s=lookup(ctx,f.keys[i]);
    text+="\n"+QString::number(i+1)+". ";
    if (s.key.isEmpty() || ctx.connection!=f.connection) {
      ok=false;
      text+=missing()+"  "+f.titles.value(i);
      continue;
    }
    text+=s.title;
    if (!s.folders.name.isEmpty()) { local=s.folders.local; remote=s.folders.remote; }
    if (!s.command.id.isEmpty()) {
      text+="   "+(s.command.remote?remote:local);
      if (s.command.remote && !engine::commandAvailable(ctx.session)) { ok=false; text+="   "+missing(); }
    }
  }
  return text;
}
inline bool run(QWidget *parent,const Context &ctx,const Flow &f,QStringList &results) {
  bool ready=false;
  auto local=ctx.left->path(),remote=ctx.right->path();
  const auto text=preview(ctx,f,ready);
  if (!ready || !commands::confirm(parent,text,true)) return false;
  automation::Run activity("app","workflow",f.name,f.id);
  for (int i=0;i<f.keys.size();++i) {
    if (activity.cancelled()) { activity.finish("cancelled"); return false; }
    const auto s=lookup(ctx,f.keys[i]);
    QString detail;
    bool ok=false;
    if (s.key.isEmpty() || !ctx.current() || local!=ctx.left->path() || remote!=ctx.right->path())
      detail=missing();
    else if (!s.folders.name.isEmpty()) {
      const QScopedValueRollback<bool> navigation(queueNavigation,true);
      detail=directoryPairs::open(ctx.left,ctx.right,s.folders);
      local=s.folders.local;
      remote=s.folders.remote;
      ok=detail.isEmpty() && ctx.left->path()==local && ctx.right->path()==remote;
    } else if (!s.sync.id.isEmpty()) {
      const auto id=directorySync::showDialog(parent,s.sync.left,s.sync.right,false,ctx.profile,ctx.label,{},&s.sync);
      const auto record=syncLog::read(id);
      ok=!id.isEmpty() && !record.isEmpty() && record["result"].toInt()==syncLog::Done;
      if (!id.isEmpty()) detail=FscText::tr("Synchronization log")+"  "+id+"  ("+
        QString::number(record["rows"].toArray().size())+")";
      const QScopedValueRollback<bool> navigation(queueNavigation,true);
      ctx.left->refresh();
      ctx.right->refresh();
    } else {
      const auto &c=s.command;
      commands::Target target{c.remote?remote:local,ctx.label,{"."},c.remote?ctx.session:0,c.remote,true};
      const auto report=commands::launch(parent,c,target);
      ok=report.success;
      detail=target.folder+"  "+report.text.section('\n',-2,-2);
    }
    results[i]=f.titles[i]+"  "+(ok?FscText::tr("Completed"):FscText::tr("Stopped"))+"  "+detail;
    if (!ok) return false;
  }
  activity.finish("completed");
  return true;
}

inline void manage(QWidget *parent,const Context &ctx) {
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Project workflows")+"  "+ctx.label);
  d.resize(760,540);
  QVBoxLayout layout(&d);
  QComboBox saved,catalog;
  QLineEdit name;
  name.setPlaceholderText(FscText::tr("Name"));
  layout.addWidget(&saved);
  layout.addWidget(&name);
  auto *help=new QLabel(FscText::tr("Commands use the current folder on their side. Open a folder pair first to set the paths."));
  help->setWordWrap(true);
  layout.addWidget(help);
  auto *addRow=new QHBoxLayout;
  layout.addLayout(addRow);
  QPushButton add(FscText::tr("Add step"));
  addRow->addWidget(&catalog,1);
  addRow->addWidget(&add);
  QListWidget steps;
  steps.setDragDropMode(QAbstractItemView::InternalMove);
  layout.addWidget(&steps);
  auto *buttons=new QHBoxLayout;
  layout.addLayout(buttons);
  QPushButton up("↑"),down("↓"),drop(FscText::tr("Remove step")),saveButton(FscText::tr("Save")),
    copy(FscText::tr("Duplicate")),remove(FscText::tr("Delete")),start(FscText::tr("Preview"));
  for (auto *b:{&up,&down,&drop,&saveButton,&copy,&remove,&start}) buttons->addWidget(b);
  QPlainTextEdit report;
  report.setReadOnly(true);
  layout.addWidget(&report);
  for (const auto &s:choices(ctx)) catalog.addItem(s.title,s.key);
  add.setEnabled(catalog.count()>0);
  auto append=[&](QString key,QString title) {
    auto *row=new QListWidgetItem(title,&steps);
    row->setData(Qt::UserRole,key);
    steps.setCurrentItem(row);
  };
  auto current=[&] {
    Flow f{saved.currentData().toString(),name.text(),ctx.connection};
    for (int i=0;i<steps.count();++i) {
      f.keys.append(steps.item(i)->data(Qt::UserRole).toString());
      f.titles.append(steps.item(i)->text());
    }
    return f;
  };
  auto load=[&] {
    name.clear();
    steps.clear();
    report.clear();
    for (const auto &f:read()) if (f.id==saved.currentData().toString()) {
      name.setText(f.name);
      for (int i=0;i<f.keys.size();++i) append(f.keys[i],f.titles[i]);
      bool ready=false;
      report.setPlainText(preview(ctx,f,ready));
    }
    copy.setEnabled(saved.currentIndex()>0);
    remove.setEnabled(saved.currentIndex()>0);
  };
  auto refresh=[&](QString id) {
    const QSignalBlocker blocker(&saved);
    saved.clear();
    saved.addItem(FscText::tr("New workflow"));
    for (const auto &f:read()) if (f.connection==ctx.connection) saved.addItem(f.name,f.id);
    saved.setCurrentIndex(id.isEmpty()?0:saved.findData(id));
    load();
  };
  QObject::connect(&saved,&QComboBox::currentIndexChanged,&d,load);
  QObject::connect(&add,&QPushButton::clicked,&d,[&]{ append(catalog.currentData().toString(),catalog.currentText()); });
  QObject::connect(&drop,&QPushButton::clicked,&d,[&]{ delete steps.takeItem(steps.currentRow()); });
  auto move=[&](int delta) {
    const auto i=steps.currentRow(),j=i+delta;
    if (i<0 || j<0 || j>=steps.count()) return;
    steps.insertItem(j,steps.takeItem(i));
    steps.setCurrentRow(j);
  };
  QObject::connect(&up,&QPushButton::clicked,&d,[&]{move(-1);});
  QObject::connect(&down,&QPushButton::clicked,&d,[&]{move(1);});
  QObject::connect(&saveButton,&QPushButton::clicked,&d,[&] {
    auto f=current();
    if (save(f)) refresh(f.id);
    else report.setPlainText(FscText::tr("Choose a unique name and add at least one step."));
  });
  QObject::connect(&copy,&QPushButton::clicked,&d,[&] {
    const auto f=current();
    saved.setCurrentIndex(0);
    name.setText(f.name+" "+FscText::tr("Copy"));
    for (int i=0;i<f.keys.size();++i) append(f.keys[i],f.titles[i]);
  });
  QObject::connect(&remove,&QPushButton::clicked,&d,[&] {
    if (saved.currentIndex()>0 && QMessageBox::question(&d,d.windowTitle(),FscText::tr("Delete this workflow?"),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)==QMessageBox::Yes) {
      QSettings().remove("projectFlows/"+saved.currentData().toString());
      refresh({});
    }
  });
  QObject::connect(&start,&QPushButton::clicked,&d,[&] {
    const auto f=current();
    bool ok=false;
    auto text=preview(ctx,f,ok);
    report.setPlainText(text);
    if (!ok) return;
    QStringList results;
    for (const auto &title:f.titles) results<<title+"   "+FscText::tr("Not started");
    run(&d,ctx,f,results);
    report.setPlainText(results.join("\n"));
  });
  refresh({});
  d.exec();
}
}
