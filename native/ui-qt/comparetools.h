#pragma once
#include "openrules.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QTemporaryDir>

namespace comparetools {
inline QVariantMap tools() { return QSettings().value("comparison/tools").toMap(); }
class Settings : public QWidget {
  QTableWidget *table=new QTableWidget(0,3);
  QLabel *message=new QLabel;
  void append(QString name,QString program,QString args) {
    int row=table->rowCount();
    table->insertRow(row);
    int column=0;
    for (const auto &v : {name,program,args}) table->setItem(row,column++,new QTableWidgetItem(v));
    table->setCurrentCell(row,0);
  }
public:
  Settings() {
    auto layout=new QVBoxLayout(this);
    auto hint=new QLabel(FscText::tr("Use {left} and {right} as separate arguments. The tool receives disposable copies until it exits. Use its wait option if needed."));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    table->setObjectName("comparisonTools");
    table->setHorizontalHeaderLabels({FscText::tr("Name"),FscText::tr("Application"),FscText::tr("Arguments")});
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    layout->addWidget(table);
    auto row=new QHBoxLayout;
    layout->addLayout(row);
    auto button=[&](QString name,QString label,auto fn){
      auto b=new QPushButton(label);
      b->setObjectName(name);
      connect(b,&QPushButton::clicked,this,fn);
      row->addWidget(b);
    };
    button("addTool",FscText::tr("Add"),[this]{ append({},{},"{left} {right}"); });
    button("browseTool",FscText::tr("Choose application…"),[this]{
      if (table->currentRow()<0) return;
      auto path=QFileDialog::getOpenFileName(this,FscText::tr("Application"));
      if (!path.isEmpty()) table->item(table->currentRow(),1)->setText(path);
    });
    button("removeTool",FscText::tr("Remove"),[this]{table->removeRow(table->currentRow());});
    layout->addWidget(message);
    const auto stored=tools();
    for (auto i=stored.begin();i!=stored.end();++i) {
      auto fields=i.value().toStringList();
      append(i.key(),fields.value(0),fields.value(1));
    }
  }
  bool validate(QVariantMap &out) {
    out.clear();
    for (int i=0;i<table->rowCount();++i) {
      auto name=table->item(i,0)->text().trimmed();
      auto path=table->item(i,1)->text();
      auto format=table->item(i,2)->text();
      auto args=QProcess::splitCommand(format);
      if (name.isEmpty() || out.contains(name) || !QFileInfo(path).isAbsolute() ||
          args.count("{left}")!=1 || args.count("{right}")!=1) {
        message->setText(FscText::tr("Enter a unique name, an absolute program path and both placeholders once."));
        table->setCurrentCell(i,0);
        return false;
      }
      out.insert(name,QStringList{path,format});
    }
    return true;
  }
};

inline bool choose(QWidget *parent,QString &tool) {
  const auto names=tools().keys();
  if (names.isEmpty()) return true;
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Compare Files"));
  auto layout=new QVBoxLayout(&dialog);
  auto list=new QComboBox;
  list->setObjectName("comparisonTool");
  list->addItem(FscText::tr("Built-in comparison"));
  for (auto name : names) list->addItem(name,name);
  list->setCurrentIndex(qMax(0,list->findData(QSettings().value("comparison/last"))));
  layout->addWidget(list);
  auto buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  if (!dialog.exec()) return false;
  tool=list->currentData().toString();
  QSettings().setValue("comparison/last",tool);
  return true;
}

inline QString launch(QWidget *parent,QString name,QString left,QString right) {
  const auto entry=tools().value(name).toStringList();
  auto program=entry.value(0);
  if (!openRules::available(program)) return FscText::tr("Comparison application is unavailable.");
  auto args=QProcess::splitCommand(entry.value(1));
  QTemporaryDir temp;
  if (!temp.isValid()) return FscText::tr("Could not create comparison folder.");
  for (auto &arg : args) {
    if (arg!="{left}" && arg!="{right}") continue;
    const auto file=arg=="{left}" ? left : right;
    const auto dir=temp.filePath(arg=="{left}" ? "left" : "right");
    if (!QDir().mkdir(dir) || !QFileInfo(file).isFile() || QFileInfo(file).isSymLink())
      return FscText::tr("Cannot prepare comparison file.");
    arg=QDir(dir).filePath(QFileInfo(file).fileName());
    if (!QFile::copy(file,arg) || !QFile::setPermissions(arg,QFile::ReadOwner|QFile::WriteOwner)) return FscText::tr("Cannot copy comparison file.");
  }
#ifdef __APPLE__
  if (QFileInfo(program).isBundle()) {
    args=QStringList{"-W","-n","-a",program,"--args"}+args;
    program="/usr/bin/open";
  }
#endif
  QProcess process;
  process.setStandardOutputFile(QProcess::nullDevice());
  process.setStandardErrorFile(QProcess::nullDevice());
  process.start(program,args);
  if (!process.waitForStarted()) return FscText::tr("Cannot start comparison application.")+" "+process.errorString();
  QEventLoop wait;
  QObject::connect(&process,&QProcess::finished,&wait,&QEventLoop::quit);
  QDialog notice(parent);
  notice.setWindowTitle(name);
  auto layout=new QVBoxLayout(&notice);
  layout->addWidget(new QLabel(FscText::tr("Close the comparison program to release its temporary files.")));
  notice.setWindowModality(Qt::WindowModal);
  notice.show();
  if (process.state()!=QProcess::NotRunning) wait.exec();
  return process.exitStatus()==QProcess::NormalExit && process.exitCode()<=1 ? QString() :
      FscText::tr("Comparison program failed.");
}
}
