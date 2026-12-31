#pragma once
#include "enginebridge.h"
#include "translations.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace maskEditor {
using Parts=engine::FileMaskParts;
inline bool compose(const Parts &parts,QString &result,QString &message) {
  std::string raw,why;
  Parts check;
  if (!engine::composeFileMask(parts,raw,&why) || !engine::splitFileMask(raw,check,&why)) {
    message=FscText::tr("Invalid file mask.")+" "+QString::fromStdString(why);
    return false;
  }
  if (parts.includeFiles!=check.includeFiles || parts.excludeFiles!=check.excludeFiles ||
      parts.includeDirectories!=check.includeDirectories || parts.excludeDirectories!=check.excludeDirectories) {
    message=FscText::tr("This mask cannot be edited here without changing it. Use the text field.");
    return false;
  }
  result=QString::fromStdString(raw);
  return true;
}

inline void edit(QLineEdit *field) {
  const QString original=field->text();
  Parts initial;
  std::string why;
  QString problem,canonical;
  if (!engine::splitFileMask(original.toStdString(),initial,&why) || !compose(initial,canonical,problem)) {
    QMessageBox::warning(field->window(),FscText::tr("File mask"),problem.isEmpty()?
        FscText::tr("Invalid file mask.")+" "+QString::fromStdString(why):problem);
    return;
  }
  QDialog d(field->window());
  d.setWindowTitle(FscText::tr("File mask"));
  d.setObjectName("maskEditor");
  d.resize(560,430);
  auto *layout=new QVBoxLayout(&d);
  layout->addWidget(new QLabel(FscText::tr("Enter one mask per line. Folder names do not need a trailing slash.")));
  auto *grid=new QGridLayout;
  layout->addLayout(grid,1);
  auto list=[&](int row,int col,QString id,QString title,const std::vector<std::string> &items){
    auto *edit=new QPlainTextEdit;
    edit->setObjectName(id);
    edit->setTabChangesFocus(true);
    auto *label=new QLabel(title);
    label->setBuddy(edit);
    grid->addWidget(label,row,col);
    grid->addWidget(edit,row+1,col);
    QStringList lines;
    for (const auto &item:items) lines<<QString::fromStdString(item);
    edit->setPlainText(lines.join('\n'));
    return edit;
  };
  auto *files=list(0,0,"includeFiles",FscText::tr("Include files"),initial.includeFiles);
  auto *skip=list(0,1,"excludeFiles",FscText::tr("Exclude files"),initial.excludeFiles);
  auto *dirs=list(2,0,"includeDirectories",FscText::tr("Include folders"),initial.includeDirectories);
  auto *omit=list(2,1,"excludeDirectories",FscText::tr("Exclude folders"),initial.excludeDirectories);
  auto *preview=new QLabel;
  preview->setTextFormat(Qt::PlainText);
  preview->setWordWrap(true);
  layout->addWidget(preview);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  auto lines=[](QPlainTextEdit *edit) {
    std::vector<std::string> values;
    for (const auto &line:edit->toPlainText().split('\n'))
      if (!line.isEmpty()) values.push_back(line.toStdString());
    return values;
  };
  QString result;
  auto update=[&]{
    Parts p{lines(files),lines(skip),lines(dirs),lines(omit)};
    QString message;
    bool ok=compose(p,result,message);
    if (ok && result.size()>field->maxLength()) {
      ok=false;
      message=FscText::tr("The mask is too long for the text field.");
    }
    preview->setText(ok?result:message);
    buttons->button(QDialogButtonBox::Ok)->setEnabled(ok);
    return ok;
  };
  for (auto *part:{files,skip,dirs,omit})
    QObject::connect(part,&QPlainTextEdit::textChanged,&d,update);
  if (!update() || result!=canonical) {
    QMessageBox::warning(field->window(),d.windowTitle(),FscText::tr("This mask cannot be edited here without changing it. Use the text field."));
    return;
  }
  QObject::connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
  if (d.exec()!=QDialog::Accepted || !update() || result==canonical) return;
  field->setText(result);
  field->textEdited(result);
  field->setFocus();
}
inline QPushButton *button(QLineEdit *field) {
  auto *b=new QPushButton(FscText::tr("Edit…"));
  b->setObjectName(field->objectName()+"Edit");
  b->setAutoDefault(false);
  QObject::connect(b,&QPushButton::clicked,field,[field]{edit(field);});
  return b;
}
}
