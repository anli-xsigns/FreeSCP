#pragma once

#include "translations.h"
#include <QDialog>
#include <QFile>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTextBrowser>
#include <QVBoxLayout>

namespace handbook {
inline void show(QWidget *parent,QString topic="home") {
  QFile file(":/handbook.json");
  if (!file.open(QIODevice::ReadOnly)) return;
  const auto chapters=QJsonDocument::fromJson(file.readAll()).array();
  const auto language=FscText::german?"de":"en";
  QMap<QString,QStringList> text,links,examples;
  QStringList order;
  for (const QJsonValue value:chapters) {
    const auto chapter=value.toObject();
    const auto id=chapter["id"].toString();
    if (chapter[language].toArray().isEmpty()) continue;
    order.append(id);
    text[id]=chapter[language].toVariant().toStringList();
    links[id]=chapter["links"].toVariant().toStringList();
    examples[id]=chapter["examples"].toVariant().toStringList();
  }
  if (!text.contains("home")) return;
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("User guide")+" · FreeSCP "+QCoreApplication::applicationVersion());
  dialog.resize(780,490);
  QVBoxLayout layout(&dialog);
  QHBoxLayout controls,body;
  layout.addLayout(&controls);
  layout.addLayout(&body,1);
  QPushButton back(FscText::tr("Back")),home(text["home"].first()),close(FscText::tr("Close"));
  back.setObjectName("guideBack");
  QLineEdit search;
  search.setPlaceholderText(FscText::tr("Search the guide"));
  search.setAccessibleName(search.placeholderText());
  controls.addWidget(&back);
  controls.addWidget(&home);
  controls.addWidget(&search,1);
  controls.addWidget(&close);
  for (auto *b:{&back,&home,&close}) b->setAutoDefault(false);
  QListWidget topics;
  topics.setAccessibleName(home.text());
  QTextBrowser page;
  page.setOpenLinks(false);
  page.setOpenExternalLinks(false);
  body.addWidget(&topics,1);
  body.addWidget(&page,2);
  for (const auto &id:order) topics.addItem(text[id].first());
  QStringList history;
  QString current;
  auto open=[&](QString id,bool remember=true) {
    if (!text.contains(id)) id="home";
    if (remember && !current.isEmpty() && current!=id) history.append(current);
    current=id;
    back.setEnabled(!history.isEmpty());
    search.clear();
    topics.setCurrentRow(order.indexOf(id));
    page.setObjectName("chapter."+id);
    const auto lines=text.value(id);
    QString html="<h2>"+lines.first().toHtmlEscaped()+"</h2><ol>";
    for (const auto &line:lines.mid(1)) html+="<li><p>"+line.toHtmlEscaped()+"</p></li>";
    html+="</ol>";
    for (const auto &example:examples.value(id)) html+="<pre>FreeSCP "+example.toHtmlEscaped()+"</pre>";
    for (const auto &target:links.value(id))
      html+="<p><a href=\""+target.toHtmlEscaped()+"\">"+text.value(target).value(0,target).toHtmlEscaped()+"</a></p>";
    page.setHtml(html);
    page.moveCursor(QTextCursor::Start);
  };
  QObject::connect(&page,&QTextBrowser::anchorClicked,&dialog,[&](QUrl url){open(url.toString());});
  QObject::connect(&back,&QPushButton::clicked,&dialog,[&]{if (!history.isEmpty()) open(history.takeLast(),false);});
  QObject::connect(&home,&QPushButton::clicked,&dialog,[&]{open("home");});
  QObject::connect(&close,&QPushButton::clicked,&dialog,&QDialog::accept);
  auto choose=[&](QListWidgetItem *item){if (item) open(order.at(topics.row(item)));};
  QObject::connect(&topics,&QListWidget::itemClicked,&dialog,choose);
  QObject::connect(&topics,&QListWidget::itemActivated,&dialog,choose);
  QObject::connect(&search,&QLineEdit::textChanged,&dialog,[&](const QString &query) {
    int first=-1;
    for (int i=0;i<order.size();++i) {
      const auto &id=order[i];
      const bool match=(text.value(id)+examples.value(id)).join(' ').contains(query.trimmed(),Qt::CaseInsensitive);
      topics.item(i)->setHidden(!match);
      if (match && first<0) first=i;
    }
    topics.setCurrentRow(first);
  });
  QObject::connect(&search,&QLineEdit::returnPressed,&dialog,[&]{choose(topics.currentItem());});
  open(topic);
  search.setFocus();
  dialog.exec();
}

inline QPushButton *button(QWidget *owner,QString topic) {
  auto *help=new QPushButton(FscText::tr("Help"),owner);
  help->setObjectName("help."+topic);
  help->setAutoDefault(false);
  QObject::connect(help,&QPushButton::clicked,owner,[owner,topic]{show(owner,topic);});
  return help;
}
}
