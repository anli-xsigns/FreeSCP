#pragma once
#include "storageanalysis.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QVBoxLayout>

namespace storage {
struct Ranked { QString path; qint64 value; };
struct Ranking {
  QList<Ranked> rows;
  QSet<QString> missing;
};
inline Ranking rank(const Scan &scan)
{
  Ranking result;
  for (auto it=scan.entries.begin();it!=scan.entries.end();++it) {
    if (it.key()==scan.root || !under(scan.root,it.key()) || !it->file) continue;
    if (!it->complete || it->stale) result.missing.insert(it.key());
    else result.rows.append({it.key(),it->own});
  }
  std::sort(result.rows.begin(),result.rows.end(),[](const Ranked &a,const Ranked &b) {
    return a.value==b.value?a.path<b.path:a.value>b.value;
  });
  return result;
}
inline QString unit(bool blocks) {return blocks?FscText::tr("Disk usage"):FscText::tr("File size");}

struct Choice {QString path; bool refresh=false;};
inline Choice ranking(QWidget *parent,const Scan &scan)
{
  const auto result=rank(scan);
  const auto root=scan.entries.value(scan.root);
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Largest files"));
  QVBoxLayout layout(&dialog);
  QLabel title;
  title.setTextFormat(Qt::PlainText);
  title.setText(scan.root+" · "+unit(scan.blocks)+" · "+
    (scan.cancelled || !root.complete || root.stale || !result.missing.isEmpty()?FscText::tr("Incomplete"):FscText::tr("Measured")));
  layout.addWidget(&title);
  QSpinBox count;
  count.setRange(1,10000);
  count.setValue(100);
  count.setPrefix(FscText::tr("Maximum results: "));
  layout.addWidget(&count);
  QTableWidget table(0,2);
  table.setHorizontalHeaderLabels({FscText::tr("Relative path"),unit(scan.blocks)+" (B)"});
  table.horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
  table.horizontalHeader()->setSectionResizeMode(1,QHeaderView::ResizeToContents);
  table.setSelectionBehavior(QAbstractItemView::SelectRows);
  table.setSelectionMode(QAbstractItemView::SingleSelection);
  table.setEditTriggers(QAbstractItemView::NoEditTriggers);
  layout.addWidget(&table);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  auto *show=buttons.addButton(FscText::tr("Show in folder"),QDialogButtonBox::ActionRole);
  auto *refresh=buttons.addButton(FscText::tr("Recheck incomplete branch"),QDialogButtonBox::ActionRole);
  refresh->setVisible(!root.complete || root.stale || scan.cancelled || !result.missing.isEmpty());
  auto missing=result.missing.values();
  missing.sort();
  QLabel hint;
  hint.setTextFormat(Qt::PlainText);
  if (!missing.isEmpty()) {
    hint.setText(FscText::tr("Missing or stale values: %1 · %2").arg(missing.size()).arg(missing.first()));
    hint.setToolTip(missing.join("\n").toHtmlEscaped());
    layout.addWidget(&hint);
  }
  layout.addWidget(&buttons);
  auto update=[&] {
    const int n=qMin(count.value(),int(result.rows.size()));
    table.setRowCount(n);
    for (int i=0;i<n;++i) {
      const auto &entry=result.rows[i];
      table.setItem(i,0,new QTableWidgetItem(QDir(scan.root).relativeFilePath(entry.path)));
      table.setItem(i,1,new QTableWidgetItem(QString::number(entry.value)));
    }
    if (n) table.selectRow(0);
    show->setEnabled(n>0);
  };
  QObject::connect(&count,&QSpinBox::valueChanged,&dialog,update);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(show,&QPushButton::clicked,&dialog,&QDialog::accept);
  QObject::connect(&table,&QTableWidget::cellDoubleClicked,&dialog,&QDialog::accept);
  QObject::connect(refresh,&QPushButton::clicked,&dialog,[&]{dialog.done(2);});
  update();
  dialog.resize(720,480);
  const int code=dialog.exec();
  if (code==2) return {missing.isEmpty()?scan.root:storage::parent(missing.first()),true};
  if (code==1 && table.currentRow()>=0) return {result.rows[table.currentRow()].path,false};
  return {};
}
}
