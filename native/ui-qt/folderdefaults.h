#pragma once
#include "folderstyle.h"
#include "sitetemplates.h"

namespace folderDefaults {
using siteFields::Fields;
struct Effective {
  Fields values,origins;
  bool missing=false;
  void overlay(const Fields &input,const QString &source) {
    for (const auto &key:siteFields::keys()) if (input.contains(key)) {
      values.insert(key,input.value(key));
      origins.insert(key,source);
    }
  }
};
inline Effective resolve(QString folder,const Fields *pending=nullptr) {
  Effective result;
  const auto tree=folderStyle::read();
  const auto templates=siteTemplates::load();
  QString path;
  for (const auto &part:folder.split('/',Qt::SkipEmptyParts)) {
    path+=path.isEmpty()?part:"/"+part;
    auto local=(pending && folder==path)?*pending:tree.value(path).toMap().value("defaults").toMap();
    const auto id=local.value("template").toString();
    if (!id.isEmpty()) {
      if (templates.contains(id)) {
        const auto item=templates.value(id);
        result.overlay(item.fields,path+" · "+item.name);
      } else result.missing=true;
    }
    result.overlay(local,path);
  }
  return result;
}
inline void save(const QString &folder,const Fields &fields) {
  auto tree=folderStyle::read();
  auto entry=tree.value(folder).toMap();
  if (fields.isEmpty()) entry.remove("defaults"); else entry.insert("defaults",fields);
  if (entry.isEmpty()) tree.remove(folder); else tree.insert(folder,entry);
  QSettings().setValue("folderStyles",tree);
}
inline QString warning() {return FscText::tr("A folder template is missing. Review the inherited settings.");}
inline bool edit(QWidget *parent,const QString &folder) {
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Folder defaults")+" · "+folder);
  d.resize(650,380);
  auto *layout=new QVBoxLayout(&d);
  auto *choice=new QComboBox;
  choice->setObjectName("folderTemplate");
  choice->addItem(FscText::tr("Inherit"),QString());
  const auto templates=siteTemplates::load();
  for (auto i=templates.cbegin();i!=templates.cend();++i) choice->addItem(i->name,i.key());
  auto local=folderStyle::read().value(folder).toMap().value("defaults").toMap();
  const auto id=local.take("template").toString();
  if (!id.isEmpty() && !templates.contains(id)) choice->addItem(FscText::tr("Missing template"),id);
  choice->setCurrentIndex(qMax(0,choice->findData(id)));
  layout->addWidget(choice);
  auto *fields=new QPushButton(FscText::tr("Override individual fields…"));
  layout->addWidget(fields);
  auto *table=new QTableWidget(0,3);
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table->setHorizontalHeaderLabels({FscText::tr("Setting"),FscText::tr("Value"),FscText::tr("Source")});
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  layout->addWidget(table);
  auto *hint=new QLabel;
  layout->addWidget(hint);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Reset|QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto current=[&] {
    auto result=local;
    if (choice->currentIndex()>0) result.insert("template",choice->currentData());
    return result;
  };
  auto update=[&] {
    const auto pending=current();
    auto effective=resolve(folder,&pending);
    hint->setText(effective.missing?warning():QString());
    table->setRowCount(0);
    const auto presets=loadTransferPresets();
    const int protocol=effective.values.value("protocol").toInt();
    const QList<int> ports{22,22,21,80,443,21,990,443};
    for (const auto &key:siteFields::keys()) {
      const int r=table->rowCount();
      table->insertRow(r);
      auto value=effective.values.value(key);
      if (!value.isValid() && key=="port") value=ports.value(protocol,22);
      int c=0;
      for (const auto &col:{siteFields::labels()[r],siteFields::display(key,value,presets),
           effective.origins.value(key,FscText::tr("Application default")).toString()}) {
        auto *item=new QTableWidgetItem(col);
        item->setToolTip(col.toHtmlEscaped());
        table->setItem(r,c++,item);
      }
    }
  };
  QObject::connect(choice,&QComboBox::currentIndexChanged,&d,update);
  QObject::connect(fields,&QPushButton::clicked,&d,[&] {
    if (siteFields::edit(&d,{},&local,true)) update();
  });
  QObject::connect(buttons->button(QDialogButtonBox::Reset),&QPushButton::clicked,&d,[&] {
    local.clear();
    choice->setCurrentIndex(0);
    update();
  });
  QObject::connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  update();
  if (d.exec()!=QDialog::Accepted) return false;
  save(folder,current());
  return true;
}
}
