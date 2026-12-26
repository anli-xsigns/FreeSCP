#pragma once
#include "storagehistory.h"
#include "checksums.h"
#include <QHBoxLayout>
#include <QDateTimeEdit>
#include <QRegularExpressionValidator>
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

struct OldFiles {
  QStringList paths,unknown;
  qint64 total=0;
};
inline OldFiles older(const Scan &scan,const QDateTime &before,qint64 minimum,bool bySize) {
  OldFiles result;
  for (auto it=scan.entries.begin();it!=scan.entries.end();++it) {
    if (!it->file || !under(scan.root,it.key())) continue;
    if (!it->modified.isValid() || !it->complete || it->stale) {result.unknown<<it.key(); continue;}
    if (it->modified>=before || it->own<minimum) continue;
    if (it->own>std::numeric_limits<qint64>::max()-result.total) {result.unknown<<it.key();continue;}
    result.paths<<it.key();
    result.total+=it->own;
  }
  std::sort(result.paths.begin(),result.paths.end(),[&](const QString &a,const QString &b) {
    const auto &x=*scan.entries.constFind(a),&y=*scan.entries.constFind(b);
    if (bySize && x.own!=y.own) return x.own>y.own;
    return x.modified==y.modified?a<b:x.modified<y.modified;
  });
  return result;
}
inline Choice ageReport(QWidget *parent,const Scan &scan) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Old files"));
  QVBoxLayout layout(&dialog);
  const auto now=QDateTime::fromSecsSinceEpoch(QDateTime::currentSecsSinceEpoch());
  QDateTimeEdit cutoff(now.addDays(-30));
  cutoff.setDisplayFormat("yyyy-MM-dd HH:mm:ss");
  cutoff.setCalendarPopup(true);
  layout.addWidget(&cutoff);
  QSpinBox days;
  days.setRange(0,36500);
  days.setValue(30);
  days.setPrefix(FscText::tr("Days ago: "));
  layout.addWidget(&days);
  QLineEdit minimum;
  minimum.setPlaceholderText(FscText::tr("Minimum size in bytes"));
  minimum.setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9]{0,18}"),&minimum));
  layout.addWidget(&minimum);
  QCheckBox bySize(FscText::tr("Sort by size instead of age"));
  layout.addWidget(&bySize);
  QLabel summary;
  summary.setTextFormat(Qt::PlainText);
  layout.addWidget(&summary);
  QListWidget list;
  layout.addWidget(&list);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  auto *show=buttons.addButton(FscText::tr("Show in folder"),QDialogButtonBox::ActionRole);
  auto *refresh=buttons.addButton(FscText::tr("Recheck missing metadata…"),QDialogButtonBox::ActionRole);
  layout.addWidget(&buttons);
  OldFiles found;
  auto update=[&] {
    const auto boundary=cutoff.dateTime();
    found=older(scan,boundary,minimum.text().toLongLong(),bySize.isChecked());
    summary.setText(FscText::tr("Before %1 · %2 files · %3 B · Unknown: %4")
      .arg(boundary.toString(Qt::ISODate)).arg(found.paths.size()).arg(found.total).arg(found.unknown.size())+
      " · "+unit(scan.blocks)+(complete(scan)?QString():" · "+FscText::tr("Incomplete")));
    list.clear();
    for (const auto &path:found.paths) {
      const auto node=scan.entries.value(path);
      list.addItem(node.modified.toString(Qt::ISODate)+" · "+QString::number(node.own)+" B · "+
                   QDir(scan.root).relativeFilePath(path));
    }
    list.setCurrentRow(0);
    show->setEnabled(!found.paths.isEmpty());
    refresh->setVisible(!found.unknown.isEmpty());
    refresh->setToolTip(found.unknown.join("\n").toHtmlEscaped());
  };
  QObject::connect(&days,&QSpinBox::valueChanged,&dialog,[&](int n){cutoff.setDateTime(now.addDays(-n));});
  QObject::connect(&cutoff,&QDateTimeEdit::dateTimeChanged,&dialog,[&]{
    QSignalBlocker block(days);
    days.setValue(cutoff.dateTime().daysTo(now));
    update();
  });
  QObject::connect(&minimum,&QLineEdit::textChanged,&dialog,update);
  QObject::connect(&bySize,&QCheckBox::toggled,&dialog,update);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(show,&QPushButton::clicked,&dialog,&QDialog::accept);
  QObject::connect(refresh,&QPushButton::clicked,&dialog,[&]{dialog.done(2);});
  update();
  dialog.resize(770,540);
  const auto code=dialog.exec();
  if (code==2 && !found.unknown.isEmpty()) return {storage::parent(found.unknown.first()),true};
  return {code==1?found.paths.value(list.currentRow()):QString(),false};
}

inline QList<checksums::File> candidates(const Scan &scan,bool remote) {
  QMap<qint64,QStringList> sizes;
  QSet<QString> seen;
  for (auto it=scan.entries.begin();it!=scan.entries.end();++it) {
    if (!it->file || !under(scan.root,it.key()) || it->stale || !it->complete || it->size<0) continue;
    if (!it->identity.isEmpty()) {
      if (seen.contains(it->identity)) continue;
      seen.insert(it->identity);
    }
    sizes[it->size].append(it.key());
  }
  QList<checksums::File> files;
  for (auto it=sizes.begin();it!=sizes.end();++it) {
    if (it->size()<2) continue;
    for (const auto &path:it.value()) {
      checksums::File file{path,remote};
      file.meta.size=it.key();
      files.append(file);
    }
  }
  return files;
}
inline Choice duplicates(QWidget *parent,const Scan &scan,bool remote) {
  auto files=candidates(scan,remote);
  const auto title=FscText::tr("Duplicate files");
  if (!files.isEmpty()) {
    const auto state=checksums::verify(parent,files);
    if (state!=checksums::Result::Complete) {
      if (state==checksums::Result::Incomplete)
        QMessageBox::warning(parent,title,FscText::tr("Incomplete verification. Read failed, file changed or operation cancelled."));
      return {};
    }
  }
  QMap<QPair<qint64,QByteArray>,QStringList> groups;
  for (const auto &file:files) groups[{file.meta.size,file.digest}]<<file.path;
  QDialog dialog(parent);
  dialog.setWindowTitle(title);
  QVBoxLayout layout(&dialog);
  auto *summary=new QLabel;
  layout.addWidget(summary);
  QListWidget list;
  layout.addWidget(&list);
  int number=0;
  long double savings=0;
  for (auto it=groups.begin();it!=groups.end();++it) {
    if (it->size()<2) continue;
    ++number;
    savings+=static_cast<long double>(it.key().first)*(it->size()-1);
    for (const auto &path:it.value()) {
      auto *item=new QListWidgetItem(QString("%1 · %2 B · %3").arg(number).arg(it.key().first).arg(path),&list);
      item->setData(Qt::UserRole,path);
    }
  }
  summary->setText(FscText::tr("SHA-256 · %1 groups · Estimated savings: %2 B").arg(number).arg(double(savings),0,'f',0)+
    (complete(scan)?QString():" · "+FscText::tr("Incomplete")));
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  auto *show=buttons.addButton(FscText::tr("Show in folder"),QDialogButtonBox::ActionRole);
  show->setEnabled(number>0);
  list.setCurrentRow(0);
  layout.addWidget(&buttons);
  QObject::connect(show,&QPushButton::clicked,&dialog,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  dialog.resize(680,410);
  return {dialog.exec() && list.currentItem()?list.currentItem()->data(Qt::UserRole).toString():QString(),false};
}
}
