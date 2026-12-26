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
}
