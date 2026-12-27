#pragma once
#include "siteimport.h"
#include "sitetags.h"
#include "workspace.h"
#include <QComboBox>
#include <algorithm>

namespace siteMerge {
inline QString base(const QString &name) { return "sites/"+name+"/"; }
inline QStringList endpoint(QSettings &s,const QString &name)
{
  const auto prefix=base(name);
  auto host=s.value(prefix+"host").toString().trimmed().toLower();
  if (host.endsWith('.')) host.chop(1);
  const auto ace=QUrl::toAce(host);
  if (!ace.isEmpty()) host=QString::fromLatin1(ace);
  const auto protocol=s.value(prefix+"protocol",0).toInt();
  const bool tls=s.value(prefix+"tls",false).toBool();
  int port=s.value(prefix+"port").toInt();
  if (port<=0) port=protocol==2?(tls && !s.value(prefix+"ftpExplicitTls",true).toBool()?990:21):
      protocol>=3?(tls?443:80):22;
  return {QString::number(protocol),host,QString::number(port),s.value(prefix+"user").toString()};
}

struct Plan {
  QString reason;
  QStringList references,differences;
  QVariantMap before,after;
};

inline Plan prepare(QSettings &s,const QString &keep,const QString &drop,const QMap<QString,QString> &busy)
{
  Plan p;
  const auto a=base(keep),b=base(drop);
  const auto id=s.value(a+"siteId").toString(),old=s.value(b+"siteId").toString();
  const auto names=savedSiteNames();
  if (s.status()!=QSettings::NoError || !s.isWritable() || !names.contains(keep) || !names.contains(drop) ||
      id==old || QUuid(id).isNull() || QUuid(old).isNull() || endpoint(s,keep)!=endpoint(s,drop) ||
      endpoint(s,keep).at(1).isEmpty()) {
    p.reason=FscText::tr("Cannot verify both site identities or write settings.");
    return p;
  }
  const auto blocked=FscText::tr("Close active sessions and resolve dependent references first.");
  if (busy.contains(old) || busy.contains("*")) p.reason=blocked;
  auto differs=[&](const QStringList &keys) {
    for (const auto &k:keys) if (s.value(a+k)!=s.value(b+k)) return true;
    return false;
  };
  if (differs({"sshJumpRoute","tunnel","tunnelHost","tunnelPort","tunnelUser","tunnelKeyFile","proxyMethod","proxyHost","proxyPort","proxyUser"}))
    p.differences<<FscText::tr("Tunnel or proxy");
  if (differs({"remoteDir","localDir"})) p.differences<<FscText::tr("Start directories");
  if (differs({"pass","proxyPass","tunnelPass","keyFile","kerberos","agentIdentity","useAgent","forwardAgent"}))
    p.differences<<FscText::tr("Authentication");
  if (differs({"tls","ftpExplicitTls"})) p.differences<<FscText::tr("Encryption");
  for (QString k:{"pass","proxyPass","tunnelPass"})
    if (!s.value(b+k).toString().isEmpty()) p.reason=FscText::tr("Remove stored credentials from the site to be deleted first.");
  auto change=[&](const QString &key,const QVariant &value) {
    p.before[key]=s.value(key);
    p.after[key]=value;
  };
  auto tags=siteTags::read(keep);
  for (const auto &tag:siteTags::read(drop)) if (!tags.contains(tag)) tags.append(tag);
  change(a+"tags",tags);
  if (s.value(b+"favorite").toBool()) change(a+"favorite",true);
  p.references<<FscText::tr("Favorites and tags");
  const QString recent="menu/recentIds",time="menu/recentTime/";
  auto ids=s.value(recent).toStringList();
  if (ids.contains(old) || s.contains(time+old)) {
    for (auto &entry:ids) if (entry==old) entry=id;
    ids.removeDuplicates();
    change(recent,ids);
    change(time+id,qMax(s.value(time+id).toLongLong(),s.value(time+old).toLongLong()));
    change(time+old,{});
    p.references<<FscText::tr("Recent sites");
  }
  for (const auto &key:s.allKeys()) {
    if (key.startsWith(b)) { change(key,{}); continue; }
    if (key.startsWith(a)) { p.before[key]=s.value(key); continue; }
    if (key==recent || key==time+old) continue;
    const auto value=s.value(key);
    if (key.startsWith("workspaces/") || key=="lastSession/layout") {
      auto doc=QJsonDocument::fromJson(value.toByteArray());
      auto rows=doc.array();
      if (!doc.isArray() || workspace::decode(value.toByteArray()).size()!=rows.size()) p.reason=blocked;
      bool affected=false;
      for (int i=0;i<rows.size();++i) {
        auto row=rows[i].toObject();
        if (row["profile"].toString()!=old) continue;
        if (row["local"].toBool()) p.reason=blocked;
        row["profile"]=id;
        rows[i]=row;
        affected=true;
      }
      if (affected) {
        p.references<<key;
        change(key,QJsonDocument(rows).toJson(QJsonDocument::Compact));
      }
      continue;
    }
    if ((key.endsWith("/siteId") && value.toString()==id) || key.contains(old) ||
        value.toByteArray().contains(old.toUtf8()) || value.toStringList().join('\n').contains(old) ||
        QJsonDocument::fromVariant(value).toJson(QJsonDocument::Compact).contains(old.toUtf8())) p.reason=blocked;
  }
  QSet<QString> fields;
  for (const auto &key:p.before.keys())
    if (key.startsWith(a) || key.startsWith(b)) fields.insert(key.mid(key.startsWith(a)?a.size():b.size()));
  fields.remove("siteId");
  auto ordered=fields.values();
  std::sort(ordered.begin(),ordered.end());
  for (const auto &k:ordered) {
    if (!differs({k})) continue;
    // Only display actual values of public fields. Never render credentials or programs.
    static const QStringList visible={"host","port","folder","localDir","remoteDir","tunnelHost","tunnelUser",
                                      "proxyHost","proxyUser","tunnelPort","proxyPort","s3Region","symbol","tabColor"};
    if (visible.contains(k))
      p.differences<<QString("%1 (%2 ← %3)").arg(k,s.value(a+k).toString(),s.value(b+k).toString());
    else p.differences<<k;
  }
  return p;
}

inline bool apply(QSettings &s,const Plan &plan)
{
  if (!plan.reason.isEmpty() || plan.after.isEmpty() || !s.isWritable()) return false;
  auto write=[&](const QVariantMap &values) {
    for (const auto &k:plan.after.keys()) {
      if (values.value(k).isValid()) s.setValue(k,values.value(k));
      else s.remove(k);
    }
    s.sync();
  };
  write(plan.after);
  if (s.status()==QSettings::NoError) return true;
  write(plan.before);
  return false;
}

inline bool preview(QWidget *parent,const QString &selected,const QMap<QString,QString> &busy)
{
  QSettings s;
  auto key=endpoint(s,selected);
  QStringList candidates;
  for (const auto &n:savedSiteNames()) if (n!=selected && endpoint(s,n)==key) candidates<<n;
  if (candidates.isEmpty()) {
    QMessageBox::information(parent,FscText::tr("Duplicate sites"),FscText::tr("No other site matches this endpoint and user."));
    return false;
  }
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Duplicate sites"));
  QVBoxLayout layout(&dlg);
  layout.addWidget(new QLabel(FscText::tr("Compare with")));
  QComboBox other,keep;
  other.addItems(candidates);
  layout.addWidget(&other);
  layout.addWidget(new QLabel(FscText::tr("Keep this site and its settings")));
  layout.addWidget(&keep);
  QLabel details;
  details.setTextFormat(Qt::PlainText);
  details.setWordWrap(true);
  layout.addWidget(&details);
  QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  buttons.button(QDialogButtonBox::Ok)->setText(FscText::tr("Merge and delete duplicate"));
  buttons.button(QDialogButtonBox::Cancel)->setText(FscText::tr("Keep separate"));
  layout.addWidget(&buttons);
  Plan plan;
  QString drop;
  auto update=[&] {
    drop=keep.currentIndex()==0?other.currentText():selected;
    plan=prepare(s,keep.currentText(),drop,busy);
    details.setText(FscText::tr("Delete %1. Credentials and trust are never transferred.\nDifferences: %2\nAffected: %3\n%4")
      .arg(drop,plan.differences.join(", "),plan.references.join(", "),plan.reason));
    buttons.button(QDialogButtonBox::Ok)->setEnabled(plan.reason.isEmpty());
  };
  auto compare=[&] {
    QSignalBlocker block(keep);
    keep.clear();
    keep.addItems({selected,other.currentText()});
    update();
  };
  QObject::connect(&other,&QComboBox::currentIndexChanged,&dlg,compare);
  QObject::connect(&keep,&QComboBox::currentIndexChanged,&dlg,update);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  compare();
  dlg.resize(540,320);
  if (dlg.exec()!=QDialog::Accepted) return false;
  s.sync();
  const auto finalPlan=prepare(s,keep.currentText(),drop,busy);
  if (finalPlan.before!=plan.before || finalPlan.after!=plan.after || !apply(s,finalPlan)) {
    QMessageBox::warning(parent,dlg.windowTitle(),FscText::tr("Could not safely save the merge. Check settings and references."));
    return false;
  }
  return true;
}
}
