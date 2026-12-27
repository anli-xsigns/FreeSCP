#pragma once
#include "enginebridge.h"
#include <QtWidgets>
#include <QtNetwork>
#include <QDomDocument>
#include <deque>
#include <optional>

namespace azure {
constexpr int limit=64*1024*1024;
struct Profile {
  QString account,container,root;
  QString endpoint() const { return "https://"+account+".blob.core.windows.net"; }
  bool valid() const {
    return QRegularExpression("\\A[a-z0-9]{3,24}\\z").match(account).hasMatch()
        && QRegularExpression("\\A[a-z0-9][a-z0-9-]{1,61}[a-z0-9]\\z").match(container).hasMatch()
        && !container.contains("--") && (root.isEmpty() || root.endsWith('/'))
        && !root.contains(QRegularExpression("[\\x00-\\x1f]"));
  }
  QStringList fields() const {return {account,container,root,endpoint()};}
};
inline QList<Profile> profiles() {
  QList<Profile> out;
  for (auto item:QSettings().value("azure/connections").toList()) {
    auto f=item.toStringList();
    Profile p{f.value(0),f.value(1),f.value(2)};
    if (p.valid() && p.fields()==f) out.append(p);
  }
  return out;
}
inline bool safeKey(QString key);
inline bool remember(Profile p,bool forget=false) {
  if (!p.valid() || (!p.root.isEmpty() && !safeKey(p.root))) return false;
  QVariantList list;
  if (!forget) list.append(p.fields());
  for (auto old:profiles()) if (old.fields()!=p.fields()) list.append(old.fields());
  QSettings db;
  db.setValue("azure/connections",list);
  db.sync();
  return db.status()==QSettings::NoError;
}
inline bool safeKey(QString key) {
  if (key.isEmpty() || key.contains(QRegularExpression("[\\x00-\\x1f\\\\]"))) return false;
  for (auto part:key.split('/')) if (part=="." || part=="..") return false;
  return true;
}
inline QByteArray encode(QString s) {return QUrl::toPercentEncoding(s);}
struct Result {
  int status=0;
  QByteArray data,etag;
  bool complete=false;
};
struct Request {
  QByteArray method,body,condition;
  QString key;
  QByteArray query;
};
class Client:public QObject {
  QNetworkAccessManager manager;
public:
  Profile profile;
  QByteArray token;
  QPointer<QNetworkReply> active;
  void send(Request r,std::function<void(Result)> done) {
    if (engine::credentialsLocked || !profile.valid() || token.isEmpty() ||
        (!r.key.isEmpty() && !safeKey(r.key))) {done({});return;}
    auto base=profile.endpoint().toUtf8();
#ifdef FREESCP_SYNC_TEST
    int port=qEnvironmentVariableIntValue("AZURE_TEST_PORT");
    if (port>0 && port<=65535) base="http://127.0.0.1:"+QByteArray::number(port);
#endif
    auto path=base+"/"+encode(profile.container);
    if (!r.key.isEmpty()) path+="/"+QUrl::toPercentEncoding(r.key,"/");
    QNetworkRequest req(QUrl::fromEncoded(path+"?"+r.query+token,QUrl::StrictMode));
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    req.setTransferTimeout(30000);
    req.setRawHeader("x-ms-version","2023-11-03");
    req.setRawHeader("Accept-Encoding","identity");
    if (!r.condition.isEmpty())
      req.setRawHeader(r.condition=="*"?"If-None-Match":"If-Match",r.condition);
    if (r.method=="PUT") {
      req.setRawHeader("x-ms-blob-type","BlockBlob");
      req.setRawHeader("Content-Type","application/octet-stream");
      req.setRawHeader("Content-Length",QByteArray::number(r.body.size()));
      req.setRawHeader("Content-MD5",QCryptographicHash::hash(r.body,QCryptographicHash::Md5).toBase64());
    }
    auto *reply=r.method=="HEAD"?manager.head(req):manager.sendCustomRequest(req,r.method,r.body);
    active=reply;
    connect(reply,&QIODevice::readyRead,this,[reply]{
      if (reply->bytesAvailable()>limit) reply->abort();
    });
    connect(reply,&QNetworkReply::finished,this,[this,reply,done]{
      reply->deleteLater();
      active=nullptr;
      Result result;
      result.status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      result.etag=reply->rawHeader("ETag");
      if (!reply->error() && reply->bytesAvailable()<=limit) {
        result.data=reply->readAll();
        result.complete=true;
      }
      done(result);
    });
  }
};
inline QByteArray tag(QString s) {
  auto value=s.toLatin1();
  if (!QRegularExpression("\\A\"?[a-zA-Z0-9_-]+\"?\\z").match(s).hasMatch()) return {};
  return value.startsWith('"') ? value : '"'+value+'"';
}
struct Entry {QString key; QByteArray etag; QString bytes;};
inline bool page(QByteArray xml,QString prefix,QList<Entry> &rows,QString &marker) {
  QDomDocument doc;
  if (xml.contains("<!DOCTYPE") || !doc.setContent(xml)) return false;
  auto root=doc.documentElement();
  auto blobs=root.firstChildElement("Blobs");
  if (root.tagName()!="EnumerationResults" || blobs.isNull()) return false;
  for (auto elem=blobs.firstChildElement();!elem.isNull();elem=elem.nextSiblingElement()) {
    auto name=elem.firstChildElement("Name");
    auto key=name.text();
    if (name.hasAttribute("Encoded") || !safeKey(key) || !key.startsWith(prefix)) return false;
    if (elem.tagName()=="BlobPrefix") {
      if (!key.endsWith('/') || key==prefix) return false;
      rows.append({key,{},{}});
    } else if (elem.tagName()=="Blob") {
      auto props=elem.firstChildElement("Properties");
      auto version=tag(props.firstChildElement("Etag").text());
      if (version.isEmpty()) return false;
      rows.append({key,version,props.firstChildElement("Content-Length").text()});
    } else return false;
  }
  marker=root.firstChildElement("NextMarker").text();
  return true;
}

enum Operation {Upload,Download,DeleteBlob};
struct Job {
  Operation op;
  Entry object;
  QString file;
  QTreeWidgetItem *row=nullptr;
  bool failed=false;
};
inline bool readFile(QString path,QByteArray &data) {
  QFile f(path);
  QFileInfo info(path);
  if (info.isSymLink() || !info.isFile() || info.size()>limit || !f.open(QFile::ReadOnly)) return false;
  data=f.read(limit+1);
  return data.size()<=limit && f.atEnd() && f.error()==QFile::NoError;
}
inline bool writeFile(QString path,const QByteArray &data,const std::optional<QByteArray> &old) {
  if (!old) {
    QTemporaryFile tmp(path+".XXXXXX");
    if (!tmp.open() || tmp.write(data)!=data.size() || !tmp.flush()) return false;
    tmp.close();
    if (!tmp.rename(path)) return false;
    tmp.setAutoRemove(false);
    return true;
  }
  QSaveFile out(path);
  QByteArray current;
  return QFileInfo(path).isWritable() && out.open(QFile::WriteOnly) && out.write(data)==data.size()
      && readFile(path,current) && current==*old && out.commit();
}

class Browser:public QDialog {
public:
  Client client;
  QLineEdit *account=new QLineEdit,*bucket=new QLineEdit,*start=new QLineEdit,*sas=new QLineEdit;
  QComboBox *saved=new QComboBox;
  QTreeWidget *objects=new QTreeWidget,*tasks=new QTreeWidget;
  QLabel *status=new QLabel,*location=new QLabel;
  QPushButton *more=nullptr,*up=nullptr;
  QCheckBox *readonly=new QCheckBox(FscText::tr("Read only"));
  QString prefix,marker;
  QList<Entry> entries;
  QList<Job> jobs;
  std::deque<int> pending;
  bool busy=false,stopped=false;
  std::function<bool(QString)> confirm=[this](QString message){
    QMessageBox box(QMessageBox::Warning,windowTitle(),message,QMessageBox::Yes|QMessageBox::No,this);
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::No);
    return box.exec()==QMessageBox::Yes;
  };
  Profile choice() const {
    auto root=start->text();
    if (!root.isEmpty() && !root.endsWith('/')) root+='/';
    return {account->text(),bucket->text(),root};
  }
  void refresh() {
    QSignalBlocker blocked(saved);
    saved->clear();
    saved->addItem(FscText::tr("Saved connections"));
    for (auto p:profiles()) saved->addItem(p.account+" / "+p.container+" / "+p.root);
  }
  void begin() {
    if (busy || engine::credentialsLocked) return;
    auto candidate=choice();
    auto token=sas->text().trimmed().toUtf8();
    if (token.startsWith('?')) token.remove(0,1);
    QUrlQuery query(QString::fromUtf8(token));
    QSet<QString> fields;
    static const QSet<QString> allowed={"sv","ss","srt","sp","st","se","sip","spr","sig","sr","si",
      "skoid","sktid","skt","ske","sks","skv","saoid","suoid","scid","ses","sdd"};
    for (auto pair:query.queryItems()) {
      if (!allowed.contains(pair.first) || fields.contains(pair.first)) {
        status->setText(FscText::tr("Check the account, container, prefix and SAS."));return;
      }
      fields.insert(pair.first);
    }
    if (!candidate.valid() || (!candidate.root.isEmpty() && !safeKey(candidate.root)) ||
        query.queryItemValue("sig").isEmpty() || token.contains('#') || token.contains(' ') ||
        !QUrl::fromEncoded("https://example.invalid/?"+token,QUrl::StrictMode).isValid()) {
      status->setText(FscText::tr("Check the account, container, prefix and SAS."));return;
    }
    if (!client.profile.account.isEmpty() && client.profile.fields()!=candidate.fields()) return;
    client.profile=candidate;
    client.token=token;
    sas->clear();
    for (auto *field:{account,bucket,start}) field->setReadOnly(true);
    saved->setEnabled(false);
    list(candidate.root);
  }
  void list(QString folder,bool next=false) {
    if (busy || client.token.isEmpty() || !folder.startsWith(client.profile.root)) return;
    busy=true;
    stopped=false;
    if (!next) {
      entries.clear();objects->clear();marker.clear();prefix=folder;
    }
    more->setEnabled(false);
    up->setEnabled(prefix!=client.profile.root);
    location->setText(client.profile.endpoint()+"/"+client.profile.container+"/"+prefix);
    status->setText(FscText::tr("Loading…"));
    QByteArray params="restype=container&comp=list&delimiter=%2F&maxresults=500&prefix="+encode(prefix)+"&";
    if (next) params+="marker="+encode(marker)+"&";
    client.send({"GET",{},{},{},params},[this](Result r){
      QList<Entry> rows;
      if (stopped || !r.complete || r.status!=200 || !page(r.data,prefix,rows,marker)) {
        status->setText(error(r.status));
      } else {
        for (auto row:rows) {
          auto *item=new QTreeWidgetItem(objects,{row.key.mid(prefix.size()),row.bytes});
          item->setData(0,Qt::UserRole,entries.size());
          item->setIcon(0,style()->standardIcon(row.etag.isEmpty()?QStyle::SP_DirIcon:QStyle::SP_FileIcon));
          entries.append(row);
        }
        status->setText(FscText::tr("Objects and folders: %1").arg(entries.size()));
      }
      more->setEnabled(!marker.isEmpty());
      busy=false;pump();
    });
  }
  QString error(int code) {
    if (code==403 || code==401) return FscText::tr("Access denied. Check permissions or enter a fresh SAS.");
    return FscText::tr("Incomplete or changed target (HTTP %1). Check before retrying.").arg(code);
  }
  void enqueue(Operation op,Entry entry,QString file={}) {
    if (client.token.isEmpty() || !entry.key.startsWith(client.profile.root) ||
        !safeKey(entry.key) || (op!=Upload && entry.etag.isEmpty())) return;
    auto action=op==Upload?FscText::tr("Upload"):op==Download?FscText::tr("Download"):FscText::tr("Delete");
    auto *row=new QTreeWidgetItem(tasks,QStringList{action,entry.key,FscText::tr("Waiting")});
    row->setToolTip(1,file);
    pending.push_back(jobs.size());
    jobs.append({op,entry,file,row});
    pump();
  }
  void finish(int i,bool ok,int code=0) {
    jobs[i].failed=!ok;
    jobs[i].row->setText(2,ok?FscText::tr("Done"):FscText::tr("Check target"));
    status->setText(ok?FscText::tr("Done"):error(code));
    busy=false;
    QTimer::singleShot(0,this,[this]{pump();});
  }
  void pump() {
    if (busy || pending.empty()) return;
    busy=true;stopped=false;
    int i=pending.front();pending.pop_front();
    auto job=jobs[i];
    auto key=job.object.key;
    job.row->setText(2,FscText::tr("Running"));
    if (job.op==Download) {
      std::optional<QByteArray> old;
      if (QFileInfo::exists(job.file)) {
        old.emplace();
        if (!readFile(job.file,*old) || !confirm(FscText::tr("Overwrite %1?").arg(job.file)))
          return finish(i,false);
      }
      client.send({"GET",{},job.object.etag,key,{}},[this,i,job,old](Result r){
        finish(i,!stopped && r.complete && r.status==200 && r.etag==job.object.etag &&
               job.object.bytes==QString::number(r.data.size()) && writeFile(job.file,r.data,old),r.status);
      });
      return;
    }
    if (readonly->isChecked()) return finish(i,false);
    client.send({"HEAD",{},{},key,{}},[this,i,job,key](Result r){
      bool exists=r.complete && r.status==200 && !tag(r.etag).isEmpty();
      if (stopped || readonly->isChecked() || (!exists && r.status!=404) ||
          (!job.object.etag.isEmpty() && job.object.etag!=r.etag))
        return finish(i,false,r.status);
      bool remove=job.op==DeleteBlob;
      if (exists && !confirm((remove?FscText::tr("Delete %1?"):FscText::tr("Overwrite %1?"))
          .arg(client.profile.account+"/"+client.profile.container+"/"+key))) return finish(i,false);
      QByteArray data;
      if (readonly->isChecked() || (!remove && !readFile(job.file,data))) return finish(i,false);
      client.send({remove?"DELETE":"PUT",data,exists?r.etag:QByteArray("*"),key,{}},
                  [this,i,remove](Result reply){
        finish(i,!stopped && reply.complete && reply.status==(remove?202:201),reply.status);
      });
    });
  }
  void cancel() {
    stopped=true;
    while (!pending.empty()) {
      auto &job=jobs[pending.front()];pending.pop_front();
      job.failed=true;job.row->setText(2,FscText::tr("Cancelled"));
    }
    if (client.active) client.active->abort();
  }
  void retry(int i) {
    if (i>=0 && i<jobs.size() && jobs[i].failed) {
      jobs[i].failed=false;
      pending.push_back(i);pump();
    }
  }

  explicit Browser(QWidget *parent=nullptr):QDialog(parent) {
    setWindowTitle(FscText::tr("Azure Blob Storage"));
    auto *box=new QVBoxLayout(this);
    auto bar=[&]{
      auto *line=new QHBoxLayout;
      box->addLayout(line);
      return line;
    };
    auto button=[this](QHBoxLayout *line,QString label,auto fn){
      auto *b=new QPushButton(label);line->addWidget(b);
      b->setAutoDefault(false);
      connect(b,&QPushButton::clicked,this,fn);
      return b;
    };
    auto *profilesRow=bar();
    saved->setMinimumContentsLength(12);
    saved->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    profilesRow->addWidget(saved,1);
    connect(saved,&QComboBox::currentIndexChanged,this,[this](int index){
      auto p=profiles().value(index-1);
      account->setText(p.account);bucket->setText(p.container);start->setText(p.root);sas->clear();
    });
    button(profilesRow,FscText::tr("Save"),[this]{
      if (remember(choice())) refresh();else status->setText(FscText::tr("Invalid profile"));
    });
    button(profilesRow,FscText::tr("Forget"),[this]{if (remember(choice(),true)) refresh();});
    auto *form=new QFormLayout;box->addLayout(form);
    form->addRow(FscText::tr("Storage account"),account);
    form->addRow(FscText::tr("Container"),bucket);
    form->addRow(FscText::tr("Start prefix"),start);
    sas->setEchoMode(QLineEdit::Password);
    form->addRow(FscText::tr("SAS (session only)"),sas);
    auto *nav=bar();
    button(nav,FscText::tr("Connect"),[this]{begin();});
    up=button(nav,FscText::tr("Up"),[this]{
      auto parent=prefix.chopped(1);
      list(parent.left(parent.lastIndexOf('/')+1));
    });
    up->setEnabled(false);
    button(nav,FscText::tr("Refresh"),[this]{list(prefix);});
    more=button(nav,FscText::tr("More"),[this]{list(prefix,true);});
    more->setEnabled(false);
    for (auto *label:{status,location}) {
      label->setTextFormat(Qt::PlainText);label->setWordWrap(true);
      label->setMinimumWidth(1);
      label->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    }
    box->addWidget(location);
    objects->setHeaderLabels({FscText::tr("Name"),FscText::tr("Bytes")});
    tasks->setHeaderLabels({FscText::tr("Action"),FscText::tr("Blob"),FscText::tr("Status")});
    for (auto *tree:{tasks,objects}) {
      tree->setRootIsDecorated(false);tree->setMinimumHeight(72);
      tree->header()->setStretchLastSection(false);
      tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
      tree->header()->setSectionResizeMode(tree==objects?0:1,QHeaderView::Stretch);
    }
    box->addWidget(objects,2);
    auto current=[this]{
      auto *row=objects->currentItem();
      return row?entries.value(row->data(0,Qt::UserRole).toInt()):Entry{};
    };
    connect(objects,&QTreeWidget::itemActivated,this,[this,current]{
      auto row=current();
      if (!row.key.isEmpty() && row.etag.isEmpty()) list(row.key);
    });
    auto *actions=bar();
    actions->addWidget(readonly);
    readonly->setChecked(true);
    auto *put=button(actions,FscText::tr("Upload"),[this]{
      auto path=QFileDialog::getOpenFileName(this);
      if (!path.isEmpty()) enqueue(Upload,{prefix+QFileInfo(path).fileName(),{},{}},path);
    });
    button(actions,FscText::tr("Download"),[this,current]{
      auto row=current();
      if (row.etag.isEmpty()) return;
      auto path=QFileDialog::getSaveFileName(this,{},QFileInfo(row.key).fileName(),{},nullptr,QFileDialog::DontConfirmOverwrite);
      if (!path.isEmpty()) enqueue(Download,row,path);
    });
    auto *del=button(actions,FscText::tr("Delete"),[this,current]{enqueue(DeleteBlob,current());});
    for (auto *b:{put,del}) {b->setEnabled(false);connect(readonly,&QCheckBox::toggled,b,&QWidget::setDisabled);}
    box->addWidget(tasks,1);
    auto *controls=bar();
    controls->addWidget(status,1);
    button(controls,FscText::tr("Retry"),[this]{retry(tasks->indexOfTopLevelItem(tasks->currentItem()));});
    button(controls,FscText::tr("Stop"),[this]{cancel();});
    refresh();resize(660,680);
    auto *timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{
      if (engine::credentialsLocked) {sas->clear();client.token.clear();cancel();}
    });
    timer->start(500);
  }
};
}
