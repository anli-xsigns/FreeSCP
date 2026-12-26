#pragma once
#include "sitefields.h"
#include <QInputDialog>

namespace siteTemplates {
using siteFields::Fields;
struct Item { QString name; Fields fields; };
inline QMap<QString,Item> load() {
  QSettings s;
  s.beginGroup("siteTemplates");
  QMap<QString,Item> items;
  for (const auto &id:s.childGroups()) {
    if (QUuid(id).isNull()) continue;
    s.beginGroup(id);
    Item item{s.value("name").toString().trimmed(),{}};
    for (const auto &key:siteFields::keys())
      if (s.contains(key)) item.fields.insert(key,s.value(key));
    s.endGroup();
    if (!item.name.isEmpty() && !item.fields.isEmpty()) items.insert(id,item);
  }
  return items;
}
inline void save(const QString &id,const Item &item) {
  QSettings s;
  s.beginGroup("siteTemplates/"+id);
  s.remove("");
  s.setValue("name",item.name);
  for (const auto &key:siteFields::keys()) if (item.fields.contains(key)) s.setValue(key,item.fields[key]);
}
inline Fields choose(QWidget *parent,const QString &source) {
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Connection templates"));
  auto *layout=new QVBoxLayout(&dlg);
  auto *templates=new QComboBox;
  templates->setObjectName("templates");
  layout->addWidget(templates);
  auto *table=new QTableWidget(0,2);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table->setHorizontalHeaderLabels({FscText::tr("Setting"),FscText::tr("Value")});
  layout->addWidget(table);
  auto *message=new QLabel;
  message->setWordWrap(true);
  layout->addWidget(message);
  auto *commands=new QGridLayout;
  layout->addLayout(commands);
  auto button=[&](QString key,QString title,int row,int column) {
    auto *b=new QPushButton(title);
    b->setObjectName("template_"+key);
    commands->addWidget(b,row,column);
    return b;
  };
  auto *create=button("new",FscText::tr("New"),0,0);
  auto *from=button("from",FscText::tr("From connection…"),0,1);
  from->setEnabled(!source.isEmpty());
  auto *edit=button("edit",FscText::tr("Edit"),0,2);
  auto *rename=button("rename",FscText::tr("Rename"),1,0);
  auto *copy=button("copy",FscText::tr("Duplicate"),1,1);
  auto *remove=button("delete",FscText::tr("Delete"),1,2);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
  auto *apply=buttons->addButton(FscText::tr("Use for new connection"),QDialogButtonBox::AcceptRole);
  layout->addWidget(buttons);
  const auto presets=loadTransferPresets();
  auto items=load();
  auto id=[&]{return templates->currentData().toString();};
  auto update=[&] {
    message->clear();
    for (auto *b:{apply,rename,edit,copy,remove}) b->setEnabled(!id().isEmpty());
    const auto values=items.value(id()).fields;
    table->setRowCount(0);
    for (const auto &key:siteFields::keys()) {
      if (!values.contains(key)) continue;
      const int row=table->rowCount();
      table->insertRow(row);
      table->setItem(row,0,new QTableWidgetItem(siteFields::labels()[siteFields::keys().indexOf(key)]));
      table->setItem(row,1,new QTableWidgetItem(siteFields::display(key,values[key],presets)));
    }
    const auto preset=values.value("preset").toString();
    if (!preset.isEmpty() && !presets.contains(preset)) {
      message->setText(FscText::tr("The transfer preset is missing. Edit the template first."));
      apply->setEnabled(false);
    }
  };
  auto refresh=[&](const QString &active) {
    QSignalBlocker block(templates);
    templates->clear();
    for (auto i=items.cbegin();i!=items.cend();++i) templates->addItem(i->name,i.key());
    if (!active.isEmpty()) templates->setCurrentIndex(templates->findData(active));
    update();
  };
  auto persist=[&](QString target,Item item,bool askName) {
    if (askName) {
      bool ok=false;
      const auto name=QInputDialog::getText(&dlg,dlg.windowTitle(),FscText::tr("Template name"),
                                             QLineEdit::Normal,item.name,&ok).simplified();
      if (!ok || name.isEmpty()) return;
      for (auto i=items.cbegin();i!=items.cend();++i) {
        if (i.key()!=target && siteTags::normalized(i->name)==siteTags::normalized(name)) {
          message->setText(FscText::tr("A template with this name already exists."));
          return;
        }
      }
      item.name=name;
    }
    if (target.isEmpty()) target=QUuid::createUuid().toString(QUuid::WithoutBraces);
    save(target,item);
    items.insert(target,item);
    refresh(target);
  };
  auto configure=[&](QString target,Item item) {
    if (siteFields::edit(&dlg,{},&item.fields)) persist(target,item,target.isEmpty());
  };
  QObject::connect(templates,&QComboBox::currentIndexChanged,&dlg,update);
  QObject::connect(create,&QPushButton::clicked,&dlg,[&]{configure({},{{},{{"protocol",0},{"port",22}}});});
  QObject::connect(from,&QPushButton::clicked,&dlg,[&]{configure({},{{},siteFields::read(source)});});
  QObject::connect(edit,&QPushButton::clicked,&dlg,[&]{configure(id(),items.value(id()));});
  QObject::connect(rename,&QPushButton::clicked,&dlg,[&]{persist(id(),items.value(id()),true);});
  QObject::connect(copy,&QPushButton::clicked,&dlg,[&]{persist({},items.value(id()),true);});
  QObject::connect(remove,&QPushButton::clicked,&dlg,[&] {
    if (QMessageBox::question(&dlg,dlg.windowTitle(),FscText::tr("Delete this template?"),
                              QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QSettings().remove("siteTemplates/"+id());
    items.remove(id());
    refresh({});
  });
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  refresh({});
  return dlg.exec()==QDialog::Accepted?items.value(id()).fields:Fields{};
}
}
