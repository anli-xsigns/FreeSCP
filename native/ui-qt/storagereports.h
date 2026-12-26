#pragma once
#include "storagehistory.h"
#include <QHBoxLayout>
#include <QListWidget>

namespace storage {
inline QList<Ranked> folders(const Scan &scan,const QString &root,bool direct) {
  QList<Ranked> rows;
  for (auto it=scan.entries.begin();it!=scan.entries.end();++it) {
    if (!it->folder || it.key()==root || !under(root,it.key()) || (direct && parent(it.key())!=root)) continue;
    rows.append({it.key(),it->complete && !it->stale?it->total:-1});
  }
  std::sort(rows.begin(),rows.end(),[](const Ranked &a,const Ranked &b){
    return a.value==b.value?a.path<b.path:a.value>b.value;
  });
  return rows;
}
inline void folderReport(QWidget *parent,const Scan &scan) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Largest folders"));
  QVBoxLayout layout(&dialog);
  QCheckBox direct(FscText::tr("Direct subfolders only"));
  QLabel summary;
  summary.setTextFormat(Qt::PlainText);
  layout.addWidget(&summary);
  layout.addWidget(&direct);
  QTableWidget table(0,2);
  table.setHorizontalHeaderLabels({FscText::tr("Relative path"),unit(scan.blocks)+" (B)"});
  table.horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
  table.horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
  table.verticalHeader()->hide();
  table.setSelectionBehavior(QAbstractItemView::SelectRows);
  table.setSelectionMode(QAbstractItemView::SingleSelection);
  table.setEditTriggers(QAbstractItemView::NoEditTriggers);
  layout.addWidget(&table);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  auto *back=buttons.addButton(FscText::tr("Back"),QDialogButtonBox::ActionRole);
  auto *open=buttons.addButton(FscText::tr("Open folder"),QDialogButtonBox::ActionRole);
  layout.addWidget(&buttons);
  struct Level {QString root; bool direct; int selected;};
  QList<Level> previous;
  QString root=scan.root;
  QList<Ranked> rows;
  auto render=[&](int selected) {
    rows=folders(scan,root,direct.isChecked());
    const auto node=scan.entries.value(root);
    summary.setText(root+" · "+(node.complete && !node.stale?QString::number(node.total)+" B":FscText::tr("Incomplete")));
    table.setRowCount(rows.size());
    for (int i=0;i<rows.size();++i) {
      table.setItem(i,0,new QTableWidgetItem(QDir(root).relativeFilePath(rows[i].path)));
      table.setItem(i,1,new QTableWidgetItem(rows[i].value<0?FscText::tr("Incomplete"):QString::number(rows[i].value)));
    }
    if (!rows.isEmpty()) table.selectRow(selected);
    open->setEnabled(!rows.isEmpty());
    back->setEnabled(!previous.isEmpty());
  };
  auto descend=[&] {
    const int index=table.currentRow();
    if (index<0) return;
    previous.append({root,direct.isChecked(),index});
    root=rows[index].path;
    render(0);
  };
  QObject::connect(&direct,&QCheckBox::toggled,&dialog,[&]{render(0);});
  QObject::connect(open,&QPushButton::clicked,&dialog,descend);
  QObject::connect(&table,&QTableWidget::cellDoubleClicked,&dialog,descend);
  QObject::connect(back,&QPushButton::clicked,&dialog,[&]{
    const auto level=previous.takeLast();
    root=level.root;
    QSignalBlocker block(direct);
    direct.setChecked(level.direct);
    render(level.selected);
  });
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  render(0);
  dialog.resize(720,460);
  dialog.exec();
}

struct TypeGroup {QStringList paths; qint64 total=0; int missing=0;};
struct Distribution {QMap<QString,TypeGroup> groups; qint64 total=0; int missing=0;};
inline Distribution types(const Scan &scan) {
  Distribution result;
  for (auto it=scan.entries.begin();it!=scan.entries.end();++it) {
    if (!it->file || !under(scan.root,it.key())) continue;
    const auto name=QFileInfo(it.key()).fileName();
    const auto dot=name.lastIndexOf('.');
    const QString suffix=dot<=0?QString():name.mid(dot+1).toCaseFolded();
    auto &group=result.groups[suffix];
    group.paths<<it.key();
    if (!it->complete || it->stale || it->total>std::numeric_limits<qint64>::max()-result.total) {
      ++group.missing;
      ++result.missing;
    } else {
      group.total+=it->total;
      result.total+=it->total;
    }
  }
  return result;
}

inline Choice typeReport(QWidget *parent,const Scan &scan) {
  const auto data=types(scan);
  const auto keys=data.groups.keys();
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Usage by file type"));
  QVBoxLayout layout(&dialog);
  auto difference=scan.entries.value(scan.root).total-data.total;
  auto *summary=new QLabel;
  summary->setTextFormat(Qt::PlainText);
  summary->setText(unit(scan.blocks)+" · "+FscText::tr("Files: %1 B · Missing values: %2 · Unassigned: %3")
    .arg(data.total).arg(data.missing).arg(complete(scan) && difference>=0?QString::number(difference)+" B":FscText::tr("Unknown")));
  layout.addWidget(summary);
  QTableWidget table(keys.size(),5);
  table.setHorizontalHeaderLabels({FscText::tr("Type"),FscText::tr("Files"),FscText::tr("Bytes"),"%",FscText::tr("Unknown")});
  table.horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table.setEditTriggers(QAbstractItemView::NoEditTriggers);
  table.setSelectionMode(QAbstractItemView::SingleSelection);
  table.setSelectionBehavior(QAbstractItemView::SelectRows);
  layout.addWidget(&table);
  for (int i=0;i<keys.size();++i) {
    const auto &group=data.groups[keys[i]];
    const QStringList cells={keys[i].isEmpty()?FscText::tr("No extension"):"."+keys[i],
      QString::number(group.paths.size()),QString::number(group.total),
      data.total?QString::number(group.total*100.0/data.total,'f',2):QString("—"),QString::number(group.missing)};
    for (int c=0;c<cells.size();++c) table.setItem(i,c,new QTableWidgetItem(cells[c]));
  }
  QListWidget files;
  layout.addWidget(&files);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  auto *show=buttons.addButton(FscText::tr("Show in folder"),QDialogButtonBox::ActionRole);
  layout.addWidget(&buttons);
  auto update=[&] {
    files.clear();
    const int row=table.currentRow();
    if (row>=0) for (const auto &path:data.groups.value(keys[row]).paths) {
      auto *item=new QListWidgetItem(QDir(scan.root).relativeFilePath(path),&files);
      item->setData(Qt::UserRole,path);
    }
    files.setCurrentRow(0);
    show->setEnabled(files.count()>0);
  };
  QObject::connect(&table,&QTableWidget::itemSelectionChanged,&dialog,update);
  QObject::connect(show,&QPushButton::clicked,&dialog,&QDialog::accept);
  QObject::connect(&files,&QListWidget::itemDoubleClicked,&dialog,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  if (!keys.isEmpty()) table.selectRow(0);
  update();
  dialog.resize(700,520);
  return {dialog.exec() && files.currentItem()?files.currentItem()->data(Qt::UserRole).toString():QString(),false};
}
}
