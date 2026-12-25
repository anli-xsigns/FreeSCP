#pragma once
#include "translations.h"
#include <QDesktopServices>
#include <QFileDialog>
#include <QHeaderView>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QVBoxLayout>

namespace openRules {
inline QString extension(QString value) {
  value=value.trimmed();
  if (value.startsWith('.')) value.remove(0,1);
  return value.normalized(QString::NormalizationForm_C).toCaseFolded();
}
inline QVariantMap read() { return QSettings().value("openByExtension").toMap(); }
inline QString program(const QString & file) {
  return read().value(extension(QFileInfo(file).suffix())).toString();
}
inline bool available(const QString & app) {
  QFileInfo f(app);
  if (!f.isAbsolute()) return false;
#ifdef __APPLE__
  if (f.isBundle() && f.suffix().compare("app",Qt::CaseInsensitive)==0) return true;
#endif
  return f.isFile() && f.isExecutable();
}
inline bool launch(const QString & app, const QString & file) {
  if (!available(app) || !QFileInfo(file).isAbsolute()) return false;
#ifdef __APPLE__
  if (QFileInfo(app).isBundle()) return QProcess::startDetached("/usr/bin/open",{"-a",app,"--",file});
#endif
  return QProcess::startDetached(app,{file});
}

class Settings final : public QWidget {
  QTableWidget * table=new QTableWidget(0,2);
  QLabel * error=new QLabel;
  void append(QString suffix,QString app) {
    const int row=table->rowCount();
    table->insertRow(row);
    table->setItem(row,0,new QTableWidgetItem(suffix));
    table->setItem(row,1,new QTableWidgetItem(app));
    table->setCurrentCell(row,0);
  }
public:
  explicit Settings(QWidget * parent):QWidget(parent) {
    setObjectName("openRules");
    auto * layout=new QVBoxLayout(this);
    layout->addWidget(new QLabel(FscText::tr("Open and double-click in FreeSCP. F4 uses Editors.")));
    table->setObjectName("openRulesTable");
    table->setHorizontalHeaderLabels({FscText::tr("Extension"),FscText::tr("Application")});
    table->horizontalHeader()->setStretchLastSection(true);
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    layout->addWidget(table);
    const auto rules=read();
    for (auto it=rules.begin();it!=rules.end();++it) append(it.key(),it.value().toString());
    auto * actions=new QHBoxLayout;
    layout->addLayout(actions);
    auto * add=new QPushButton(FscText::tr("Add"));
    auto * choose=new QPushButton(FscText::tr("Choose application…"));
    auto * remove=new QPushButton(FscText::tr("Remove"));
    add->setObjectName("addRule");
    remove->setObjectName("removeRule");
    for (auto * b : {add,choose,remove}) actions->addWidget(b);
    actions->addStretch();
    layout->addWidget(error);
    connect(add,&QPushButton::clicked,this,[this] { append({},{}); table->editItem(table->currentItem()); });
    connect(remove,&QPushButton::clicked,this,[this] { table->removeRow(table->currentRow()); });
    connect(choose,&QPushButton::clicked,this,[this] {
      const auto path=QFileDialog::getOpenFileName(this,FscText::tr("Choose application"));
      if (path.isEmpty()) return;
      if (table->currentRow()<0) append({},{});
      table->item(table->currentRow(),1)->setText(path);
    });
  }
  bool validate(QVariantMap & result) {
    result.clear();
    const auto original=read();
    for (int row=0; row<table->rowCount(); ++row) {
      const auto ext=extension(table->item(row,0)->text());
      const auto app=table->item(row,1)->text();
      if (ext.isEmpty() || ext.contains('.') || ext.contains('/') || ext.contains('*') || result.contains(ext) ||
          (!available(app) && (app.isEmpty() || original.value(ext)!=app))) {
        table->setCurrentCell(row,0);
        error->setText(FscText::tr("Check for duplicate or invalid extensions and missing applications."));
        return false;
      }
      result.insert(ext,app);
    }
    return true;
  }
};
}
