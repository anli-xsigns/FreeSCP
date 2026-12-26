#pragma once
#include "sitetags.h"
#include <QComboBox>
#include <QFormLayout>
#include <QUuid>

namespace smartFolders {
struct Rule {
  QString name,tag,host;
  int protocol=-1;
  bool any=false;
  bool valid() const {
    return !name.isEmpty() && protocol>=-1 && protocol<5 &&
      (!tag.isEmpty() || !host.isEmpty() || protocol!=-1);
  }
  bool matches(const QString &site) const {
    const auto prefix="sites/"+site+"/";
    QSettings s;
    QList<bool> results;
    if (!tag.isEmpty()) {
      const auto tags=siteTags::read(site);
      results.append(std::any_of(tags.begin(),tags.end(),[&](const QString &v) {
        return siteTags::normalized(v)==siteTags::normalized(tag);
      }));
    }
    if (!host.isEmpty()) results.append(s.value(prefix+"host").toString().contains(host,Qt::CaseInsensitive));
    if (protocol!=-1) results.append(protocol==s.value(prefix+"protocol",0).toInt());
    return valid() && (any?results.contains(true):!results.contains(false));
  }
};
inline QMap<QString,Rule> rules() {
  QMap<QString,Rule> result;
  QSettings s;
  s.beginGroup("smartFolders");
  for (const auto &id:s.childGroups()) {
    if (QUuid(id).isNull()) continue;
    s.beginGroup(id);
    Rule rule{s.value("name").toString(),s.value("tag").toString(),s.value("host").toString(),
              s.value("protocol",-1).toInt(),s.value("any").toBool()};
    if (rule.valid()) result.insert(id,rule);
    s.endGroup();
  }
  return result;
}

inline bool edit(QWidget *parent) {
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Smart folders"));
  auto *layout=new QFormLayout(&dlg);
  auto *choice=new QComboBox;
  const auto saved=rules();
  choice->addItem(FscText::tr("New smart folder"));
  for (auto i=saved.cbegin();i!=saved.cend();++i) choice->addItem(i->name,i.key());
  layout->addRow(choice);
  auto *name=new QLineEdit;
  name->setObjectName("viewName");
  layout->addRow(FscText::tr("Name"),name);
  auto *mode=new QComboBox;
  mode->setObjectName("matchMode");
  mode->addItems({FscText::tr("All conditions"),FscText::tr("At least one condition")});
  layout->addRow(mode);
  auto *tag=new QLineEdit;
  tag->setObjectName("viewTag");
  auto *host=new QLineEdit;
  host->setObjectName("viewHost");
  auto *protocol=new QComboBox;
  protocol->setObjectName("viewProtocol");
  protocol->addItems({FscText::tr("Any protocol"),"SFTP","SCP","FTP","WebDAV","Amazon S3"});
  layout->addRow(FscText::tr("Tag"),tag);
  layout->addRow(FscText::tr("Protocol"),protocol);
  layout->addRow(FscText::tr("Host contains"),host);
  auto *preview=new QListWidget;
  layout->addRow(FscText::tr("Matching connections"),preview);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  auto *remove=buttons->addButton(FscText::tr("Delete view"),QDialogButtonBox::DestructiveRole);
  layout->addRow(buttons);
  auto current=[&]{return Rule{name->text().simplified(),tag->text().simplified(),host->text().trimmed(),
                               protocol->currentIndex()-1,mode->currentIndex()==1};};
  const auto sites=savedSiteNames();
  auto update=[&] {
    const auto rule=current();
    preview->clear();
    for (const auto &site:sites) if (rule.matches(site)) preview->addItem(site);
    bool valid=rule.valid();
    for (auto i=saved.cbegin();i!=saved.cend();++i)
      if (i.key()!=choice->currentData().toString() && i->name.compare(rule.name,Qt::CaseInsensitive)==0) valid=false;
    buttons->button(QDialogButtonBox::Save)->setEnabled(valid);
    remove->setEnabled(choice->currentIndex()>0);
  };
  for (auto *input:{name,tag,host}) QObject::connect(input,&QLineEdit::textChanged,&dlg,update);
  for (auto *box:{mode,protocol}) QObject::connect(box,&QComboBox::currentIndexChanged,&dlg,update);
  QObject::connect(choice,&QComboBox::currentIndexChanged,&dlg,[&] {
    const auto rule=saved.value(choice->currentData().toString());
    name->setText(rule.name);
    tag->setText(rule.tag);
    host->setText(rule.host);
    protocol->setCurrentIndex(rule.protocol+1);
    mode->setCurrentIndex(rule.any);
    update();
  });
  QObject::connect(remove,&QPushButton::clicked,&dlg,[&] {
    if (QMessageBox::question(&dlg,dlg.windowTitle(),FscText::tr("Delete only this view and keep all connections?"),
                              QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QSettings().remove("smartFolders/"+choice->currentData().toString());
    dlg.accept();
  });
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,[&] {
    auto id=choice->currentData().toString();
    if (id.isEmpty()) id=QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto rule=current();
    QSettings s;
    s.beginGroup("smartFolders/"+id);
    s.setValue("name",rule.name);
    s.setValue("protocol",rule.protocol);
    s.setValue("tag",rule.tag);
    s.setValue("host",rule.host);
    s.setValue("any",rule.any);
    dlg.accept();
  });
  update();
  return dlg.exec()==QDialog::Accepted;
}
}
