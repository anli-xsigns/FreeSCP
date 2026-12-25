#pragma once
#include "translations.h"
#include <QAbstractButton>
#include <QFormLayout>
#include <QFrame>
#include <QKeyEvent>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QTabWidget>
#include <QTabBar>
#include <QTimer>
#include <QTableWidget>
#include <QVBoxLayout>

// Index the existing widgets. Changing categories never reconstructs a page,
// and the index never reads editable field values or saved command strings.
class PreferenceSearch final : public QWidget {
  struct Entry {
    int page;
    QString title;
    QPointer<QWidget> target;
    int subPage;
  };
  QList<Entry> entries;
  QTabWidget *tabs;
  QLineEdit *query=new QLineEdit;
  QListWidget *results=new QListWidget;
  QLabel *empty=new QLabel(FscText::tr("No matching settings"));
  QPointer<QFrame> mark;

  void indexPage(int i,QWidget *page,int sub=-1) {
    QString prefix=tabs->tabText(i);
    if (sub>=0) prefix+=" › "+static_cast<QTabWidget*>(tabs->widget(i))->tabText(sub);
    entries.append({i,prefix,page,sub});
    for (auto *widget : page->findChildren<QWidget*>()) {
      if (widget->isHidden() && widget->testAttribute(Qt::WA_WState_ExplicitShowHide)) continue;
      QString text;
      QWidget *target=widget;
      if (auto *button=qobject_cast<QAbstractButton*>(widget)) text=button->text();
      else if (auto *box=qobject_cast<QGroupBox*>(widget)) text=box->title();
      else if (auto *label=qobject_cast<QLabel*>(widget)) {
        if (label->wordWrap() || label->hasSelectedText()) continue;
        text=label->text();
        if (label->buddy()) target=label->buddy();
        else if (auto *form=qobject_cast<QFormLayout*>(label->parentWidget()->layout())) {
          int row=-1;
          QFormLayout::ItemRole role;
          form->getWidgetPosition(label,&row,&role);
          if (row>=0 && role==QFormLayout::LabelRole) {
            auto *field=form->itemAt(row,QFormLayout::FieldRole);
            if (field && field->widget()) target=field->widget();
            else if (field && field->layout() && field->layout()->count())
              target=field->layout()->itemAt(0)->widget();
          }
        }
      } else if (widget->inherits("QFontComboBox")) text=FscText::tr("Font");
      else if (widget->inherits("QSpinBox") && sub>=0) text=FscText::tr("Font size");
      text.remove('&');
      if (!text.trimmed().isEmpty() && target)
        entries.append({i,prefix+" › "+text,target,sub});
    }
  }

  bool eventFilter(QObject *watched,QEvent *event) override {
    if (watched==query && event->type()==QEvent::KeyPress) {
      auto *key=static_cast<QKeyEvent*>(event);
      if (key->key()==Qt::Key_Return || key->key()==Qt::Key_Enter || key->key()==Qt::Key_Down) {
        if (results->count()) results->setCurrentRow(0);
        return true;
      }
    }
    return QWidget::eventFilter(watched,event);
  }

  void showEntry(int row) {
    if (mark) delete mark.data();
    if (row<0) return;
    const auto &entry=entries.at(results->item(row)->data(Qt::UserRole).toInt());
    tabs->setCurrentIndex(entry.page);
    if (entry.subPage>=0) static_cast<QTabWidget*>(tabs->currentWidget())->setCurrentIndex(entry.subPage);
    auto *target=entry.target.data();
    if (!target || target==tabs->currentWidget()) return;
    mark=new QFrame(target);
    mark->setObjectName("settingHighlight");
    mark->setAttribute(Qt::WA_TransparentForMouseEvents);
    mark->setStyleSheet("QFrame#settingHighlight { background:transparent; border:2px solid palette(highlight); }");
    mark->setGeometry(target->rect());
    mark->show();
    QTimer::singleShot(0,mark,[target,frame=mark]{ frame->setGeometry(target->rect()); });
    QTimer::singleShot(3000,mark,&QObject::deleteLater);
    if (target->isEnabled()) target->setFocus(Qt::ShortcutFocusReason);
  }
  void filter() {
    QSignalBlocker block(results);
    results->clear();
    auto text=query->text().trimmed();
    int selected=-1;
    for (int i=0;i<entries.size();++i) {
      const auto &entry=entries[i];
      if (text.isEmpty() && entry.target!=tabs->widget(entry.page)) continue;
      if (!entry.title.contains(text,Qt::CaseInsensitive)) continue;
      auto *item=new QListWidgetItem(entry.title,results);
      item->setData(Qt::UserRole,i);
      item->setToolTip(entry.title);
      if (entry.page==tabs->currentIndex() && selected<0) selected=results->count()-1;
    }
    empty->setVisible(!results->count());
    results->setCurrentRow(text.isEmpty()? selected : -1);
    if (mark) delete mark.data();
  }
public:
  explicit PreferenceSearch(QTabWidget *pages) : tabs(pages) {
    tabs->tabBar()->hide();
    for (int i=0;i<tabs->count();++i) {
      if (auto *sub=qobject_cast<QTabWidget*>(tabs->widget(i))) {
        entries.append({i,tabs->tabText(i),sub,-1});
        for (int j=0;j<sub->count();++j) indexPage(i,sub->widget(j),j);
      } else indexPage(i,tabs->widget(i));
    }
    auto *layout=new QVBoxLayout(this);
    layout->setContentsMargins(0,0,0,0);
    query->setObjectName("settingsSearch");
    query->setClearButtonEnabled(true);
    query->setPlaceholderText(FscText::tr("Search settings"));
    results->setObjectName("settingsResults");
    results->setWordWrap(true);
    empty->setObjectName("settingsEmpty");
    layout->addWidget(query);
    layout->addWidget(empty);
    layout->addWidget(results);
    setFixedWidth(225);
    connect(query,&QLineEdit::textChanged,this,[this]{filter();});
    connect(results,&QListWidget::currentRowChanged,this,[this](int row){showEntry(row);});
    query->installEventFilter(this);
    filter();
  }
  void invalid(QWidget *page) {
    tabs->setCurrentWidget(page);
    query->clear();
    filter();
    if (auto *table=page->findChild<QTableWidget*>()) table->setFocus();
  }
};
