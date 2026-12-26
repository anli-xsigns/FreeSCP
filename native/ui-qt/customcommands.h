#pragma once
#include "enginebridge.h"
#include "translations.h"
#include <QComboBox>
#include <QApplication>
#include <QVBoxLayout>
#include <QDialog>
#include <QDir>
#include <QFormLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QProgressDialog>
#include <QPushButton>
#include <QSettings>
#include <QUuid>
#include <future>

namespace commands {
struct Command {
  QString id,name,program;
  bool remote=false;
  QStringList args;
};
struct Target {
  QString folder,label;
  QStringList names;
  int session=0;
  bool remote=false;
  bool directory=false;
};
inline QList<Command> list() {
  QSettings s;
  s.beginGroup("customCommands");
  QList<Command> out;
  for (const auto &id:s.childGroups()) {
    if (QUuid(id).isNull()) continue;
    s.beginGroup(id);
    out.append(Command{id,s.value("name").toString(),s.value("program").toString(),
      s.value("remote").toBool(),s.value("args").toStringList()});
    s.endGroup();
  }
  return out;
}
inline bool valid(const QString &value) {
  return !value.contains('\n') && !value.contains('\r') && !value.contains(QChar(0));
}
inline bool valid(const Command &c) {
  if (c.name.trimmed().isEmpty() || !valid(c.name) || !c.program.startsWith('/') || !valid(c.program)) return false;
  for (const auto &a:c.args)
    if (!valid(a) || ((a.contains('{') || a.contains('}')) &&
        a!="{name}" && a!="{path}" && a!="{selection}")) return false;
  return true;
}
inline bool store(Command &c) {
  if (!valid(c)) return false;
  for (const auto &entry:list())
    if (entry.id!=c.id && entry.name.compare(c.name,Qt::CaseInsensitive)==0) return false;
  if (c.id.isEmpty()) c.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (QUuid(c.id).isNull()) return false;
  QSettings s;
  s.beginGroup("customCommands/"+c.id);
  s.setValue("name",c.name);
  s.setValue("program",c.program);
  s.setValue("remote",c.remote);
  s.setValue("args",c.args);
  s.sync();
  return s.status()==QSettings::NoError;
}
using Calls=QList<QStringList>;
inline Calls expand(const Command &c,const Target &t) {
  if (!valid(c) || c.remote!=t.remote || t.names.isEmpty() || !t.folder.startsWith('/') || !valid(t.folder)) return {};
  QStringList paths;
  for (const auto &n:t.names) {
    if (t.directory && n=="." && t.names.size()==1) { paths.append(t.folder); continue; }
    if (!valid(n) || n.isEmpty() || n.contains('/') || n=="." || n=="..") return {};
    paths.append(QDir(t.folder).filePath(n));
  }
  Calls calls;
  for (int i=0;i<t.names.size();++i) {
    QStringList args{c.program};
    for (const auto &a:c.args) {
      if (a=="{selection}") args.append(paths);
      else args.append(a=="{name}"?t.names[i]:a=="{path}"?paths[i]:a);
    }
    calls.append(args);
    if (!c.args.contains("{name}") && !c.args.contains("{path}")) break;
  }
  return calls;
}
inline QString render(const QStringList &parts) {
  return QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(parts)).toJson(QJsonDocument::Compact));
}
inline QString location(bool remote) { return remote?FscText::tr("Remote (SCP shell)"):FscText::tr("Local"); }
inline QString summary(const Command &c,const Target &t,const Calls &calls) {
  QString text=c.name+"\n"+location(t.remote)+"  "+t.label+"\n"+t.folder+"\n"+render(t.names);
  for (const auto &args:calls) text+="\n"+render(args);
  return text;
}
struct Report {
  QString text;
  int completed=0;
  bool success=false,cancelled=false;
};
inline Report execute(const Target &t,const Calls &calls,const std::function<bool()> &cancel) {
  Report report;
  for (const auto &call:calls) {
    if (cancel()) { report.cancelled=true; break; }
    report.text+="\n"+render(call)+"\n";
    engine::CommandResult result;
    if (t.remote) {
      if (!engine::commandAvailable(t.session)) break;
      std::vector<std::string> args;
      for (const auto &arg:call) args.push_back(arg.toStdString());
      auto work=std::async(std::launch::async,[&]{return engine::runCommand(t.session,t.folder.toStdString(),args);});
      // The shared SCP channel cannot safely be killed mid-command. Drain it before releasing the session.
      while (work.wait_for(std::chrono::milliseconds(40))!=std::future_status::ready)
        if (cancel()) report.cancelled=true;
      result=work.get();
    } else {
      QProcess proc;
      proc.setWorkingDirectory(t.folder);
      proc.start(call.first(),call.mid(1));
      proc.closeWriteChannel();
      auto drain=[&] {
        auto append=[](std::string &out,QByteArray data) {
          if (out.size()<65536) out+=data.left(65536-int(out.size())).toStdString();
        };
        append(result.output,proc.readAllStandardOutput());
        append(result.errors,proc.readAllStandardError());
      };
      if (proc.waitForStarted()) {
        while (!proc.waitForFinished(40) && proc.state()!=QProcess::NotRunning) {
          drain();
          if (cancel()) { report.cancelled=true; proc.kill(); proc.waitForFinished(); break; }
        }
        drain();
        if (proc.exitStatus()==QProcess::NormalExit) result.code=proc.exitCode();
      } else result.errors=proc.errorString().toStdString();
    }
    report.text+="stdout\n"+QString::fromStdString(result.output)+"\nstderr\n"+QString::fromStdString(result.errors)+"\n";
    if (result.code<0) break;
    report.text+=FscText::tr("Exit status %1").arg(result.code)+"\n";
    ++report.completed;
    if (report.cancelled) break;
    if (result.code!=0) return report;
  }
  report.success=!calls.isEmpty() && calls.size()==report.completed && !report.cancelled;
  if (!report.success) report.text+=FscText::tr("Stopped. Execution may be incomplete. Remaining calls were discarded.");
  return report;
}
inline bool confirm(QWidget *parent,const QString &text,bool preview) {
  QDialog d(parent);
  d.setWindowTitle(preview?FscText::tr("Confirm command"):FscText::tr("Command result"));
  d.resize(680,420);
  QVBoxLayout layout(&d);
  QPlainTextEdit view;
  view.setReadOnly(true);
  view.setPlainText(text);
  layout.addWidget(&view);
  QPushButton go(FscText::tr("Run")),close(preview?FscText::tr("Cancel"):FscText::tr("Close"));
  if (preview) layout.addWidget(&go);
  layout.addWidget(&close);
  close.setDefault(true);
  QObject::connect(&go,&QPushButton::clicked,&d,&QDialog::accept);
  QObject::connect(&close,&QPushButton::clicked,&d,&QDialog::reject);
  return d.exec()==QDialog::Accepted;
}
inline Report launch(QWidget *parent,const Command &c,const Target &t) {
  const auto calls=expand(c,t);
  if (calls.isEmpty() || (t.remote && !engine::commandAvailable(t.session))) {
    QMessageBox::warning(parent,c.name,FscText::tr("Select entries on the configured side. Remote commands require an open SCP shell."));
    return {};
  }
  const auto text=summary(c,t,calls);
  if (!confirm(parent,text,true)) return {};
  QProgressDialog progress(c.name,t.remote?FscText::tr("Stop after current command"):FscText::tr("Cancel"),0,0,parent);
  progress.setWindowModality(Qt::ApplicationModal);
  progress.show();
  auto report=execute(t,calls,[&]{QApplication::processEvents();return progress.wasCanceled();});
  progress.close();
  confirm(parent,text+"\n"+report.text,false);
  return report;
}

inline void manage(QWidget *parent,const Target &target) {
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Custom commands"));
  d.resize(580,420);
  QFormLayout form(&d);
  QComboBox chooser,side;
  side.addItems({location(false),location(true)});
  QLineEdit name,program;
  QPlainTextEdit args;
  form.addRow(&chooser);
  form.addRow(FscText::tr("Name"),&name);
  form.addRow(FscText::tr("Run on"),&side);
  form.addRow(FscText::tr("Absolute program path"),&program);
  auto *help=new QLabel(FscText::tr("One argument per line. Use {name} or {path} for each item, {selection} for all paths. Use only trusted programs. Arguments are saved in plain text."));
  help->setWordWrap(true);
  form.addRow(help);
  form.addRow(&args);
  QPushButton save(FscText::tr("Save")),remove(FscText::tr("Remove")),preview(FscText::tr("Preview"));
  form.addRow(&save,&remove);
  form.addRow(&preview);
  QList<Command> entries;
  auto load=[&] {
    const auto c=entries.value(chooser.currentIndex()-1);
    name.setText(c.name);
    program.setText(c.program);
    side.setCurrentIndex(c.id.isEmpty()?int(target.remote):int(c.remote));
    args.setPlainText(c.args.join("\n"));
    remove.setEnabled(!c.id.isEmpty());
    preview.setEnabled(!c.id.isEmpty());
  };
  auto refresh=[&](QString id) {
    const QSignalBlocker blocker(&chooser);
    entries=list();
    chooser.clear();
    chooser.addItem(FscText::tr("New command"));
    for (const auto &c:entries) chooser.addItem(c.name,c.id);
    chooser.setCurrentIndex(id.isEmpty()?0:chooser.findData(id));
    load();
  };
  auto dirty=[&]{ preview.setEnabled(false); };
  QObject::connect(&name,&QLineEdit::textChanged,&d,dirty);
  QObject::connect(&program,&QLineEdit::textChanged,&d,dirty);
  QObject::connect(&args,&QPlainTextEdit::textChanged,&d,dirty);
  QObject::connect(&side,&QComboBox::currentIndexChanged,&d,dirty);
  QObject::connect(&chooser,&QComboBox::currentIndexChanged,&d,load);
  QObject::connect(&save,&QPushButton::clicked,&d,[&] {
    Command c{chooser.currentData().toString(),name.text().trimmed(),program.text(),bool(side.currentIndex()),{}};
    if (!args.toPlainText().isEmpty()) c.args=args.toPlainText().split('\n');
    if (store(c)) refresh(c.id);
    else QMessageBox::warning(&d,d.windowTitle(),FscText::tr("Check the unique name, absolute path and placeholders."));
  });
  QObject::connect(&remove,&QPushButton::clicked,&d,[&] {
    if (QMessageBox::question(&d,d.windowTitle(),FscText::tr("Remove this command?"),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QSettings().remove("customCommands/"+chooser.currentData().toString());
    refresh({});
  });
  QObject::connect(&preview,&QPushButton::clicked,&d,[&] { launch(&d,entries.value(chooser.currentIndex()-1),target); });
  refresh({});
  d.exec();
}
}
