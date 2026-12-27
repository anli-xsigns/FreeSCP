#pragma once
#include <QDialogButtonBox>
#include <QComboBox>
#include <QLineEdit>
#include <QListWidget>
#include <QScrollArea>
#include <QGroupBox>
#include <QCryptographicHash>
#include <QShortcut>
#include <QMessageBox>
#include <QInputDialog>

namespace serverResources {
inline QStringList panelIds() {
  return {"system","load","processes","services","containers","cron","mounts"};
}
inline QString panelLabel(QString id) {
  return id=="system"?FscText::tr("Resources"):id=="load"?FscText::tr("Server load"):
    id=="processes"?FscText::tr("Server processes"):id=="services"?FscText::tr("System services"):
    id=="containers"?FscText::tr("Docker containers"):id=="cron"?FscText::tr("My crontab"):
    FscText::tr("Server file systems");
}
inline QString layoutKey(QString site) {
  return "dashboard/profiles/"+QCryptographicHash::hash(site.toUtf8(),QCryptographicHash::Sha256).toHex();
}
inline QStringList profileLayout(QString site) {
  if (!site.isEmpty() && QSettings().contains(layoutKey(site))) {
    QStringList panels;
    for (auto key:QSettings().value(layoutKey(site)).toStringList())
      if (panelIds().contains(key) && !panels.contains(key)) panels<<key;
    if (!panels.isEmpty()) return panels;
  }
  return {"system","load"};
}
class LayoutEditor final:public QDialog {
  QString site;
  QVariantMap presets=QSettings().value("dashboard/views").toMap();
public:
  QListWidget *list=new QListWidget;
  QComboBox *views=new QComboBox;
  QDialogButtonBox *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel|QDialogButtonBox::Reset);
  bool reset=false;
  QStringList selection() const {
    QStringList chosen;
    for (int i=0;i<list->count();++i)
      if (list->item(i)->checkState()==Qt::Checked) chosen<<list->item(i)->data(Qt::UserRole).toString();
    return chosen;
  }
  void load(QStringList chosen) {
    list->clear();
    auto order=chosen;
    for (auto key:panelIds()) if (!order.contains(key)) order.append(key);
    for (auto key:order) {
      if (!panelIds().contains(key)) continue;
      auto *item=new QListWidgetItem(panelLabel(key),list);
      item->setData(Qt::UserRole,key);
      item->setFlags((item->flags() | Qt::ItemIsUserCheckable) & ~Qt::ItemIsDropEnabled);
      item->setCheckState(chosen.contains(key)?Qt::Checked:Qt::Unchecked);
    }
    list->setCurrentRow(0);
  }
  void moveRow(int delta) {
    const int index=list->currentRow(),dest=index+delta;
    if (index<0 || dest<0 || dest>=list->count()) return;
    list->insertItem(dest,list->takeItem(index));
    list->setCurrentRow(dest);
  }
  bool saveView(QString name) {
    name=name.trimmed();
    if (name.isEmpty() || name.size()>60 || presets.contains(name) || selection().empty()) return false;
    presets[name]=selection();
    views->addItem(name);
    views->setCurrentIndex(views->count()-1);
    return true;
  }
  void accept() override {
    if (!reset && selection().empty()) return;
    QSettings settings;
    settings.setValue("dashboard/views",presets);
    if (!site.isEmpty()) {
      if (reset) settings.remove(layoutKey(site));
      else settings.setValue(layoutKey(site),selection());
    }
    QDialog::accept();
  }
  LayoutEditor(QWidget *parent,QString profile,QStringList selected):QDialog(parent),site(profile) {
    setWindowTitle(FscText::tr("Customize dashboard"));
    auto *layout=new QVBoxLayout(this);
    auto *info=new QLabel(site.isEmpty()?FscText::tr("Direct connection · Changes apply to this session."):
        FscText::tr("Apply a saved view or customize this profile."));
    info->setWordWrap(true);
    layout->addWidget(info);
    views->addItem(FscText::tr("Current view"));
    views->addItems(presets.keys());
    connect(views,&QComboBox::activated,this,[this,selected](int index){
      load(index?presets.value(views->currentText()).toStringList():selected);
    });
    layout->addWidget(views);
    list->setDragDropMode(QAbstractItemView::InternalMove);
    list->setAccessibleName(windowTitle());
    layout->addWidget(list);
    auto *row=new QHBoxLayout;
    layout->addLayout(row);
    for (int delta:{-1,1}) {
      auto *button=new QPushButton(delta<0?FscText::tr("Move up"):FscText::tr("Move down"));
      button->setAutoDefault(false);
      row->addWidget(button);
      connect(button,&QPushButton::clicked,this,[this,delta]{moveRow(delta);});
      auto *shortcut=new QShortcut(QKeySequence(delta<0?"Alt+Up":"Alt+Down"),list);
      connect(shortcut,&QShortcut::activated,button,&QPushButton::click);
    }
    auto *save=new QPushButton(FscText::tr("Save view as…"));
    row->addWidget(save);
    connect(save,&QPushButton::clicked,this,[this]{
      bool ok=false;
      auto name=QInputDialog::getText(this,windowTitle(),FscText::tr("Name"),QLineEdit::Normal,{},&ok);
      if (ok && !saveView(name)) QMessageBox::warning(this,windowTitle(),FscText::tr("Choose at least one section and a unique name of up to 60 characters."));
    });
    layout->addWidget(buttons);
    connect(buttons->button(QDialogButtonBox::Reset),&QPushButton::clicked,this,[this]{reset=true;accept();});
    connect(buttons,&QDialogButtonBox::accepted,this,&LayoutEditor::accept);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(list,&QListWidget::itemChanged,this,[this]{buttons->button(QDialogButtonBox::Ok)->setEnabled(!selection().empty());});
    load(selected);
  }
};
}
