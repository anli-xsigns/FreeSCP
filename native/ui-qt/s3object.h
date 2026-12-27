#pragma once
#include "s3acl.h"
#include "s3prefix.h"
#include <QTableWidget>
#include <QPushButton>
#include <QXmlStreamWriter>

namespace s3Object {
using Action=engine::S3Action;
using Result=engine::S3Result;
using Tags=QMap<QString,QString>;
using Report=std::function<void(QString,bool)>;
inline QString encoded(QString s) {return QString::fromLatin1(QUrl::toPercentEncoding(s));}
inline QDomElement parse(const Result &r,QString expected) {
  QDomDocument doc;
  const auto xml=QByteArray::fromStdString(r.xml);
  if (xml.contains("<!") || !doc.setContent(xml)) return {};
  const auto root=doc.documentElement();
  return root.tagName()==expected?root:QDomElement();
}
struct Version {
  QString id,time;
  bool deleted=false,latest=false;
};
struct Object {
  int session=engine::activeSessionId();
  QString bucket,key,error;
  Result head;
  Tags original;
  QList<Version> versions;
  bool readable=false,tagged=false,listed=false;
  Report report;
  bool call(Action a,Result &out,QString arg={},const engine::S3Write &write={}) {
    std::string why;
    if (engine::s3Request(session,a,bucket.toStdString(),key.toStdString(),arg.toStdString(),out,why,write))
      return true;
    error=QString::fromStdString(why);
    return false;
  }
  bool readTags(Tags &tags) {
    Result r;
    if (!call(Action::Tags,r,encoded(QString::fromStdString(head.version)))) return false;
    const auto set=parse(r,"Tagging").firstChildElement("TagSet");
    if (set.isNull()) return false;
    for (auto t=set.firstChildElement();!t.isNull();t=t.nextSiblingElement()) {
      const auto k=t.firstChildElement("Key").text();
      const auto v=t.firstChildElement("Value");
      if (t.tagName()!="Tag" || k.isEmpty() || tags.contains(k) || v.isNull()) return false;
      tags.insert(k,v.text());
    }
    return true;
  }
  bool list() {
    QString marker;
    QSet<QString> pages;
    for (;;) {
      Result r;
      if (!call(Action::Versions,r,"max-keys=100&prefix="+encoded(key)+"&versions="+marker)) return false;
      auto root=parse(r,"ListVersionsResult");
      for (auto item=root.firstChildElement();!item.isNull();item=item.nextSiblingElement()) {
        const bool deleted=item.tagName()=="DeleteMarker";
        if (!deleted && item.tagName()!="Version") continue;
        if (item.firstChildElement("Key").text()!=key) continue;
        auto id=item.firstChildElement("VersionId").text();
        if (id.isEmpty()) return false;
        versions.append({id,item.firstChildElement("LastModified").text(),deleted,
                         item.firstChildElement("IsLatest").text()=="true"});
      }
      const auto more=root.firstChildElement("IsTruncated").text();
      if (more=="false") return true;
      if (more!="true") return false;
      const auto next=root.firstChildElement("NextKeyMarker").text();
      if (next.isEmpty() || next.size()>1024) return false;
      if (next!=key) return true;
      marker="&key-marker="+encoded(next)+"&version-id-marker="+encoded(root.firstChildElement("NextVersionIdMarker").text());
      if (marker.size()>4096 || pages.contains(marker)) return false;
      pages.insert(marker);
    }
  }
  void load(QString path) {
    bucket=path.section('/',1,1);
    key=path.section('/',2);
    readable=call(Action::Stat,head) && !head.missing;
    tagged=readTags(original);
    listed=list();
    if (report && !(readable && tagged && listed)) report(FscText::tr("S3 object details"),false);
  }
  bool sameHead() {
    Result now;
    return readable && call(Action::Stat,now) && s3Prefix::matches(head,now) && now.version==head.version;
  }
  bool save(const Tags &tags) {
    Tags current,check;
    if (!tagged || tags.size()>10 || !readTags(current) || current!=original || !sameHead()) return false;
    QByteArray xml;
    QXmlStreamWriter w(&xml);
    w.writeStartElement("Tagging");
    w.writeDefaultNamespace("http://s3.amazonaws.com/doc/2006-03-01/");
    w.writeStartElement("TagSet");
    for (auto i=tags.begin();i!=tags.end();++i) {
      if (i.key().trimmed().isEmpty() || i.key().size()>128 || i.value().size()>256) return false;
      w.writeStartElement("Tag");
      w.writeTextElement("Key",i.key());
      w.writeTextElement("Value",i.value());
      w.writeEndElement();
    }
    w.writeEndElement();
    w.writeEndElement();
    Result r;
    const auto md5=QCryptographicHash::hash(xml,QCryptographicHash::Md5).toBase64();
    return call(Action::SetTags,r,encoded(QString::fromStdString(head.version)),
                {xml.toStdString(),md5.toStdString(),head.etag}) &&
           sameHead() && readTags(check) && check==tags;
  }
  bool restore(Version version) {
    if (!listed || !readable || version.latest || version.deleted || version.id.isEmpty() ||
        version.id=="null" || head.version.empty() || version.id.toStdString()==head.version) return false;
    Result config,src,r,after;
    const auto id=encoded(version.id);
    return call(Action::Versioning,config) &&
      parse(config,"VersioningConfiguration").firstChildElement("Status").text()=="Enabled" &&
      call(Action::VersionStat,src,id) && src.version==version.id.toStdString() && !src.etag.empty() &&
      src.size<=5ULL*1024*1024*1024 && sameHead() &&
      call(Action::Restore,r,id,{{},{},head.etag}) && !parse(r,"CopyObjectResult").isNull() &&
      call(Action::Stat,after) && !after.version.empty() && after.version!="null" &&
      head.version!=after.version && after.version!=src.version && after.version==r.version &&
      s3Prefix::matches(src,after,false);
  }
};
}

namespace s3Object {
inline void show(QWidget *parent,QString name,Report report) {
  const auto path=QDir(QString::fromStdString(engine::remoteCurrentDir())).filePath(name);
  if (!s3Prefix::safe(path.mid(1)) || name.contains('/') || path.count('/')<2) return;
  Object object;
  object.report=report;
  object.load(path);
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("S3 object details")+" — "+name);
  d.resize(740,580);
  auto *layout=new QVBoxLayout(&d);
  const auto denied=FscText::tr("Unavailable. Check access permissions.");
  auto *details=new QPlainTextEdit;
  details->setReadOnly(true);
  details->setObjectName("objectDetails");
  const auto &h=object.head;
  QStringList lines;
  if (object.readable) {
    lines<<FscText::tr("Size: %1 bytes").arg(h.size)
         <<FscText::tr("Content type: %1").arg(QString::fromStdString(h.type))
         <<FscText::tr("Storage class: %1").arg(h.storage.empty()?"STANDARD":QString::fromStdString(h.storage))
         <<FscText::tr("Version ID: %1").arg(h.version.empty()?"—":QString::fromStdString(h.version))
         <<FscText::tr("Metadata");
    for (auto &entry:h.metadata) lines<<QString::fromStdString(entry.first+" = "+entry.second);
  } else lines<<denied;
  details->setPlainText(lines.join("\n"));
  layout->addWidget(details);
  layout->addWidget(new QLabel(FscText::tr("Object tags")+(object.tagged?"":" · "+denied)));
  auto *tags=new QTableWidget(0,2);
  tags->setObjectName("objectTags");
  tags->setHorizontalHeaderLabels({FscText::tr("Key"),FscText::tr("Value")});
  tags->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  auto add=[&](QString k,QString v) {
    int row=tags->rowCount();
    tags->insertRow(row);
    tags->setItem(row,0,new QTableWidgetItem(k));
    tags->setItem(row,1,new QTableWidgetItem(v));
  };
  if (object.tagged) for (auto i=object.original.begin();i!=object.original.end();++i) add(i.key(),i.value());
  layout->addWidget(tags);
  auto *buttons=new QDialogButtonBox;
  auto action=[&](QString text,QString id,bool enabled,auto fn) {
    auto *b=buttons->addButton(text,QDialogButtonBox::ActionRole);
    b->setObjectName(id);
    b->setEnabled(enabled);
    QObject::connect(b,&QPushButton::clicked,&d,fn);
    return b;
  };
  const bool editable=object.readable && object.tagged && !h.etag.empty();
  tags->setEnabled(editable);
  action(FscText::tr("Add"),"addTag",editable,[&]{if (tags->rowCount()<10) add({},{});});
  action(FscText::tr("Remove"),"removeTag",editable,[&]{tags->removeRow(tags->currentRow());});
  auto confirm=[&](QString text) {
    QMessageBox box(QMessageBox::Question,d.windowTitle(),path+"\n"+text,QMessageBox::Ok|QMessageBox::Cancel,&d);
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::Cancel);
    return box.exec()==QMessageBox::Ok;
  };
  auto finish=[&](QString title,bool ok) {
    if (report) report(title,ok);
    if (!ok) {
      QMessageBox box(QMessageBox::Warning,title,FscText::tr("Change not verified. Reopen details to check permissions and the current version.")+"\n"+object.error,QMessageBox::Ok,&d);
      box.setTextFormat(Qt::PlainText);
      box.exec();
    }
    d.accept();
  };
  action(FscText::tr("Save tags"),"saveTags",editable,[&] {
    Tags changes;
    for (int i=0;i<tags->rowCount();++i) {
      const auto k=tags->item(i,0)->text();
      if (k.trimmed().isEmpty() || changes.contains(k)) {
        QMessageBox::warning(&d,d.windowTitle(),FscText::tr("Provide a unique nonempty key for each tag."));
        return;
      }
      changes.insert(k,tags->item(i,1)->text());
    }
    QStringList diff;
    for (auto i=object.original.begin();i!=object.original.end();++i)
      if (!changes.contains(i.key()) || changes.value(i.key())!=i.value()) diff<<"− "+i.key()+" = "+i.value();
    for (auto i=changes.begin();i!=changes.end();++i)
      if (!object.original.contains(i.key()) || object.original.value(i.key())!=i.value()) diff<<"+ "+i.key()+" = "+i.value();
    if (!diff.isEmpty() && confirm(diff.join("\n"))) {
      object.error.clear();
      finish(FscText::tr("Save tags"),object.save(changes));
    }
  });
  layout->addWidget(buttons);
  layout->addWidget(new QLabel(FscText::tr("Versions")+(object.listed?"":" · "+denied)));
  auto *versions=new QTableWidget(0,3);
  versions->setObjectName("objectVersions");
  versions->setEditTriggers(QAbstractItemView::NoEditTriggers);
  versions->setSelectionBehavior(QAbstractItemView::SelectRows);
  versions->setSelectionMode(QAbstractItemView::SingleSelection);
  versions->setHorizontalHeaderLabels({FscText::tr("Version"),FscText::tr("Modified"),FscText::tr("Status")});
  versions->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  if (object.listed) for (const auto &v:object.versions) {
    int row=versions->rowCount();
    versions->insertRow(row);
    versions->setItem(row,0,new QTableWidgetItem(v.id));
    versions->setItem(row,1,new QTableWidgetItem(v.time));
    versions->setItem(row,2,new QTableWidgetItem(v.deleted?FscText::tr("Delete marker"):v.latest?FscText::tr("Current"):QString()));
  }
  layout->addWidget(versions);
  buttons=new QDialogButtonBox(QDialogButtonBox::Close);
  auto *restore=action(FscText::tr("Restore version"),"restoreVersion",false,[&] {
    const auto v=object.versions.value(versions->currentRow());
    if (confirm(FscText::tr("Copy version %1 to a new current version? The bucket defaults apply to the new ACL.").arg(v.id))) {
      object.error.clear();
      finish(FscText::tr("Restore version"),object.restore(v));
    }
  });
  QObject::connect(versions,&QTableWidget::currentCellChanged,&d,[&](int i) {
    const auto v=object.versions.value(i);
    restore->setEnabled(i>=0 && object.readable && !h.version.empty() && !v.latest && !v.deleted && v.id!="null");
  });
  QObject::connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  layout->addWidget(buttons);
  d.exec();
}
}
