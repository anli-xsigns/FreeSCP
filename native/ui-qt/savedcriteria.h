#pragma once
#include "translations.h"
#include <QSettings>
#include <QComboBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <functional>

// Only explicit criteria enter settings. Paths, endpoints and contents stay in the dialog.
class SavedCriteria : public QWidget {
  QString key;
  QComboBox *items=new QComboBox;
  QLineEdit *name=new QLineEdit;
  QVariantMap records;
  std::function<QStringList()> capture;
  std::function<void(QStringList)> restore;
  void refresh(QString selected) {
    items->clear();
    items->addItems(records.keys());
    items->setCurrentIndex(items->findText(selected));
    name->setText(selected);
  }
public:
  SavedCriteria(bool search,std::function<QStringList()> read,std::function<void(QStringList)> write)
    :key(search?"criteria/search":"criteria/filter"), records(QSettings().value(key).toMap()),
     capture(read),restore(write) {
    auto *box=new QVBoxLayout(this);
    box->setContentsMargins(0,0,0,0);
    auto *fields=new QHBoxLayout;
    const auto label=search?FscText::tr("Saved searches"):FscText::tr("Saved list filters");
    fields->addWidget(new QLabel(label));
    items->setAccessibleName(label);
    items->setObjectName("savedCriteria");
    fields->addWidget(items,1);
    name->setPlaceholderText(FscText::tr("New name"));
    name->setAccessibleName(name->placeholderText());
    name->setObjectName("criteriaName");
    fields->addWidget(name,1);
    box->addLayout(fields);
    auto *buttons=new QHBoxLayout;
    box->addLayout(buttons);
    auto button=[&](QString id,QString text) {
      auto *b=new QPushButton(text);
      b->setAutoDefault(false);
      b->setObjectName(id);
      buttons->addWidget(b);
      return b;
    };
    auto *load=button("criteriaLoad",FscText::tr("Load"));
    auto *save=button("criteriaSave",FscText::tr("Save as"));
    auto *rename=button("criteriaRename",FscText::tr("Rename"));
    auto *update=button("criteriaUpdate",FscText::tr("Update"));
    auto *remove=button("criteriaRemove",FscText::tr("Delete"));
    auto state=[=]{
      const bool exists=items->currentIndex()>=0;
      const QString next=name->text().trimmed();
      const bool unique=!next.isEmpty() && !records.keys().contains(next,Qt::CaseInsensitive);
      load->setEnabled(exists);
      save->setEnabled(unique);
      rename->setEnabled(exists && unique);
      update->setEnabled(exists && next==items->currentText());
      remove->setEnabled(exists && next==items->currentText());
    };
    connect(items,&QComboBox::currentTextChanged,name,&QLineEdit::setText);
    connect(items,&QComboBox::currentIndexChanged,this,state);
    connect(name,&QLineEdit::textChanged,this,state);
    for (auto *b:{load,save,rename,update,remove}) connect(b,&QPushButton::clicked,this,[=]{
      auto old=items->currentText(),next=name->text().trimmed();
      if (b==load) { restore(records.value(old).toStringList()); return; }
      if (b==remove) { records.remove(old); next.clear(); }
      else if (b==rename) { auto value=records.take(old); records.insert(next,value); }
      else records.insert(next,capture());
      QSettings().setValue(key,records);
      refresh(next);
    });
    refresh({});
    state();
  }
};
