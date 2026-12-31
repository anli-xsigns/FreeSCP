#pragma once
#include "enginebridge.h"
#include "filemarks.h"
#include "editmask.h"
#include <QComboBox>
#include <QDialogButtonBox>
#include <QSignalBlocker>
#include <QLabel>
#include <QListWidget>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>
#include <cmath>

namespace fileColors {
struct Rule { QString mask; int color; };
using Rules=QList<Rule>;
inline Rules load() {
  Rules rules;
  for (const auto &v:QSettings().value("panel/colorRules").toList()) {
    const auto row=v.toMap();
    const auto mask=row.value("mask").toString();
    const int id=row.value("color").toInt();
    if (!mask.isEmpty() && id>=1 && id<=5) rules.append({mask,id});
  }
  return rules;
}
inline void save(const Rules &rules) {
  QVariantList list;
  for (const auto &r:rules) list.append(QVariantMap{{"mask",r.mask},{"color",r.color}});
  if (list.isEmpty()) QSettings().remove("panel/colorRules");
  else QSettings().setValue("panel/colorRules",list);
}
inline std::vector<int> match(const QString &dir,const std::vector<engine::DirEntry> &files) {
  const auto rules=load();
  if (rules.isEmpty()) return {};
  std::vector<std::string> masks;
  for (const auto &r:rules) masks.push_back(r.mask.toStdString());
  auto result=engine::firstMatchingMasks(masks,dir.toStdString(),files);
  for (auto &index:result) index=index<0?0:rules[index].color;
  return result;
}
inline double luminance(QColor c) {
  const auto linear=[](double v){return v<=0.04045?v/12.92:std::pow((v+0.055)/1.055,2.4);};
  return 0.2126*linear(c.redF())+0.7152*linear(c.greenF())+0.0722*linear(c.blueF());
}
inline QColor ink(int id,QColor base) {
  QColor c=fileMarks::color(id);
  const double bg=luminance(base)+0.05;
  for (int i=0;i<20;++i) {
    const auto fg=luminance(c)+0.05;
    if (std::max(fg,bg)>=4.5*std::min(fg,bg)) return c;
    c=bg>0.23?c.darker(115):c.lighter(115);
  }
  return bg>0.23?Qt::black:Qt::white;
}
inline void edit(QWidget *parent,Rules &saved) {
  Rules rules=saved;
  QDialog d(parent);
  d.setObjectName("colorRules");
  d.setWindowTitle(FscText::tr("File colors"));
  auto *layout=new QVBoxLayout(&d);
  layout->addWidget(new QLabel(FscText::tr("First match wins. End folder masks with / (e.g. logs/).")));
  auto *list=new QListWidget;
  layout->addWidget(list);
  auto *line=new QHBoxLayout;
  auto *mask=new QLineEdit;
  mask->setObjectName("colorMask");
  mask->setPlaceholderText("*.log");
  auto *color=new QComboBox;
  color->setObjectName("ruleColor");
  for (int i=1;i<=5;++i) {
    QPixmap swatch(14,14);
    swatch.fill(fileMarks::color(i));
    color->addItem(QIcon(swatch),fileMarks::label(i),i);
  }
  line->addWidget(mask,1);
  auto *editMask=maskEditor::button(mask);
  line->addWidget(editMask);
  line->addWidget(color);
  layout->addLayout(line);
  auto *tools=new QHBoxLayout;
  layout->addLayout(tools);
  auto button=[&](QString text,QString id) {
    auto *b=new QPushButton(text);
    b->setObjectName(id);
    b->setAutoDefault(false);
    tools->addWidget(b);
    return b;
  };
  auto *add=button(FscText::tr("Add"),"addRule");
  auto *remove=button(FscText::tr("Remove"),"removeRule");
  auto *up=button(FscText::tr("Move up"),"upRule");
  auto *down=button(FscText::tr("Move down"),"downRule");
  auto *error=new QLabel;
  error->setTextFormat(Qt::PlainText);
  error->setWordWrap(true);
  error->hide();
  layout->addWidget(error);
  auto *boxes=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout->addWidget(boxes);
  auto show=[&](int i) {
    bool ok=i>=0 && i<rules.size();
    remove->setEnabled(ok);
    up->setEnabled(ok && i>0);
    down->setEnabled(ok && i+1<rules.size());
    mask->setEnabled(ok);
    editMask->setEnabled(ok);
    color->setEnabled(ok);
    mask->setText(ok?rules[i].mask:QString());
    color->setCurrentIndex(ok?rules[i].color-1:0);
  };
  auto render=[&](int i) {
    const auto &r=rules[i];
    list->item(i)->setIcon(color->itemIcon(r.color-1));
    list->item(i)->setText(r.mask+"   ·   "+fileMarks::label(r.color));
  };
  auto refresh=[&](int row) {
    QSignalBlocker guard(list);
    list->clear();
    for (int i=0;i<rules.size();++i) {list->addItem(QString());render(i);}
    list->setCurrentRow(row);
    show(row);
  };
  QObject::connect(list,&QListWidget::currentRowChanged,&d,show);
  QObject::connect(mask,&QLineEdit::textEdited,&d,[&](QString value){
    int i=list->currentRow();
    if (i>=0) {rules[i].mask=value;render(i);error->hide();}
  });
  QObject::connect(color,&QComboBox::activated,&d,[&](int id){
    int i=list->currentRow();
    if (i>=0) {rules[i].color=id+1;render(i);}
  });
  QObject::connect(add,&QPushButton::clicked,&d,[&]{
    rules.append({{},1});refresh(rules.size()-1);mask->setFocus();
  });
  QObject::connect(remove,&QPushButton::clicked,&d,[&]{
    int i=list->currentRow();
    rules.removeAt(i);refresh(qMin(i,int(rules.size())-1));error->hide();
  });
  auto move=[&](int delta){
    int i=list->currentRow();rules.move(i,i+delta);refresh(i+delta);
  };
  QObject::connect(up,&QPushButton::clicked,&d,[&]{move(-1);});
  QObject::connect(down,&QPushButton::clicked,&d,[&]{move(1);});
  QObject::connect(boxes,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  QObject::connect(boxes,&QDialogButtonBox::accepted,&d,[&]{
    for (int i=0;i<rules.size();++i) {
      const auto value=rules[i].mask.trimmed();
      std::string why;
      if (value.isEmpty() || !engine::validateFileMask(value.toStdString(),&why)) {
        list->setCurrentRow(i);mask->setFocus();
        error->setText(FscText::tr("Invalid file mask.")+" "+QString::fromStdString(why));
        error->show();
        return;
      }
      rules[i].mask=value;
    }
    d.accept();
  });
  refresh(rules.isEmpty()?-1:0);
  if (d.exec()==QDialog::Accepted) saved=rules;
}
}
