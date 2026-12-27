#pragma once
#include "jumproute.h"
#include "translations.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QPushButton>
#include <QLineEdit>
#include <QSpinBox>
#include <QComboBox>
#include <QListWidget>
#include <QLabel>
#include <QVBoxLayout>

namespace jumpRoute {
class Editor final:public QDialog {
  QListWidget *list=new QListWidget;
  QLineEdit *host=new QLineEdit,*user=new QLineEdit,*key=new QLineEdit,*pin=new QLineEdit;
  QSpinBox *port=new QSpinBox;
  QComboBox *method=new QComboBox;
  QLabel *result=new QLabel;
  void refresh(int selected) {
    list->clear();
    for (const auto &j:entries) list->addItem(QString::number(list->count()+1)+" · "+
        QString::fromStdString(j.user+"@"+j.host)+":"+QString::number(j.port)+" · "+method->itemText(j.agent?1:0));
    list->setCurrentRow(selected);
    result->clear();
  }
public:
  std::vector<engine::Jump> entries;
  Editor(QWidget *parent,const std::vector<engine::Jump> &input):QDialog(parent),entries(input) {
    setWindowTitle(FscText::tr("SSH jump servers"));
    resize(640,510);
    auto *layout=new QVBoxLayout(this);
    auto *hint=new QLabel(FscText::tr("SFTP only. Add up to six servers in connection order. Verify each public host key independently."));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    layout->addWidget(list);
    auto *fields=new QFormLayout;
    port->setRange(1,65535);port->setValue(22);
    method->addItems({FscText::tr("OpenSSH key file"),FscText::tr("SSH agent")});
    key->setPlaceholderText(FscText::tr("Absolute path, no passphrase prompt"));
    pin->setPlaceholderText("ssh-ed25519 AAAA…");
    fields->addRow(FscText::tr("Host name"),host);
    fields->addRow(FscText::tr("Port"),port);
    fields->addRow(FscText::tr("User name"),user);
    fields->addRow(FscText::tr("Authentication"),method);
    fields->addRow(FscText::tr("Private key"),key);
    fields->addRow(FscText::tr("Public host key"),pin);
    layout->addLayout(fields);
    auto *actions=new QHBoxLayout;
    layout->addLayout(actions);
    auto add=[&](QString label,auto action) {
      auto *b=new QPushButton(label);
      b->setAutoDefault(false);
      actions->addWidget(b);
      connect(b,&QPushButton::clicked,this,action);
    };
    connect(method,&QComboBox::currentIndexChanged,this,[this](int i){key->setEnabled(!i);});
    connect(list,&QListWidget::currentRowChanged,this,[this](int i){
      if (i<0 || i>=int(entries.size())) return;
      auto j=entries[i];
      host->setText(QString::fromStdString(j.host));user->setText(QString::fromStdString(j.user));
      port->setValue(j.port);key->setText(QString::fromStdString(j.identity));
      pin->setText(QString::fromStdString(j.pin));method->setCurrentIndex(j.agent?1:0);
    });
    for (bool append:{true,false}) add(append?FscText::tr("Add"):FscText::tr("Update"),[this,append] {
      int i=append?int(entries.size()):list->currentRow();
      bool agent=method->currentIndex()==1;
      engine::Jump j{host->text().trimmed().toStdString(),user->text().trimmed().toStdString(),
        agent?std::string():key->text().toStdString(),pin->text().simplified().section(' ',0,1).toStdString(),port->value(),agent};
      if (i<0 || i>=6 || !valid(j)) {result->setText(FscText::tr("Check the jump server, identity and public host key."));return;}
      if (append) entries.push_back(j);else entries[i]=j;
      refresh(i);
    });
    for (int offset:{-1,1}) add(offset<0?FscText::tr("Up"):FscText::tr("Down"),[this,offset] {
      int i=list->currentRow(),other=i+offset;
      if (i<0 || other<0 || other>=int(entries.size())) return;
      std::swap(entries[i],entries[other]);refresh(other);
    });
    add(FscText::tr("Remove"),[this] {
      int i=list->currentRow();
      if (i>=0) {entries.erase(entries.begin()+i);refresh(qMin(i,int(entries.size())-1));}
    });
    layout->addWidget(result);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,this,&QDialog::accept);
    refresh(entries.empty()?-1:0);
  }
};
}
