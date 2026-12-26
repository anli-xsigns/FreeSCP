#pragma once
#include "transferhistory.h"
#include "fileundo.h"
#include <QTreeWidget>

// The stored schema has no engine errors, command lines, session options or undo tokens.
class OperationHistory {
  struct Event {
    QDateTime time;
    QString group,site,action,source,target,result,transfer,related;
    quint64 token=0;
  };
  QList<Event> events;
  std::unique_ptr<QSettings> db;
  bool retain=false;
  int limit=500;
  QTimer flush;
  static QString safe(QString text) {
    static const QRegularExpression secret(
      R"((://|[?&](?:key|sig|token)=|(?:password|passphrase|secret|authorization|token|private.key)\s*[:=]|[\r\n]))",
      QRegularExpression::CaseInsensitiveOption);
    return text.contains(secret)?QStringLiteral("[redacted]"):text;
  }
  void save() {
    flush.stop();
    if (!db) return;
    db->setValue("keep",retain);
    db->setValue("limit",limit);
    if (!retain || events.isEmpty()) db->remove("items");
    else {
      QJsonArray items;
      for (const auto &e:events)
        items.append(QJsonArray{e.time.toMSecsSinceEpoch(),e.group,e.site,e.action,e.source,e.target,e.result,e.transfer,e.related});
      db->setValue("items",QJsonDocument(items).toJson(QJsonDocument::Compact));
    }
    db->sync();
  }
public:
  static QString group() {return QUuid::createUuid().toString(QUuid::WithoutBraces);}
  void open(QString dir) {
    if (dir.isEmpty()) return;
    db=std::make_unique<QSettings>(dir+"/file-actions.ini",QSettings::IniFormat);
    db->setFallbacksEnabled(false);
    retain=db->value("keep",false).toBool();
    limit=qBound(1,db->value("limit",500).toInt(),5000);
    if (retain) for (auto value:QJsonDocument::fromJson(db->value("items").toByteArray()).array()) {
      auto row=value.toArray();
      if (row.size()!=9 || events.size()>=limit) continue;
      events.append(Event{QDateTime::fromMSecsSinceEpoch(row[0].toInteger()),row[1].toString(),row[2].toString(),
         row[3].toString(),row[4].toString(),row[5].toString(),row[6].toString(),row[7].toString(),row[8].toString()});
    }
    flush.setSingleShot(true);
    QObject::connect(&flush,&QTimer::timeout,&flush,[this]{save();});
  }
  ~OperationHistory() { if (flush.isActive()) save(); }
  void add(QString bundle,QString site,QString action,QString source,QString target,
           QString result,quint64 token=0,QString transfer={},QString related={}) {
    events.prepend(Event{QDateTime::currentDateTime(),bundle.isEmpty()?group():bundle,safe(site),action,
                         safe(source),safe(target),result,transfer,related,token});
    while (events.size()>limit) events.removeLast();
    if (retain && !flush.isActive()) flush.start(400);
  }
  void undoResult(quint64 token,QString from,QString to,bool ok) {
    for (const auto &e:std::as_const(events)) if (e.token==token && e.source==safe(to)) {
      const auto site=e.site,original=e.group;
      add({},site,FscText::tr("Undo file action"),from,to,ok?FscText::tr("Success"):FscText::tr("Failed"),0,{},original);
      return;
    }
  }
  void show(QWidget *parent,FileUndo &undo,QAction *undoAction,transfer::History &transfers) {
    QDialog dialog(parent);
    dialog.resize(1050,540);
    dialog.setWindowTitle(FscText::tr("File operations"));
    auto *layout=new QVBoxLayout(&dialog);
    auto *filters=new QHBoxLayout;
    layout->addLayout(filters);
    auto *start=new QDateEdit(QDate::currentDate().addYears(-10));
    auto *end=new QDateEdit(QDate::currentDate());
    for (auto *date:{start,end}) {
      date->setCalendarPopup(true);
      const auto text=date==start?FscText::tr("From"):FscText::tr("To");
      date->setAccessibleName(text);
      filters->addWidget(new QLabel(text));
      filters->addWidget(date);
    }
    auto box=[&](QString title,QString name) {
      auto *combo=new QComboBox;
      combo->setObjectName(name);
      combo->setAccessibleName(title);
      combo->addItem(title);
      filters->addWidget(combo);
      return combo;
    };
    auto *site=box(FscText::tr("All connections"),"historySite");
    auto *action=box(FscText::tr("All actions"),"historyAction");
    auto *result=box(FscText::tr("All results"),"historyResult");
    auto *tree=new QTreeWidget;
    tree->setHeaderLabels({FscText::tr("Time"),FscText::tr("Connection"),FscText::tr("Action"),
      FscText::tr("Source"),FscText::tr("Target"),FscText::tr("Result"),FscText::tr("Group"),FscText::tr("Undo of")});
    layout->addWidget(tree);
    auto *footer=new QHBoxLayout;
    layout->addLayout(footer);
    auto *keep=new QCheckBox(FscText::tr("Save file history locally"));
    keep->setChecked(retain);
    keep->setEnabled(bool(db));
    auto *maxRows=new QSpinBox;
    maxRows->setRange(1,5000);
    maxRows->setValue(limit);
    maxRows->setAccessibleName(FscText::tr("Maximum entries"));
    footer->addWidget(keep);
    footer->addWidget(new QLabel(maxRows->accessibleName()));
    footer->addWidget(maxRows);
    auto button=[&](QString id,QString title) {
      auto *b=new QPushButton(title);
      b->setObjectName(id);
      b->setAutoDefault(false);
      footer->addWidget(b);
      return b;
    };
    auto *clear=button("historyClear",FscText::tr("Clear history"));
    auto *revert=button("historyUndo",FscText::tr("Undo file action"));
    auto *link=button("historyTransfer",FscText::tr("Transfer history…"));
    auto *close=button("historyClose",FscText::tr("Close"));
    auto state=[&] {
      auto *item=tree->currentItem();
      revert->setEnabled(item && undo.available(item->data(0,Qt::UserRole).toULongLong()));
      link->setEnabled(item && !item->data(1,Qt::UserRole).toString().isEmpty());
    };
    auto reload=[&] {
      tree->clear();
      QHash<QString,QTreeWidgetItem*> parents;
      for (const auto &e:events) {
        auto match=[](QComboBox *c,const QString &text) {
          if (c->findText(text)<0) c->addItem(text);
          return c->currentIndex()==0 || c->currentText()==text;
        };
        const bool a=match(site,e.site),b=match(action,e.action),c=match(result,e.result);
        if (!a || !b || !c || e.time.date()<start->date() || e.time.date()>end->date()) continue;
        auto &row=parents[e.group];
        if (!row) row=new QTreeWidgetItem(tree,{e.time.toString("yyyy-MM-dd HH:mm:ss"),e.site,e.action,{},{},{},e.group.left(8)});
        auto *item=new QTreeWidgetItem(row,{e.time.toString("HH:mm:ss"),e.site,e.action,e.source,e.target,e.result,
                                          e.group.left(8),e.related.left(8)});
        for (int i:{3,4}) item->setToolTip(i,Qt::convertFromPlainText(item->text(i)));
        item->setData(0,Qt::UserRole,e.token);
        item->setData(1,Qt::UserRole,e.transfer);
        if (e.token) row->setData(0,Qt::UserRole,e.token);
        row->setText(5,row->childCount()==1 || row->text(5)==e.result?e.result:FscText::tr("Partial"));
        if (row->childCount()==1) row->setExpanded(true);
      }
      state();
    };
    QObject::connect(tree,&QTreeWidget::itemSelectionChanged,&dialog,state);
    for (auto *combo:{site,action,result}) QObject::connect(combo,&QComboBox::currentIndexChanged,&dialog,reload);
    for (auto *date:{start,end}) QObject::connect(date,&QDateEdit::dateChanged,&dialog,reload);
    QObject::connect(keep,&QCheckBox::toggled,&dialog,[&](bool on){retain=on; save();});
    QObject::connect(maxRows,&QSpinBox::valueChanged,&dialog,[&](int n) {
      limit=n;
      while (events.size()>limit) events.removeLast();
      save(); reload();
    });
    QObject::connect(clear,&QPushButton::clicked,&dialog,[&]{
      events.clear();
      for (auto *c:{site,action,result}) while (c->count()>1) c->removeItem(c->count()-1);
      save(); reload();
    });
    QObject::connect(revert,&QPushButton::clicked,&dialog,[&]{
      state();
      if (revert->isEnabled()) undoAction->trigger();
      reload();
    });
    QObject::connect(link,&QPushButton::clicked,&dialog,[&]{
      if (auto *row=tree->currentItem()) transfers.show(&dialog,row->data(1,Qt::UserRole).toString());
    });
    QObject::connect(close,&QPushButton::clicked,&dialog,&QDialog::accept);
    reload();
    for (int i=0;i<7;++i) tree->setColumnWidth(i,i==0?200:i==3 || i==4?165:120);
    dialog.exec();
  }
};
