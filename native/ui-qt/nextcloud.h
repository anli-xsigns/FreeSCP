#pragma once
#include "protectedpaths.h"
#include <QtNetwork>
#include <QtWidgets>
#include <QDomDocument>

namespace nextcloud {
inline bool valid(QString path) {
  if (!path.startsWith('/') || path.contains(QRegularExpression("[\\x00-\\x1f\\\\]"))) return false;
  for (auto part:path.mid(1).split('/')) if (part=="." || part==".." || part.isEmpty()) return false;
  return true;
}
struct Result {
  int status=0;
  QByteArray body;
  QJsonValue data() const {
    auto ocs=QJsonDocument::fromJson(body).object()["ocs"].toObject();
    if (status!=200 || ocs["meta"].toObject()["status"].toString()!="ok") return {};
    return ocs["data"];
  }
};
inline QString prop(QDomElement root,QString key,QString ns="http://owncloud.org/ns") {
  return root.elementsByTagNameNS(ns,key).at(0).toElement().text();
}
struct File {
  QString favorite,permissions,owner,etag,id;
  bool folder=false;
};
struct Deleted {QString name,original,id;};
struct Service {
  QNetworkAccessManager network;
  QUrl server;
  QString base,user,path;
  QByteArray authorization;
  std::function<bool()> allowed;
  QJsonObject links;
  bool supported=false,trash=false;
  QString files() const {return base+"/remote.php/dav/files/"+user;}
  QString bin() const {return base+"/remote.php/dav/trashbin/"+user;}
  QString sharing() const {return base+"/ocs/v2.php/apps/files_sharing/api/v1/shares";}
  QUrl url(QString route) const {
    auto out=server;
    out.setPath(route,QUrl::DecodedMode);
    return out;
  }
  bool init(const engine::ConnectOptions &o,QString selected,std::function<bool()> permit) {
    if (o.protocol!=engine::Protocol::WebDav || o.tunnel || o.proxyMethod || o.password.empty()) return false;
    server.setScheme("https");
#ifdef FREESCP_SYNC_TEST
    if (!o.tls && o.host=="127.0.0.1") server.setScheme("http");
#endif
    if (!o.tls && server.scheme()=="https") return false;
    user=QString::fromStdString(o.user);
    if (!valid("/"+user) || user.contains('/') || user.contains(':')) return false;
    server.setHost(QString::fromStdString(o.host));server.setPort(o.port);
    if (!server.isValid() || server.host().isEmpty() || o.port<=0 || o.port>65535) return false;
    auto root="/remote.php/dav/files/"+user;
    auto index=selected.indexOf(root+"/");
    if (index<0 || !valid(selected)) return false;
    base=selected.left(index);path=selected.mid(index+root.size());
    allowed=permit;
    authorization="Basic "+(user.toUtf8()+":"+QByteArray::fromStdString(o.password)).toBase64();
    return true;
  }
  bool writable(QString relative) const {
    return supported && allowed() && !engine::credentialsLocked && valid(relative)
      && protectedPaths::check(true,(files()+relative).toStdString())
      && protectedPaths::check(true,relative.toStdString());
  }
  Result send(QByteArray method,QString route,QByteArray body={},QByteArray match={},QString destination={},
              int depth=0,QByteArray query={}) {
    if (engine::credentialsLocked || authorization.isEmpty()) return {};
    auto endpoint=url(route);
    bool ocs=route.startsWith(base+"/ocs/");
    if (ocs) endpoint.setQuery(QString::fromLatin1("format=json"+query));
    QNetworkRequest request(endpoint);
    request.setTransferTimeout(12000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    request.setRawHeader("Authorization",authorization);
    if (ocs) request.setRawHeader("OCS-APIRequest","true");
    if (method=="PROPFIND") request.setRawHeader("Depth",QByteArray::number(depth));
    if (!body.isEmpty()) request.setRawHeader("Content-Type",ocs?"application/x-www-form-urlencoded":"application/xml");
    if (!match.isEmpty()) request.setRawHeader("If-Match",match);
    if (!destination.isEmpty()) {
      request.setRawHeader("Destination",url(destination).toEncoded());
      // The restore endpoint is a virtual node that always exists, not the file destination.
      if (!destination.startsWith(bin()+"/restore/")) request.setRawHeader("Overwrite","F");
    }
    auto *reply=network.sendCustomRequest(request,method,body);
    QEventLoop loop;
    QObject::connect(reply,&QIODevice::readyRead,&loop,[reply]{if (reply->bytesAvailable()>4194304) reply->abort();});
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    QTimer::singleShot(15000,reply,&QNetworkReply::abort);
    if (!reply->isFinished()) loop.exec(QEventLoop::ExcludeUserInputEvents);
    Result result;
    result.status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (!reply->error() && reply->bytesAvailable()<=4194304) result.body=reply->readAll();
    else if (result.status!=404) result.status=0;
    reply->deleteLater();
    return result;
  }
  bool discover() {
    supported=false;trash=false;links={};
    auto caps=send("GET",base+"/ocs/v2.php/cloud/capabilities").data().toObject()["capabilities"].toObject();
    if (caps.isEmpty() || !caps.contains("dav")) return false;
    auto sharing=caps["files_sharing"].toObject();
    if (sharing["api_enabled"].toBool()) links=sharing["public"].toObject();
    trash=caps["files"].toObject()["undelete"].toBool();
    supported=true;return true;
  }
  static QDomElement xml(Result r) {
    QDomDocument doc;
    if (r.status!=207 || r.body.contains("<!DOCTYPE") || !doc.setContent(r.body,true)) return {};
    return doc.documentElement();
  }
  static QByteArray find() {
    return R"(<d:propfind xmlns:d="DAV:" xmlns:oc="http://owncloud.org/ns" xmlns:nc="http://nextcloud.org/ns">
      <d:prop><oc:favorite/><oc:permissions/><oc:owner-id/><oc:fileid/><d:getetag/><d:resourcetype/>
      <nc:trashbin-original-location/></d:prop></d:propfind>)";
  }
  File inspect(QString relative) {
    if (!supported || !valid(relative)) return {};
    auto doc=xml(send("PROPFIND",files()+relative,find()));
    File f{prop(doc,"favorite"),prop(doc,"permissions"),prop(doc,"owner-id"),prop(doc,"getetag","DAV:"),
           prop(doc,"fileid"),doc.elementsByTagNameNS("DAV:","collection").count()>0};
    if (f.etag.contains('\r') || f.etag.contains('\n')) return {};
    return f;
  }
  bool favorite(bool enabled) {
    auto f=inspect(path);
    if (f.favorite.isEmpty() || f.etag.isEmpty() || !writable(path)) return false;
    auto value=enabled?QByteArray("1"):QByteArray("0");
    auto body="<d:propertyupdate xmlns:d=\"DAV:\" xmlns:oc=\"http://owncloud.org/ns\"><d:set><d:prop>"
      "<oc:favorite>"+value+"</oc:favorite></d:prop></d:set></d:propertyupdate>";
    auto r=send("PROPPATCH",files()+path,body,f.etag.toUtf8());
    return r.status==207 && inspect(path).favorite==value;
  }
  bool canShare(File f) const {
    return f.owner==user && !f.id.isEmpty() && !f.folder && links["enabled"].toBool() && f.permissions.contains('R');
  }
  QList<QJsonObject> shares(File f,bool &ok) {
    ok=false;
    if (!canShare(f)) return {};
    auto result=send("GET",sharing(),{},{},{},0,"&path="+QUrl::toPercentEncoding(path)).data();
    if (!result.isArray()) return {};
    QList<QJsonObject> out;
    for (auto value:result.toArray()) {
      auto item=value.toObject();
      if (item["share_type"].toInt()==3 && item["uid_owner"].toString()==user && item["path"].toString()==path &&
          item["file_source"].toVariant().toString()==f.id && item["id"].toVariant().toLongLong()>0)
        out.append(item);
    }
    ok=true;return out;
  }
  bool create(File original,QString password,QDate expires) {
    auto f=inspect(path);
    if (original.id!=f.id || original.etag!=f.etag || !canShare(f) || !writable(path) ||
        !expires.isValid() || expires<=QDate::currentDate() ||
        (links["password"].toObject()["enforced"].toBool() && password.isEmpty())) return false;
    auto body="shareType=3&permissions=1&path="+QUrl::toPercentEncoding(path)+"&expireDate="+expires.toString(Qt::ISODate).toUtf8();
    if (!password.isEmpty()) body+="&password="+QUrl::toPercentEncoding(password);
    auto result=send("POST",sharing(),body).data().toObject();
    const int rights=result["permissions"].toInt();
    // Nextcloud also reports the SHARE flag on public read links.
    return (rights==1 || rights==17) && result["file_source"].toVariant().toString()==f.id &&
           !result["url"].toString().isEmpty();
  }
  bool revoke(File original,qlonglong id) {
    auto f=inspect(path);
    if (original.id!=f.id || id<=0) return false;
    bool ok=false;
    for (auto item:shares(f,ok)) if (item["id"].toVariant().toLongLong()==id && writable(path)) {
      auto result=send("DELETE",sharing()+"/"+QString::number(id));
      return result.status==200 && !result.data().isNull();
    }
    return false;
  }
  QList<Deleted> deleted(bool &ok) {
    ok=false;
    if (!trash) return {};
    auto root=bin()+"/trash/";
    auto doc=xml(send("PROPFIND",root,find(),{},{},1));
    auto rows=doc.elementsByTagNameNS("DAV:","response");
    QList<Deleted> out;
    for (int i=0;i<rows.count();++i) {
      auto row=rows.at(i).toElement();
      auto href=QUrl(prop(row,"href","DAV:")).path();
      auto original=prop(row,"trashbin-original-location","http://nextcloud.org/ns");
      if (original.isEmpty() || !href.startsWith(root)) continue;
      if (!original.startsWith('/')) original.prepend('/');
      auto name=href.mid(root.size());
      if (name.endsWith('/')) name.chop(1);
      if (valid(original) && valid("/"+name) && !name.contains('/')) out.append({name,original,prop(row,"fileid")});
    }
    ok=rows.count()>0;return out;
  }
  bool restore(Deleted selected) {
    bool ok=false;
    for (auto row:deleted(ok)) if (row.name==selected.name && row.original==selected.original &&
        !row.id.isEmpty() && row.id==selected.id) {
      if (!writable(row.original) || send("PROPFIND",files()+row.original,find()).status!=404 ||
          !writable(row.original)) return false;
      auto result=send("MOVE",bin()+"/trash/"+row.name,{},{},bin()+"/restore/"+row.name);
      return result.status==201 && inspect(row.original).id==row.id;
    }
    return false;
  }
};

class Dialog:public QDialog {
public:
  Service service;
  File file;
  QLabel *status=new QLabel,*location=new QLabel;
  QPushButton *star,*create,*revoke,*restore;
  QTreeWidget *urls=new QTreeWidget,*items=new QTreeWidget;
  QLineEdit *password=new QLineEdit;
  QDateEdit *expiry=new QDateEdit(QDate::currentDate().addDays(7));
  QList<Deleted> deleted;
  bool ask(QString message) {
    QMessageBox box(QMessageBox::Question,windowTitle(),message,QMessageBox::Yes|QMessageBox::No,this);
    box.setTextFormat(Qt::PlainText);box.setDefaultButton(QMessageBox::No);
    return box.exec()==QMessageBox::Yes;
  }
  void reload(bool success=true) {
    urls->clear();items->clear();
    for (auto *b:{star,create,revoke,restore}) b->setEnabled(false);
    status->setText(FscText::tr("Nextcloud functions unavailable."));
    if (!service.discover()) {password->clear();password->setEnabled(false);expiry->setEnabled(false);return;}
    file=service.inspect(service.path);
    auto writable=service.writable(service.path);
    location->setText(service.user+" @ "+service.server.host()+" · "+service.path);
    star->setText(file.favorite=="1"?FscText::tr("Remove server favorite"):FscText::tr("Add server favorite"));
    star->setEnabled(writable && !file.favorite.isEmpty());
    bool shareOk=false,trashOk=false;
    for (auto share:service.shares(file,shareOk)) {
      auto *row=new QTreeWidgetItem(urls,{share["url"].toString(),share["expiration"].toString().left(10),
        share["permissions"].toVariant().toString()});
      row->setData(0,Qt::UserRole,share["id"].toVariant());
      row->setToolTip(0,row->text(0));

    }
    create->setEnabled(writable && shareOk);
    revoke->setEnabled(writable && urls->topLevelItemCount()>0);
    password->setEnabled(create->isEnabled());expiry->setEnabled(create->isEnabled());
    deleted=service.deleted(trashOk);
    for (auto row:deleted) {
      auto *item=new QTreeWidgetItem(items,{row.original,row.name});
      item->setToolTip(0,row.original);
    }
    restore->setEnabled(trashOk && !deleted.isEmpty() && service.allowed());
    status->setText(!success?FscText::tr("Change unconfirmed. Check rights and conflicts."):
      !trashOk?FscText::tr("Nextcloud trash unavailable."):!shareOk?FscText::tr("Public links unavailable for this item."):
      FscText::tr("Links grant read access. Nothing is sent automatically."));
  }
  explicit Dialog(QWidget *parent=nullptr):QDialog(parent) {
    setWindowTitle(FscText::tr("Nextcloud"));
    auto *box=new QVBoxLayout(this);
    auto line=[box]{auto *bar=new QHBoxLayout;box->addLayout(bar);return bar;};
    auto button=[this](QHBoxLayout *bar,QString title,auto action){
      auto *b=new QPushButton(title);bar->addWidget(b);b->setAutoDefault(false);
      connect(b,&QPushButton::clicked,this,action);return b;
    };
    for (auto *label:{location,status}) {label->setWordWrap(true);label->setTextFormat(Qt::PlainText);}
    box->addWidget(location);
    auto *top=line();
    star=button(top,{},[this]{reload(service.favorite(file.favorite!="1"));});
    button(top,FscText::tr("Refresh"),[this]{reload();});
    urls->setHeaderLabels({FscText::tr("Public link"),FscText::tr("Expires"),FscText::tr("Rights")});
    urls->setEditTriggers(QAbstractItemView::NoEditTriggers);
    connect(urls,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *row){
      QDialog d(this);d.setWindowTitle(FscText::tr("Public link"));
      auto *layout=new QVBoxLayout(&d);
      auto *text=new QLineEdit(row->text(0));text->setReadOnly(true);text->selectAll();
      layout->addWidget(text);d.resize(480,80);d.exec();
    });
    items->setHeaderLabels({FscText::tr("Nextcloud trash"),FscText::tr("Server name")});
    for (auto *view:{items,urls}) {
      view->setRootIsDecorated(false);view->header()->setStretchLastSection(false);
      view->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
      view->header()->setSectionResizeMode(0,QHeaderView::Stretch);
      view->header()->setMaximumSectionSize(330);
    }
    box->addWidget(urls);
    auto *options=line();
    options->addWidget(new QLabel(FscText::tr("Password")));options->addWidget(password,1);
    password->setEchoMode(QLineEdit::Password);
    options->addWidget(new QLabel(FscText::tr("Expires")));options->addWidget(expiry);
    expiry->setMinimumDate(QDate::currentDate().addDays(1));
    expiry->setCalendarPopup(true);
    auto *actions=line();
    create=button(actions,FscText::tr("Create read-only link"),[this]{
      if (!ask(FscText::tr("Allow anyone with the link to read %1 until %2?").arg(service.path,expiry->date().toString(Qt::ISODate)))) return;
      bool ok=service.create(file,password->text(),expiry->date());
      password->clear();reload(ok);
    });
    revoke=button(actions,FscText::tr("Revoke link"),[this]{
      auto *item=urls->currentItem();
      if (item && ask(FscText::tr("Revoke the selected public link for %1?").arg(service.path)))
        reload(service.revoke(file,item->data(0,Qt::UserRole).toLongLong()));
    });
    box->addWidget(items);
    auto *bottom=line();bottom->addWidget(status,1);
    restore=button(bottom,FscText::tr("Restore"),[this]{
      int i=items->indexOfTopLevelItem(items->currentItem());
      if (i>=0 && ask(FscText::tr("Restore %1 from Nextcloud trash?").arg(deleted[i].original)))
        reload(service.restore(deleted[i]));
    });
    auto *timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{if (engine::credentialsLocked) reject();});
    timer->start(500);
    resize(660,550);
  }
};
}
