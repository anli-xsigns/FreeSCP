#pragma once
#include "translations.h"
#include "iconsizes.h"
#include <QDialogButtonBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSettings>
#include <QToolBar>
#include <QToolButton>
#include <QWidgetAction>

class ToolbarLayout final : public QObject {
  QToolBar *bar;
  QString key;
  QStringList defaults, order;
  QMap<QString,QAction*> commands;

  void apply(QStringList requested) {
    for (auto *a : bar->actions()) {
      bar->removeAction(a);
      if (a->isSeparator()) a->deleteLater();
    }
    order.clear();
    for (const auto &id : requested) {
      if (id=="-") bar->addSeparator();
      else if (commands.contains(id) && !order.contains(id)) bar->addAction(commands[id]);
      else continue;
      order.append(id);
    }
    resizeIcons(bar->iconSize());
  }

public:
  ToolbarLayout(QToolBar *target, QString name, QStringList ids)
    : QObject(target), bar(target), key("toolbars/"+name) {
    bar->setObjectName(name+"Toolbar");
    for (auto *action : bar->actions()) {
      if (action->isSeparator()) { defaults<<"-"; continue; }
      Q_ASSERT(!ids.isEmpty());
      auto id=ids.takeFirst();
      defaults<<id;
      commands[id]=action;
      action->setObjectName(name+"."+id);
      if (auto *widget=qobject_cast<QWidgetAction*>(action)) {
        auto *button=qobject_cast<QToolButton*>(widget->defaultWidget());
        action->setText(button->text().isEmpty() ? button->toolTip() : button->text());
        action->setIcon(button->icon());
      }
    }
    Q_ASSERT(ids.isEmpty());
    order=defaults;
    if (QSettings().contains(key)) apply(QSettings().value(key).toStringList());
    auto *custom=new QAction(FscText::tr("Customize toolbar…"),bar);
    connect(custom,&QAction::triggered,this,[this]{ customize(); });
    bar->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(bar,&QWidget::customContextMenuRequested,this,[this,custom](QPoint pos) {
      QMenu menu;
      menu.addAction(custom);
      menu.exec(bar->mapToGlobal(pos));
    });
  }

  // Embedded toolbars cannot put QWidgetActions into Qt's overflow popup.
  void resizeIcons(QSize size) {
    const auto font=iconsizes::toolbarFont(iconsizes::fontIndex());
    bar->setFont(font);
    bar->setIconSize(size);
    for(auto *a:bar->actions())
      if(auto *b=qobject_cast<QToolButton*>(bar->widgetForAction(a))) iconsizes::fit(b,size,font);
    for (auto *a : commands)
      if (auto *widget=qobject_cast<QWidgetAction*>(a))
        static_cast<QToolButton*>(widget->defaultWidget())->setIconSize(size);
  }

  void populate(QMenu *menu) {
    menu->clear();
    for (auto id : order) {
      if (id=="-") { menu->addSeparator(); continue; }
      auto *a=commands[id];
      if (auto *widget=qobject_cast<QWidgetAction*>(a)) {
        auto *b=qobject_cast<QToolButton*>(widget->defaultWidget());
        if (b->menu()) {
          auto *entry=menu->addAction(b->icon(),a->text());
          entry->setMenu(b->menu());
        } else {
          auto *entry=menu->addAction(b->icon(),b->toolTip(),b,&QToolButton::click);
          entry->setEnabled(b->isEnabled());
          entry->setCheckable(b->isCheckable());
          entry->setChecked(b->isChecked());
        }
      } else menu->addAction(a);
    }
    menu->addSeparator();
    menu->addAction(FscText::tr("Customize toolbar…"),this,[this]{ customize(); });
  }

  void customize() {
    QDialog dialog(bar);
    dialog.setWindowTitle(FscText::tr("Customize toolbar…"));
    auto *outer=new QVBoxLayout(&dialog);
    auto *row=new QHBoxLayout;
    outer->addLayout(row);
    auto *available=new QListWidget;
    auto *selected=new QListWidget;
    selected->setObjectName("layoutOrder");
    available->setObjectName("layoutAvailable");
    auto *tools=new QVBoxLayout;
    row->addWidget(available);
    row->addLayout(tools);
    row->addWidget(selected);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    outer->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    auto draft=order;
    auto draw=[&](int index) {
      available->clear();
      selected->clear();
      auto add=[&](QListWidget *list,QString id) {
        auto *a=commands.value(id);
        auto *item=new QListWidgetItem(a ? a->icon() : QIcon(),a ? a->text() : FscText::tr("Separator"),list);
        item->setData(Qt::UserRole,id);
      };
      for (auto id : commands.keys()) if (!draft.contains(id)) add(available,id);
      add(available,"-");
      for (auto id : draft) add(selected,id);
      available->setCurrentRow(0);
      selected->setCurrentRow(qMin(index,int(draft.size())-1));
    };
    auto button=[&](QString id,QString label,auto fn) {
      auto *b=new QPushButton(label);
      b->setObjectName(id);
      tools->addWidget(b);
      connect(b,&QPushButton::clicked,&dialog,[&,fn]{fn(selected->currentRow());});
    };
    button("insert",FscText::tr("Add"),[&](int i) {
      draft.insert(i+1,available->currentItem()->data(Qt::UserRole).toString()); draw(i+1);
    });
    button("remove",FscText::tr("Remove"),[&](int i){ if(i>=0){draft.removeAt(i); draw(i);} });
    button("up",FscText::tr("Up"),[&](int i){ if(i>0){draft.move(i,i-1); draw(i-1);} });
    button("down",FscText::tr("Down"),[&](int i){ if(i>=0 && i+1<draft.size()){draft.move(i,i+1); draw(i+1);} });
    button("defaults",FscText::tr("Restore defaults"),[&](int){ draft=defaults; draw(0); });
    draw(0);
    if (dialog.exec()==QDialog::Accepted) {
      apply(draft);
      if (order==defaults) QSettings().remove(key);
      else QSettings().setValue(key,order);
    }
  }
};
