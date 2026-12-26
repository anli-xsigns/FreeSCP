#pragma once
#include "filepanel.h"
#include <QFormLayout>
#include <QCheckBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <cstdio>
#ifdef __linux__
#include <fcntl.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

class BatchRename final : public QDialog {
  FilePanel * pane;
  QStringList names;
  QTableWidget * rows=new QTableWidget;
  QLineEdit * findText=new QLineEdit, * replacement=new QLineEdit, * prefix=new QLineEdit, * suffix=new QLineEdit;
  QSpinBox * start=new QSpinBox, * digits=new QSpinBox;
  QCheckBox * number=new QCheckBox(FscText::tr("Number in preview order"));
  QCheckBox * keep=new QCheckBox(FscText::tr("Keep extensions"));
  QPushButton * apply=new QPushButton(FscText::tr("Rename selected"));
  QWidget * fields=new QWidget;
  static bool valid(const QString & name) {
    return !name.isEmpty() && name!="." && name!=".." && !name.contains('/') && !name.contains('\\') &&
           !name.contains(QChar::Null) && !name.contains('\n') && !name.contains('\r') && name.toUtf8().size()<=255;
  }
  QString proposed(int i) const {
    auto stem=names[i];
    QString extension;
    const int pos=stem.lastIndexOf('.');
    auto * e=pane->entryNamed(stem);
    if (keep->isChecked() && pos>0 && e && !e->isDir) {
      extension=stem.mid(pos);
      stem.truncate(pos);
    }
    if (!findText->text().isEmpty()) stem.replace(findText->text(),replacement->text());
    const auto counter=number->isChecked() ? QString::number(qint64(start->value())+i).rightJustified(digits->value(),'0') : QString();
    return prefix->text()+stem+suffix->text()+counter+extension;
  }
  QSet<QString> existing(bool & ok) const {
    std::string error;
    const auto list=pane->isRemote() ? engine::listRemoteDir(s8(pane->path()),&error,true) :
                                      engine::listLocalDir(s8(pane->path()));
    ok=error.empty() && (pane->isRemote()?engine::exclusiveRenameSupported():QFileInfo(pane->path()).isReadable());
    QSet<QString> result;
    for (const auto & e : list) result.insert(u8(e.name));
    return result;
  }
  QSet<QString> taken;
  bool supported=false;
  void preview() {
    QHash<QString,int> count;
    auto key = [&](QString name) { return pane->isRemote()?name:name.normalized(QString::NormalizationForm_C).toCaseFolded(); };
    for (int i=0;i<names.size();++i) ++count[key(proposed(i))];
    QSet<QString> occupied;
    for (const auto & name : taken) occupied.insert(key(name));
    bool changed=false,ok=supported;
    for (int i=0;i<names.size();++i) {
      auto target=proposed(i);
      QString problem;
      if (!supported) problem=FscText::tr("Exclusive rename unavailable");
      else if (!valid(names[i]) || !valid(target)) problem=FscText::tr("Invalid name");
      else if (count.value(key(target))>1) problem=FscText::tr("Duplicate");
      else if (target!=names[i] && occupied.contains(key(target))) problem=FscText::tr("Already exists");
      if (!problem.isEmpty()) ok=false;
      else if (target!=names[i]) changed=true;
      rows->item(i,1)->setText(target);
      rows->item(i,2)->setText(!problem.isEmpty()?problem:target==names[i]?FscText::tr("Unchanged"):FscText::tr("Pending"));
    }
    apply->setEnabled(ok && changed);
  }
  void run() {
    fields->setEnabled(false);
    apply->setEnabled(false);
    for (int i=0;i<names.size();++i) {
      const auto from=names[i], to=rows->item(i,1)->text();
      if (from==to) continue;
      bool ok=false;
      const auto now=existing(ok);
      std::string error;
      ok=ok && now.contains(from) && !now.contains(to);
      if (ok && pane->isRemote()) ok=engine::exclusiveRename(s8(from),s8(to),error);
      else if (ok) {
        auto a=QFile::encodeName(QDir(pane->path()).filePath(from)), b=QFile::encodeName(QDir(pane->path()).filePath(to));
#ifdef __APPLE__
        ok=renamex_np(a.constData(),b.constData(),RENAME_EXCL)==0;
#elif defined(SYS_renameat2)
        ok=::syscall(SYS_renameat2,AT_FDCWD,a.constData(),AT_FDCWD,b.constData(),1 /* RENAME_NOREPLACE */)==0;
#else
        ok=false;
#endif
      }
      if (renamed) renamed(from,to,ok);
      if (ok) fileMarks::relocate(pane->markScope(),QDir(pane->path()).filePath(from),QDir(pane->path()).filePath(to));
      rows->item(i,2)->setText(ok?FscText::tr("Done"):FscText::tr("Failed"));
      if (!ok) { rows->item(i,2)->setToolTip(u8(error)); break; }
    }
    pane->refresh();
  }
public:
  std::function<void(QString,QString,bool)> renamed;
  BatchRename(QWidget * parent,FilePanel * panel,QStringList selected)
    : QDialog(parent),pane(panel),names(selected) {
    setWindowTitle(FscText::tr("Rename multiple items"));
    resize(760,580);
    auto * layout=new QVBoxLayout(this);
    auto * form=new QFormLayout(fields);
    layout->addWidget(fields);
    auto add=[&](QString label,QLineEdit * edit,QString id) {
      edit->setObjectName(id);
      form->addRow(label,edit);
      connect(edit,&QLineEdit::textChanged,this,[this]{preview();});
    };
    add(FscText::tr("Find"),findText,"find");
    add(FscText::tr("Replace with"),replacement,"replace");
    add(FscText::tr("Prefix"),prefix,"prefix");
    add(FscText::tr("Suffix"),suffix,"suffix");
    start->setRange(0,999999999);
    start->setValue(1);
    digits->setRange(1,12);
    digits->setValue(3);
    number->setObjectName("number");
    start->setObjectName("start");
    digits->setObjectName("digits");
    keep->setChecked(true);
    form->addRow(number);
    form->addRow(FscText::tr("Start"),start);
    form->addRow(FscText::tr("Digits"),digits);
    form->addRow(keep);
    for (auto * box : {keep,number}) connect(box,&QCheckBox::toggled,this,[this]{preview();});
    for (auto * spin : {start,digits}) connect(spin,&QSpinBox::valueChanged,this,[this]{preview();});
    rows->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rows->setColumnCount(3);
    rows->setHorizontalHeaderLabels({FscText::tr("Before"),FscText::tr("After"),FscText::tr("Status")});
    rows->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    rows->setRowCount(names.size());
    for (int i=0;i<names.size();++i) for (int col=0; col<3; ++col)
      rows->setItem(i,col,new QTableWidgetItem(col==0?names[i]:QString()));
    layout->addWidget(rows);
    auto * actions=new QHBoxLayout;
    layout->addLayout(actions);
    actions->addStretch();
    auto * close=new QPushButton(FscText::tr("Close"));
    actions->addWidget(apply);
    actions->addWidget(close);
    apply->setAutoDefault(false);
    apply->setObjectName("apply");
    connect(apply,&QPushButton::clicked,this,&BatchRename::run);
    connect(close,&QPushButton::clicked,this,&QDialog::reject);
    for (const auto & entry : pane->unfilteredEntries()) taken.insert(u8(entry.name));
    supported=!pane->isRemote() || engine::exclusiveRenameSupported();
    preview();
  }
};
