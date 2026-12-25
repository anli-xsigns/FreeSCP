#pragma once
#include "syncsettings.h"
#include "translations.h"
#include <QComboBox>
#include <QCryptographicHash>
#include <QDir>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLineEdit>
#include <QJsonArray>
#include <QJsonDocument>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QUuid>
#include <functional>

namespace directorySync {
struct NamedPair {
  QString left, right;
  QStringList refs; // ordered local markers or stable site IDs and endpoint fingerprints
  Options options;
  QString id, name, filterId, revision;

  QString scope() const {
    QJsonArray rules{int(options.direction),options.deleteOneWay,options.trackDeletes,
                     QJsonArray::fromStringList(options.exclusions),QJsonArray::fromStringList(refs)};
    return id + "/" + revision + "/" + QString::fromLatin1(QCryptographicHash::hash(
      QJsonDocument(rules).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
  }
  QString kind() const {
    if (refs.value(0)!="local") return FscText::tr("Two servers");
    return refs.value(1)=="local" ? FscText::tr("Local folders") : FscText::tr("Local and server");
  }
  bool valid() const {
    Options parsed;
    return QDir::isAbsolutePath(left) && QDir::isAbsolutePath(right) &&
      refs.size()==2 && !refs[0].isEmpty() && !refs[1].isEmpty() &&
      parsed.setExclusions(options.exclusions.join(";")) && parsed.exclusions==options.exclusions;
  }
};

inline QList<NamedPair> namedPairs()
{
  QSettings s;
  s.beginGroup("syncProfiles");
  QList<NamedPair> result;
  for (const auto &id : s.childGroups()) {
    if (QUuid(id).isNull()) continue;
    s.beginGroup(id);
    NamedPair p{s.value("left").toString(),s.value("right").toString(),s.value("refs").toStringList(),
                loadOptions("syncProfiles/"+id),id,s.value("name").toString()};
    p.filterId=s.value("filterId").toString();
    p.revision=s.value("ruleRevision").toString();
    if (!p.name.isEmpty()) result.append(p);
    s.endGroup();
  }
  return result;
}

inline bool savePair(NamedPair &pair, QString name)
{
  name=name.trimmed();
  if (name.isEmpty() || !pair.valid()) return false;
  for (const auto &other : namedPairs())
    if (other.id!=pair.id && other.name.compare(name,Qt::CaseInsensitive)==0) return false;
  if (pair.id.isEmpty()) pair.id=QUuid::createUuid().toString(QUuid::WithoutBraces);
  if (QUuid(pair.id).isNull()) return false;
  pair.name=name;
  const auto key="syncProfiles/"+pair.id;
  QSettings s;
  s.beginGroup(key);
  s.setValue("left",pair.left);
  s.setValue("right",pair.right);
  s.setValue("refs",pair.refs);
  s.setValue("name",name);
  s.setValue("filterId",pair.filterId);
  s.setValue("ruleRevision",pair.revision);
  saveOptions(key,pair.options);
  s.sync();
  return s.status()==QSettings::NoError;
}

// Loading never switches sessions, starts a comparison or applies a preview.
class ProfileBar final : public QWidget {
  QComboBox *list=new QComboBox;
  void refresh(const QString &selected={}) {
    list->clear();
    list->addItem(FscText::tr("Synchronization profiles"));
    for (const auto &p : namedPairs()) {
      list->addItem(p.name+" · "+p.kind(),p.id);
      list->setItemData(list->count()-1,p.left+" ↔ "+p.right,Qt::ToolTipRole);
    }
    list->setCurrentIndex(qMax(0,list->findData(selected)));
  }
public:
  std::function<NamedPair()> current;
  std::function<void(const NamedPair &)> load;
  explicit ProfileBar(QWidget *parent) : QWidget(parent) {
    auto *row=new QHBoxLayout(this);
    row->setContentsMargins(0,0,0,0);
    list->setObjectName("syncProfiles");
    list->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    list->setMinimumContentsLength(18);
    row->addWidget(list,1);
    auto button=[&](const QString &text,const QString &action) {
      auto *b=new QPushButton(text);
      b->setObjectName("profile-"+action);
      b->setAutoDefault(false);
      row->addWidget(b);
      connect(b,&QPushButton::clicked,this,[this,action]{ edit(action); });
    };
    button(FscText::tr("Load"),"load");
    button(FscText::tr("Save as…"),"new");
    button(FscText::tr("Duplicate…"),"copy");
    button(FscText::tr("Rename…"),"rename");
    button(FscText::tr("Delete…"),"delete");
    refresh();
  }
  void edit(const QString &action) {
    NamedPair p;
    if (action=="new") p=current();
    else {
      for (const auto &entry : namedPairs()) if (entry.id==list->currentData().toString()) p=entry;
      if (p.id.isEmpty()) { list->showPopup(); return; }
    }
    const auto title=FscText::tr("Synchronization profiles");
    if (action=="load") {
      if (!p.valid() || p.refs!=current().refs) {
        QMessageBox::warning(this,title,FscText::tr("Open the original connections in the saved order first."));
        return;
      }
      load(p);
      return;
    }
    if (action=="delete") {
      if (QMessageBox::question(this,title,FscText::tr("Delete only the selected profile? Files and connections will be kept."),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
      QSettings s;
      s.remove("syncProfiles/"+p.id);
      s.remove("syncSchedule/"+p.id);
      s.sync();
      refresh();
      return;
    }
    if (action!="rename") p.id.clear();
    bool ok=false;
    auto name=QInputDialog::getText(this,title,FscText::tr("Profile name"),QLineEdit::Normal,p.name,&ok);
    if (!ok) return;
    if (!savePair(p,name)) {
      QMessageBox::warning(this,title,FscText::tr("Check the folders and exclusions and choose a unique profile name."));
      return;
    }
    refresh(p.id);
    if (action=="new") load(p);
  }
};
} // namespace directorySync
