#pragma once
#include "enginebridge.h"
#include "translations.h"
#include <QMap>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDomDocument>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSet>
#include <QTableWidget>
#include <QVBoxLayout>

namespace s3acl {
inline const QString everyone="http://acs.amazonaws.com/groups/global/AllUsers";
inline const QString accounts="http://acs.amazonaws.com/groups/global/AuthenticatedUsers";
inline const QString xsi="http://www.w3.org/2001/XMLSchema-instance";
inline const QStringList rights={"READ","READ_ACP","WRITE_ACP","FULL_CONTROL"};
using Grants=QSet<QPair<QString,QString>>;

struct Policy {
  QDomDocument doc;
  QDomElement list;
  QString owner;
  Grants grants;
  QMap<QString,QDomElement> subjects;
  bool writable=false;

  static bool fields(QDomElement parent,QStringList allowed) {
    for (auto e=parent.firstChildElement();!e.isNull();e=e.nextSiblingElement())
      if (!allowed.removeOne(e.tagName())) return false;
    return true;
  }
  explicit Policy(const QByteArray &xml) {
    if (xml.size()>1024*1024 || xml.contains("<!DOCTYPE") || xml.contains('\0') ||
        !doc.setContent(xml)) return;
    const auto root=doc.documentElement();
    const auto user=root.firstChildElement("Owner");
    owner=user.firstChildElement("ID").text();
    list=root.firstChildElement("AccessControlList");
    if (root.tagName()!="AccessControlPolicy" || owner.isEmpty() || list.isNull() ||
        !fields(root,{"Owner","AccessControlList"}) || !fields(user,{"ID","DisplayName"})) return;
    if (root.attribute("xmlns","http://s3.amazonaws.com/doc/2006-03-01/")!="http://s3.amazonaws.com/doc/2006-03-01/" ||
        !user.firstChildElement("ID").firstChildElement().isNull()) return;
    for (auto grant=list.firstChildElement();!grant.isNull();grant=grant.nextSiblingElement()) {
      const auto grantee=grant.firstChildElement("Grantee");
      const auto kind=grantee.attribute("xsi:type");
      const auto right=grant.firstChildElement("Permission").text();
      const bool group=kind=="Group";
      const auto subject=grantee.firstChildElement(group ? "URI" : "ID").text();
      if (grantee.attribute("xmlns:xsi",root.attribute("xmlns:xsi"))!=xsi ||
          !grantee.firstChildElement(group ? "URI" : "ID").firstChildElement().isNull() ||
          !grant.firstChildElement("Permission").firstChildElement().isNull() ||
          subject!=subject.trimmed() || subject.contains('\n') ||
          grant.tagName()!="Grant" || !fields(grant,{"Grantee","Permission"}) ||
          !fields(grantee,group ? QStringList{"URI"} : QStringList{"ID","DisplayName"}) ||
          !rights.contains(right) || subject.isEmpty() || grants.contains({subject,right}) ||
          (group ? (subject!=everyone && subject!=accounts) :
            (kind!="CanonicalUser" || subject==everyone || subject==accounts))) return;
      grants.insert({subject,right});
      subjects[subject]=grantee;
    }
    writable=!grants.isEmpty() && grants.size()<=100;
  }

  QByteArray changed(const Grants &requested) {
    for (auto e=list.firstChildElement();!e.isNull();) {
      const auto next=e.nextSiblingElement();
      const auto g=e.firstChildElement("Grantee");
      auto id=g.firstChildElement("ID").text();
      if (id.isEmpty()) id=g.firstChildElement("URI").text();
      if (!requested.contains({id,e.firstChildElement("Permission").text()})) list.removeChild(e);
      e=next;
    }
    for (auto entry : requested-grants) {
      auto grant=doc.createElement("Grant");
      const auto who=entry.first;
      if (subjects.contains(who)) grant.appendChild(subjects[who].cloneNode(true));
      else {
        auto g=doc.createElement("Grantee");
        g.setAttribute("xmlns:xsi",xsi);
        g.setAttribute("xsi:type","Group");
        g.appendChild(doc.createElement("URI")).appendChild(doc.createTextNode(who));
        grant.appendChild(g);
      }
      grant.appendChild(doc.createElement("Permission")).appendChild(doc.createTextNode(entry.second));
      list.appendChild(grant);
    }
    return doc.toByteArray(-1);
  }
};

inline void show(QWidget *parent,const QString &name)
{
  const auto session=engine::activeSessionId();
  const auto folder=engine::remoteCurrentDir();
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("S3 object ACL") + " — " + name);
  d.resize(820,430);
  auto *layout=new QVBoxLayout(&d);
  auto *info=new QLabel(FscText::tr("These object grants do not include bucket policies or effective account permissions."));
  info->setWordWrap(true);
  layout->addWidget(info);
  auto *message=new QLabel;
  message->setTextFormat(Qt::PlainText);
  message->setWordWrap(true);
  message->setObjectName("aclStatus");
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  auto *save=buttons->button(QDialogButtonBox::Save);
  save->setEnabled(false);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  auto finish=[&] { layout->addWidget(message); layout->addWidget(buttons); d.exec(); };
  auto access=[&](QByteArray &xml,const QByteArray &body=QByteArray()) {
    std::string result,error;
    const auto digest=body.isEmpty() ? QByteArray() : QCryptographicHash::hash(body,QCryptographicHash::Md5).toBase64();
    if (!engine::objectAcl(session,folder,name.toStdString(),result,error,body.toStdString(),digest.toStdString())) {
      message->setText(FscText::tr("ACL request failed. Check permissions and whether object ACLs are enabled.")+"\n"+QString::fromStdString(error));
      return false;
    }
    xml=QByteArray::fromStdString(result);
    return true;
  };
  QByteArray original;
  if (!access(original)) { finish(); return; }
  Policy policy(original);
  if (!policy.writable) {
    auto *raw=new QPlainTextEdit(QString::fromUtf8(original));
    raw->setReadOnly(true);
    layout->addWidget(raw);
    message->setText(FscText::tr("Read only. This ACL cannot be edited without losing information."));
    finish(); return;
  }
  auto *owner=new QLabel(FscText::tr("Owner: %1").arg(policy.owner));
  owner->setTextFormat(Qt::PlainText);
  owner->setTextInteractionFlags(Qt::TextSelectableByMouse);
  layout->addWidget(owner);
  auto subjects=policy.subjects.keys();
  for (const auto &id : {everyone,accounts}) if (!subjects.contains(id)) subjects<<id;
  auto *table=new QTableWidget(subjects.size(),rights.size()+1);
  table->setObjectName("objectAcl");
  table->setHorizontalHeaderLabels(QStringList{FscText::tr("Grantee")}+rights);
  table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
  table->setEditTriggers(QAbstractItemView::NoEditTriggers);
  for (int row=0;row<subjects.size();++row) {
    const auto &who=subjects[row];
    const auto display=who==everyone ? FscText::tr("Everyone (public)") :
                       who==accounts ? FscText::tr("All authenticated AWS accounts") : who;
    table->setItem(row,0,new QTableWidgetItem(display));
    for (int col=0;col<rights.size();++col) {
      auto *item=new QTableWidgetItem;
      item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsUserCheckable);
      item->setCheckState(policy.grants.contains({who,rights[col]}) ? Qt::Checked : Qt::Unchecked);
      table->setItem(row,col+1,item);
    }
  }
  layout->addWidget(table);
  Grants requested;
  bool broader=false;
  QObject::connect(table,&QTableWidget::itemChanged,&d,[&] {
    QStringList changes;
    requested.clear();
    broader=false;
    for (int row=0;row<subjects.size();++row)
      for (int col=0;col<rights.size();++col) {
        const auto who=subjects[row];
        const auto grant=qMakePair(who,rights[col]);
        const bool on=table->item(row,col+1)->checkState()==Qt::Checked;
        if (on) requested.insert(grant);
        if (on!=policy.grants.contains(grant)) {
          changes<<QString(on ? "+ %1  %2" : "− %1  %2").arg(table->item(row,0)->text(),rights[col]);
          if (on && (who==everyone || who==accounts)) broader=true;
        }
      }
    message->setText(changes.join('\n'));
    save->setEnabled(!changes.isEmpty() && !requested.isEmpty() && requested.size()<=100);
  });
  QObject::connect(buttons,&QDialogButtonBox::accepted,&d,[&] {
    if (broader) {
      QMessageBox confirm(QMessageBox::Warning,d.windowTitle(),
        FscText::tr("Allow broader public or cross-account access to this object?")+"\n"+message->text(),
        QMessageBox::Yes|QMessageBox::Cancel,&d);
      confirm.setTextFormat(Qt::PlainText);
      confirm.setDefaultButton(QMessageBox::Cancel);
      if (confirm.exec()!=QMessageBox::Yes) return;
    }
    QByteArray current,reply;
    if (!access(current)) {
      table->setEnabled(false); save->setEnabled(false); return;
    }
    if (current!=original) {
      message->setText(FscText::tr("The ACL changed. Reopen the object before editing."));
      table->setEnabled(false); save->setEnabled(false); return;
    }
    const auto xml=policy.changed(requested);
    table->setEnabled(false);
    save->setEnabled(false);
    if (!access(reply,xml) || !access(current)) return;
    const Policy after(current);
    if (!after.writable || after.owner!=policy.owner || after.grants!=requested) {
      message->setText(FscText::tr("The server did not confirm the requested permissions.")); return;
    }
    d.accept();
  });
  finish();
}
}
