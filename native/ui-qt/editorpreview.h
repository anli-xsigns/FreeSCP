#pragma once
#include "editor.h"
#include "textdiff.h"
#include "translations.h"
#include "enginebridge.h"
#include <QtWidgets>

namespace editorpreview {
struct Part {bool changed=false;QStringList before,after;};
inline QList<Part> parts(QString before,QString after){
  auto a=textdiff::splitLines((before+"\n").toStdString());
  auto b=textdiff::splitLines((after+"\n").toStdString());
  QList<Part> out;
  for(auto row:textdiff::diff(a,b)){
    bool changed=row.kind!=textdiff::Row::Same;
    if(out.isEmpty() || out.last().changed!=changed) out.append(Part{changed,{},{}});
    if(row.left>=0) out.last().before<<QString::fromStdString(a[row.left]);
    if(row.right>=0) out.last().after<<QString::fromStdString(b[row.right]);
  }
  return out;
}
inline QString selected(QTextCursor cursor){
  return cursor.selectedText().replace(QChar::ParagraphSeparator,'\n');
}
inline bool review(QWidget *parent,QTextCursor cursor,QString before,QString after,QString left,QString right,
                   bool writable,bool individual,std::function<bool()> valid={}){
  auto doc=cursor.document();
  const int revision=doc->revision();
  QDialog dialog(parent);dialog.setObjectName("changeReview");
  dialog.setWindowTitle(FscText::tr("Review changes"));dialog.resize(860,520);
  QVBoxLayout layout(&dialog);
  auto source=new QLabel(left+" → "+right);
  source->setTextFormat(Qt::PlainText);source->setWordWrap(true);layout.addWidget(source);
  auto blocks=parts(before,after);
  auto tree=new QTreeWidget;
  tree->setHeaderLabels({FscText::tr("Before"),FscText::tr("After")});
  tree->setRootIsDecorated(false);tree->header()->setSectionResizeMode(QHeaderView::Stretch);
  tree->setWordWrap(true);tree->setTextElideMode(Qt::ElideNone);tree->setAlternatingRowColors(true);
  tree->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  layout.addWidget(tree);
  QList<QTreeWidgetItem*> changes;
  for(auto &part:blocks) if(part.changed){
    auto item=new QTreeWidgetItem(tree,{part.before.join("\n"),part.after.join("\n")});
    if(writable && individual) item->setCheckState(0,Qt::Checked);
    changes<<item;
  }
  if(changes.isEmpty()) new QTreeWidgetItem(tree,{FscText::tr("No text differences")});
  QDialogButtonBox buttons(writable?QDialogButtonBox::Cancel:QDialogButtonBox::Close);
  if(writable && !changes.isEmpty()){
    auto apply=buttons.addButton(FscText::tr("Apply to editor"),QDialogButtonBox::AcceptRole);
    apply->setObjectName("applyReview");apply->setAutoDefault(false);
  }
  layout.addWidget(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,&dialog,[&]{if(engine::credentialsLocked) dialog.reject();});
  timer.start(200);
  if(dialog.exec()!=QDialog::Accepted || !writable || engine::credentialsLocked) return false;
  if(doc->revision()!=revision || selected(cursor)!=before || (valid && !valid())){
    QMessageBox::warning(parent,dialog.windowTitle(),FscText::tr("The source changed or is unavailable. Review again."));return false;
  }
  QStringList lines;
  int index=0;
  for(auto &p:blocks){
    bool take=p.changed && (!individual || changes[index++]->checkState(0)==Qt::Checked);
    lines+=(take?p.after:p.before);
  }
  auto result=individual?lines.join("\n"):after;
  if(result==before) return false;
  cursor.beginEditBlock();cursor.insertText(result);cursor.endEditBlock();return true;
}
}
