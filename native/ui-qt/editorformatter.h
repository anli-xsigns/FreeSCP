#pragma once
#include "editorpreview.h"
#include "externaleditor.h"
#include <QProcess>
#include <QTemporaryDir>

namespace formatter {
struct Rule {
  QString mask,program;
  QStringList args;
  bool selection=false;
  int seconds=10;
};
inline QList<Rule> rules(){
  QSettings s;
  QList<Rule> list;
  const int n=s.beginReadArray("editor/formatters");
  for(int i=0;i<n && i<100;++i){
    s.setArrayIndex(i);
    list.append(Rule{s.value("mask").toString(),s.value("program").toString(),s.value("args").toStringList(),
      s.value("selection").toBool(),qBound(1,s.value("seconds",10).toInt(),120)});
  }
  s.endArray();return list;
}
inline void store(const QList<Rule> &list){
  QSettings s;
  s.remove("editor/formatters");
  s.beginWriteArray("editor/formatters",list.size());
  for(int i=0;i<list.size();++i){
    auto &r=list[i];s.setArrayIndex(i);
    s.setValue("mask",r.mask);s.setValue("program",r.program);s.setValue("args",r.args);
    s.setValue("selection",r.selection);s.setValue("seconds",r.seconds);
  }
  s.endArray();
}
inline std::optional<QString> run(QWidget *parent,const Rule &r,QString input,QString &error){
  error=FscText::tr("Formatter failed or returned invalid UTF-8 text.");
  QFileInfo executable(r.program);
  QTemporaryDir scratch;
  if(!executable.isAbsolute() || !executable.isFile() || !executable.isExecutable() || !scratch.isValid()) return {};
  QProgressDialog progress(FscText::tr("Formatting locally…"),FscText::tr("Cancel"),0,0,parent);
  progress.setWindowModality(Qt::WindowModal);progress.setMinimumDuration(0);progress.show();
  QProcess proc;
  proc.setWorkingDirectory(scratch.path());
  proc.setStandardErrorFile(QProcess::nullDevice());
  proc.start(r.program,r.args);
  QElapsedTimer clock;clock.start();
  auto bytes=input.toUtf8();
  if(!proc.waitForStarted(1500) || proc.write(bytes)!=bytes.size()) return {};
  proc.closeWriteChannel();
  QByteArray out;
  while(proc.state()!=QProcess::NotRunning){
    proc.waitForFinished(20);
    out+=proc.readAllStandardOutput();
    QApplication::processEvents(QEventLoop::AllEvents,10);
    if(progress.wasCanceled() || clock.elapsed()>=r.seconds*1000 || out.size()>64*1024*1024){
      proc.kill();proc.waitForFinished(1000);
      error=progress.wasCanceled()?QString():FscText::tr("Formatter time or output limit exceeded.");
      return {};
    }
  }
  out+=proc.readAllStandardOutput();
  auto result=QString::fromUtf8(out);
  if(proc.exitStatus()!=QProcess::NormalExit || proc.exitCode()!=0 || out.size()>64*1024*1024 ||
     (out.isEmpty() && !input.isEmpty()) || out.contains('\0') || result.toUtf8()!=out) return {};
  error.clear();
  return result.replace("\r\n","\n").replace('\r','\n');
}
inline bool execute(QPlainTextEdit *edit,Rule r,bool selection,QString &error){
  auto cursor=edit->textCursor();
  if(edit->isReadOnly() || (selection && (!r.selection || !cursor.hasSelection()))) return false;
  if(!selection) cursor.select(QTextCursor::Document);
  auto before=editorpreview::selected(cursor);
  int revision=edit->document()->revision();
  auto result=run(edit,r,before,error);
  if(!result) return false;
  if(revision!=edit->document()->revision() || edit->isReadOnly()){
    error=FscText::tr("The source changed or is unavailable. Review again.");return false;
  }
  return editorpreview::review(edit,cursor,before,*result,FscText::tr("Current editor text"),r.program,
                               true,false,[edit]{return !edit->isReadOnly();});
}
inline void show(QPlainTextEdit *edit,QString file){
  QDialog dialog(edit);dialog.setWindowTitle(FscText::tr("External formatter"));
  dialog.resize(610,390);
  QFormLayout form(&dialog);
  auto list=rules();
  QComboBox masks;masks.setEditable(true);masks.setInsertPolicy(QComboBox::NoInsert);
  for(auto &r:list) masks.addItem(r.mask);
  QLineEdit program;
  auto browse=new QPushButton(FscText::tr("Browse…"));
  auto row=new QHBoxLayout;row->addWidget(&program);row->addWidget(browse);
  QObject::connect(browse,&QPushButton::clicked,&dialog,[&]{
    auto path=QFileDialog::getOpenFileName(&dialog);if(!path.isEmpty()) program.setText(path);
  });
  QPlainTextEdit args;
  QCheckBox selection(FscText::tr("Supports selected text"));
  QSpinBox timeout;timeout.setRange(1,120);
  form.addRow(FscText::tr("File mask"),&masks);form.addRow(FscText::tr("Program"),row);
  form.addRow(FscText::tr("Arguments (one per line)"),&args);
  form.addRow(FscText::tr("Timeout (seconds)"),&timeout);form.addRow(&selection);
  auto notice=new QLabel(FscText::tr("Run trusted programs only. The program receives your text on standard input and must return UTF-8 on standard output."));
  notice->setWordWrap(true);form.addRow(notice);
  QDialogButtonBox buttons(QDialogButtonBox::Cancel);
  auto save=buttons.addButton(FscText::tr("Save rule"),QDialogButtonBox::ActionRole);
  auto remove=buttons.addButton(FscText::tr("Remove rule"),QDialogButtonBox::ActionRole);
  auto document=buttons.addButton(FscText::tr("Format document"),QDialogButtonBox::ActionRole);
  auto part=buttons.addButton(FscText::tr("Format selection"),QDialogButtonBox::ActionRole);
  form.addRow(&buttons);
  for(auto b:buttons.buttons()) static_cast<QPushButton*>(b)->setAutoDefault(false);
  auto update=[&]{part->setEnabled(selection.isChecked() && edit->textCursor().hasSelection());};
  QObject::connect(&selection,&QCheckBox::toggled,&dialog,update);
  auto load=[&](int i){
    auto r=list.value(i);program.setText(r.program);args.setPlainText(r.args.join("\n"));
    timeout.setValue(r.seconds);selection.setChecked(r.selection);update();
  };
  QObject::connect(&masks,&QComboBox::currentIndexChanged,&dialog,load);
  int index=-1;
  for(int i=0;i<list.size();++i) if(exteditor::maskMatches(list[i].mask.toStdString(),file.toStdString())){index=i;break;}
  masks.setCurrentIndex(index);load(index);
  if(index<0) masks.setEditText(QFileInfo(file).suffix().isEmpty()?file:"*."+QFileInfo(file).suffix());
  auto rule=[&]{return Rule{masks.currentText().trimmed(),program.text(),args.toPlainText().split('\n',Qt::SkipEmptyParts),
                            selection.isChecked(),timeout.value()};};
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(save,&QPushButton::clicked,&dialog,[&]{
    auto r=rule();if(r.mask.isEmpty() || r.program.isEmpty()) return;
    int i=masks.findText(r.mask);
    if(i<0) list.append(r);else list[i]=r;
    store(list);dialog.reject();
  });
  QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{
    int i=masks.findText(masks.currentText());if(i>=0){list.removeAt(i);store(list);dialog.reject();}
  });
  QObject::connect(document,&QPushButton::clicked,&dialog,&QDialog::accept);
  QObject::connect(part,&QPushButton::clicked,&dialog,[&]{dialog.done(2);});
  auto result=dialog.exec();
  if(result==1 || result==2){
    QString error;
    if(!execute(edit,rule(),result==2,error) && !error.isEmpty()) QMessageBox::warning(edit,dialog.windowTitle(),error);
  }
}
}
