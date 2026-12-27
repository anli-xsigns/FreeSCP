#pragma once
#include "enginebridge.h"
#include <QtNetwork>
#include <QtWidgets>
#include <optional>

namespace cloudDrive {
constexpr int maxBytes=128*1024*1024;
using Object=QJsonObject;
inline QByteArray component(QString value) {return QUrl::toPercentEncoding(value);}
inline bool validId(QString id) {
  return QRegularExpression("\\A[0-9a-zA-Z!_.-]{1,512}\\z").match(id).hasMatch() && id!="." && id!="..";
}
inline bool validName(QString name) {
  return !name.isEmpty() && name.trimmed()==name && name!="." && !name.endsWith('.') &&
    !name.contains(QRegularExpression("[/\\\\:*?\"<>|\\x00-\\x1f]"));
}
inline QByteArray randomString() {
  QByteArray bytes(32,'\0');
  for (int i=0;i<32;i+=4) {
    auto word=QRandomGenerator::system()->generate();
    memcpy(bytes.data()+i,&word,4);
  }
  return bytes.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals);
}
struct Auth:QObject {
  QTcpServer listener;
  QByteArray state,verifier,redirect;
  void reset() {listener.close();state.clear();verifier.clear();redirect.clear();}
  explicit Auth(std::function<void(QString)> accept) {
    connect(&listener,&QTcpServer::newConnection,this,[this,accept]{
      auto *socket=listener.nextPendingConnection();
      if (!socket) return;
      socket->setReadBufferSize(16384);
      QTimer::singleShot(10000,socket,&QObject::deleteLater);
      connect(socket,&QTcpSocket::disconnected,socket,&QObject::deleteLater);
      connect(socket,&QIODevice::readyRead,this,[this,socket,accept]{
        if (!socket->canReadLine()) return;
        auto request=socket->readLine().trimmed().split(' ');
        auto url=QUrl::fromEncoded(request.value(1),QUrl::StrictMode);
        QUrlQuery q(url);
        bool ok=listener.isListening() && request.value(0)=="GET" &&
                url.isRelative() && url.authority().isEmpty() && url.path()=="/" &&
                q.allQueryItemValues("state")==QStringList{QString::fromLatin1(state)} &&
                q.allQueryItemValues("code").size()==1 && !q.hasQueryItem("error") &&
                !q.queryItemValue("code").isEmpty();
        socket->write(ok?"HTTP/1.1 200 OK\r\nCache-Control: no-store\r\nConnection: close\r\n\r\nFreeSCP"
                        :"HTTP/1.1 400 Bad Request\r\nConnection: close\r\n\r\n");
        socket->disconnectFromHost();
        if (ok) {listener.close();accept(q.queryItemValue("code",QUrl::FullyDecoded));}
      });
    });
  }
  QUrl begin(QString app,quint16 port=0) {
    reset();
    if (!listener.listen(QHostAddress::LocalHost,port)) return {};
    redirect="http://localhost:"+QByteArray::number(listener.serverPort())+"/";
    state=randomString();verifier=randomString();
    auto hash=QCryptographicHash::hash(verifier,QCryptographicHash::Sha256);
    return QUrl::fromEncoded("https://login.microsoftonline.com/common/oauth2/v2.0/authorize?client_id="+
      component(app)+"&response_type=code&response_mode=query&prompt=select_account&scope=Files.ReadWrite%20User.Read"
      "&redirect_uri="+component(redirect)+"&state="+state+"&code_challenge_method=S256&code_challenge="+
      hash.toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals));
  }
};
struct Response {
  int status;
  QByteArray bytes;
  QUrl location;
  Object json() const {return QJsonDocument::fromJson(bytes).object();}
};
struct Connection {
  QString app,user,drive,name;
  QStringList fields() const {return {app,user,drive,name};}
  bool valid() const {return !QUuid(app).isNull() && validId(user) && validId(drive);}
  bool matches(Connection other) const {
    return app==other.app && user==other.user && drive==other.drive;
  }
};
inline QList<Connection> profiles() {
  QList<Connection> result;
  for (auto v:QSettings().value("cloud/oneDrive").toList()) {
    auto f=v.toStringList();
    Connection c{f.value(0),f.value(1),f.value(2),f.value(3)};
    if (c.valid()) result.append(c);
  }
  return result;
}
inline bool save(Connection current,bool remove=false) {
  if (!current.valid()) return false;
  QVariantList all;
  if (!remove) all.append(current.fields());
  for (auto other:profiles()) if (!current.matches(other)) all.append(other.fields());
  QSettings db;
  db.setValue("cloud/oneDrive",all);db.sync();
  return db.status()==QSettings::NoError;
}
struct Item {
  QString id,name,etag;
  bool folder=false;
  qint64 size=-1;
};
inline Item item(Object obj,QString drive) {
  auto parent=obj.value("parentReference").toObject();
  Item file{obj["id"].toString(),obj["name"].toString(),obj["eTag"].toString(),
            obj["folder"].isObject(),obj["size"].toInteger(-1)};
  if (!validId(file.id) || !validName(file.name) || obj.contains("remoteItem") ||
      (parent.contains("driveId") && parent["driveId"].toString()!=drive) ||
      file.etag.isEmpty() || file.etag.contains('\n') || file.etag.contains('\r') ||
      (!file.folder && (!obj["file"].isObject() || file.size<0))) return {};
  return file;
}
inline QByteArray json(Object object) {return QJsonDocument(object).toJson(QJsonDocument::Compact);}
class Browser:public QDialog {
  QNetworkAccessManager manager;
  QPointer<QNetworkReply> active;
  QByteArray token;
  QTimer loginTimer;
  int generation=0;
  QUrl graph(QString path) const {return QUrl("https://graph.microsoft.com/v1.0/"+path);}
  QString base() const {return "drives/"+current.drive+"/";}
  QString folder() const {return parents.isEmpty()?"root":"items/"+parents.last().id;}
  QUrl children() const {return graph(base()+folder()+"/children");}
  QUrl object(Item it) const {return graph(base()+"items/"+it.id);}
  void request(QUrl url,QByteArray method,QByteArray data,std::function<void(Response)> then,
               QByteArray match={},QByteArray range={},bool bearer=true) {
    if (engine::credentialsLocked || !url.isValid() || url.scheme()!="https" || !url.userInfo().isEmpty()
        || url.hasFragment() || url.port(443)!=443 || (bearer && (url.host()!="graph.microsoft.com" || token.isEmpty())))
      return fail();
#ifdef FREESCP_SYNC_TEST
    auto port=qEnvironmentVariableIntValue("DRIVE_TEST_PORT");
    if (port>0) {url.setScheme("http");url.setHost("127.0.0.1");url.setPort(port);}
#endif
    QNetworkRequest req(url);
    req.setTransferTimeout(30000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    if (bearer) req.setRawHeader("Authorization","Bearer "+token);
    if (!match.isEmpty()) req.setRawHeader("If-Match",match);
    if (!range.isEmpty()) req.setRawHeader("Content-Range",range);
    if (method=="PUT" || method=="POST" || method=="PATCH") {
      req.setRawHeader("Content-Type",method=="PUT"?"application/octet-stream":
          bearer?"application/json":"application/x-www-form-urlencoded");
      req.setRawHeader("Content-Length",QByteArray::number(data.size()));
    }
    auto *r=manager.sendCustomRequest(req,method,data);
    active=r;
    connect(r,&QIODevice::readyRead,this,[r]{if (r->bytesAvailable()>maxBytes) r->abort();});
    connect(r,&QNetworkReply::finished,this,[this,r,epoch=generation,then]{
      r->deleteLater();
      if (epoch!=generation) return;
      active=nullptr;
      int code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      if (r->error() || engine::credentialsLocked || r->bytesAvailable()>maxBytes) return fail(code);
      then({code,r->readAll(),r->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl()});
    });
  }
public:
  Auth auth{[this](QString code){exchange(code);}};
  Connection current,wanted;
  QList<Item> entries,parents;
  QUrl next;
  bool busy=false;
  QLineEdit *app=new QLineEdit;
  QComboBox *saved=new QComboBox;
  QLabel *identity=new QLabel,*status=new QLabel;
  QTreeWidget *tree=new QTreeWidget,*history=new QTreeWidget;
  QTreeWidgetItem *job=nullptr;
  QWidget *tools=new QWidget;
  QPushButton *remember=nullptr,*login=nullptr,*more=nullptr;
  std::function<bool(QUrl)> open=[](QUrl url){return QDesktopServices::openUrl(url);};
  std::function<bool(QString)> confirm=[this](QString msg){
    QMessageBox box(QMessageBox::Warning,windowTitle(),msg,QMessageBox::Yes|QMessageBox::No,this);
    box.setTextFormat(Qt::PlainText);box.setDefaultButton(QMessageBox::No);
    return box.exec()==QMessageBox::Yes;
  };
  void refresh() {
    QSignalBlocker blocker(saved);saved->clear();
    saved->addItem(FscText::tr("Choose another Microsoft account"));
    for (auto c:profiles()) saved->addItem(c.name,c.fields());
  }
  void state(bool running) {
    busy=running;
    bool signedIn=current.valid();
    login->setEnabled(!running && !signedIn);
    app->setEnabled(!signedIn && !running);
    saved->setEnabled(!signedIn && !running);
    tools->setEnabled(signedIn && !running);
    remember->setEnabled(signedIn && !running);
    more->setEnabled(!next.isEmpty());
    if (running) status->setText(FscText::tr("Running"));
  }
  void fail(int code=0) {
    auth.reset();loginTimer.stop();
    if (job) {job->setText(2,FscText::tr("Check target"));job=nullptr;}
    if (!current.valid() || code==401) token.clear();
    state(false);
    if (current.valid() && token.isEmpty()) {tools->setDisabled(true);remember->setDisabled(true);}
    status->setText(code==401?FscText::tr("Session expired. Disconnect and sign in again."):
      FscText::tr("Incomplete (HTTP %1). Refresh and check the target.").arg(code));
  }
  void stop() {
    ++generation;
    if (active) active->abort();
    fail();
  }
  void leave() {
    stop();token.clear();current={};wanted={};identity->clear();entries.clear();
    parents.clear();tree->clear();next=QUrl();state(false);refresh();status->clear();
  }
  void signIn() {
    if (busy || current.valid() || engine::credentialsLocked) return;
    auto fields=saved->currentData().toStringList();
    wanted={app->text(),fields.value(1),fields.value(2),fields.value(3)};
    if (!QRegularExpression("\\A[0-9A-Fa-f-]{36}\\z").match(wanted.app).hasMatch() ||
        QUuid(wanted.app).isNull()) return fail();
    state(true);
    auto url=auth.begin(wanted.app);
    if (url.isEmpty() || !open(url)) return fail();
    loginTimer.start(180000);
  }
  void exchange(QString code) {
    loginTimer.stop();
    auto body="client_id="+component(wanted.app)+"&grant_type=authorization_code&code="+component(code)+
      "&redirect_uri="+component(auth.redirect)+"&code_verifier="+auth.verifier;
    auth.reset();
    request(QUrl("https://login.microsoftonline.com/common/oauth2/v2.0/token"),"POST",body,[this](Response r){
      token=r.json()["access_token"].toString().toUtf8();
      if (r.status!=200 || token.isEmpty() || token.contains('\n') || token.contains('\r')) return fail();
      request(graph("me"),"GET",{},[this](Response result){
        auto account=result.json();
        if (result.status!=200 || !validId(account["id"].toString())) return fail();
        request(graph("me/drive"),"GET",{},[this,account](Response response){
          auto drive=response.json();
          Connection found{wanted.app,account["id"].toString(),drive["id"].toString(),
            account["userPrincipalName"].toString()+" · "+drive["name"].toString()+" ("+drive["driveType"].toString()+")"};
          if (!found.valid() || response.status!=200 || (!wanted.user.isEmpty() && !wanted.matches(found)))
            return fail();
          current=found;
          identity->setText(found.name+" · "+found.drive);
          list();
        });
      });
    },{},{},false);
  }

  void list(bool append=false) {
    if (!current.valid()) return;
    state(true);
    if (!append) {entries.clear();tree->clear();next=QUrl();}
    auto url=append?next:children();
    request(url,"GET",{},[this](Response r){
      auto obj=r.json();
      if (r.status!=200 || !obj["value"].isArray()) return fail(r.status);
      next=QUrl(obj["@odata.nextLink"].toString());
      if (!next.isEmpty() && (next.path()!=children().path() || next.host()!="graph.microsoft.com" ||
          next.scheme()!="https")) {next=QUrl();return fail();}
      int skipped=0;
      for (auto value:obj["value"].toArray()) {
        auto it=item(value.toObject(),current.drive);
        if (it.id.isEmpty()) {++skipped;continue;}
        auto *row=new QTreeWidgetItem(tree,{it.name,it.folder?QString():QString::number(it.size)});
        row->setIcon(0,style()->standardIcon(it.folder?QStyle::SP_DirIcon:QStyle::SP_FileIcon));
        row->setData(0,Qt::UserRole,entries.size());entries.append(it);
      }
      state(false);
      status->setText(FscText::tr("%1 entries · %2 unsupported").arg(entries.size()).arg(skipped));
      QStringList path;
      for (auto p:parents) path.append(p.name);
      tree->headerItem()->setText(0,"/"+path.join('/'));
    });
  }
  void start(QString action,QString name) {
    state(true);
    job=new QTreeWidgetItem(history,{current.name,action+" · "+name,FscText::tr("Running")});
    job->setToolTip(0,current.name+" · "+current.drive);history->scrollToItem(job);
  }
  void done() {
    job->setText(2,FscText::tr("Done"));job=nullptr;
    list();
  }
  void modify(Item it,QString name,bool remove=false) {
    if (busy || !current.valid() || (!remove && !validName(name))) return;
    bool create=it.id.isEmpty();
    if (remove && create) return;
    if (!create && !confirm(current.name+"\n"+(remove?FscText::tr("Delete %1?").arg(it.name):
         FscText::tr("Rename %1 to %2?").arg(it.name,name)))) return;
    if (engine::credentialsLocked || !current.valid()) return;
    start(remove?FscText::tr("Delete"):create?FscText::tr("New Folder"):FscText::tr("Rename"),create?name:it.name);
    Object change{{"name",name},{"@microsoft.graph.conflictBehavior","fail"}};
    if (create) change["folder"]=Object{};
    request(create?children():object(it),remove?"DELETE":create?"POST":"PATCH",remove?QByteArray():json(change),
      [this,create,it,name,remove](Response r){
        if (remove) {if (r.status==204) return done();return fail(r.status);}
        auto result=item(r.json(),current.drive);
        if ((r.status==200 || r.status==201) && !result.id.isEmpty() && result.name==name &&
            (create?result.folder:result.id==it.id)) return done();
        fail(r.status);
      },it.etag.toUtf8());
  }
  void download(Item it,QString path) {
    if (busy || it.folder || it.id.isEmpty() || path.isEmpty()) return;
    if (it.size>maxBytes) {status->setText(FscText::tr("File exceeds 128 MiB."));return;}
    if (QFileInfo::exists(path) || QFileInfo(path).isSymLink()) {
      status->setText(FscText::tr("Choose a new file name."));return;
    }
    start(FscText::tr("Download"),it.name);
    request(QUrl(object(it).toString()+"/content"),"GET",{},[this,it,path](Response r){
      auto receive=[this,it,path](Response reply){
        if (reply.status!=200 || reply.bytes.size()!=it.size) return fail(reply.status);
        request(object(it),"GET",{},[this,it,path,bytes=reply.bytes](Response check){
          auto after=item(check.json(),current.drive);
          if (check.status!=200 || after.id!=it.id || after.etag!=it.etag) return fail(check.status);
          QTemporaryFile out(path+".XXXXXX");
          if (!out.open() || out.write(bytes)!=bytes.size() || !out.flush()) return fail();
          out.close();
          if (!out.rename(path)) return fail();
          out.setAutoRemove(false);
          done();
        });
      };
      if (r.status==302 && !r.location.isEmpty()) request(r.location,"GET",{},receive,{},{},false);
      else receive(r);
    });
  }
  void sendChunk(QUrl session,QString name,QByteArray bytes,int pos) {
    constexpr int size=10*320*1024;
    auto part=bytes.mid(pos,size);
    int end=pos+part.size();
    auto range="bytes "+QByteArray::number(pos)+"-"+QByteArray::number(end-1)+"/"+QByteArray::number(bytes.size());
    request(session,"PUT",part,[this,session,name,bytes,end](Response r){
      if (end<bytes.size()) {
        auto ranges=r.json()["nextExpectedRanges"].toArray();
        if (r.status!=202 || ranges.isEmpty() || ranges.first().toString()!=QString::number(end)+"-")
          return fail(r.status);
        return sendChunk(session,name,bytes,end);
      }
      uploaded(r,name,bytes.size());
    },{},range,false);
  }
  void uploaded(Response r,QString name,qint64 count) {
    auto it=item(r.json(),current.drive);
    if (r.status!=201 || it.id.isEmpty() || it.name!=name || it.size!=count) return fail(r.status);
    done();
  }
  void upload(QString path) {
    if (busy || !current.valid() || path.isEmpty()) return;
    QFileInfo info(path);
    auto name=info.fileName();
    start(FscText::tr("Upload"),name);
    QFile f(path);
    if (!validName(name) || info.isSymLink() || !info.isFile() || info.size()>maxBytes ||
        !f.open(QFile::ReadOnly)) return fail();
    auto bytes=f.read(maxBytes+1);
    if (!f.atEnd() || f.error()!=QFile::NoError || bytes.size()!=info.size()) return fail();
    auto dest=base()+folder()+":/"+component(name)+":/";
    if (bytes.isEmpty()) {
      return request(graph(dest+"content?@microsoft.graph.conflictBehavior=fail"),"PUT",bytes,
                     [this,name](Response r){uploaded(r,name,0);});
    }
    Object options{{"item",Object{{"@microsoft.graph.conflictBehavior","fail"},{"name",name}}}};
    request(graph(dest+"createUploadSession"),"POST",json(options),[this,name,bytes](Response r){
      auto url=QUrl(r.json()["uploadUrl"].toString());
      if (r.status!=200 || url.isEmpty()) return fail(r.status);
      sendChunk(url,name,bytes,0);
    });
  }
  ~Browser() override {++generation;if (active) active->abort();}
  explicit Browser(QWidget *parent=nullptr):QDialog(parent) {
    setWindowTitle(FscText::tr("OneDrive"));
    auto *box=new QVBoxLayout(this);
    auto button=[this](QBoxLayout *bar,QString title,auto cb){
      auto *b=new QPushButton(title);b->setAutoDefault(false);bar->addWidget(b);
      connect(b,&QPushButton::clicked,this,cb);
      return b;
    };
    auto *row=new QHBoxLayout;
    box->addLayout(row);
    saved->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    saved->setMinimumContentsLength(15);row->addWidget(saved,1);
    connect(saved,&QComboBox::currentIndexChanged,this,[this]{
      app->setText(saved->currentData().toStringList().value(0));app->setReadOnly(saved->currentIndex()>0);
    });
    remember=button(row,FscText::tr("Save"),[this]{if (save(current)) refresh();else fail();});
    button(row,FscText::tr("Disconnect"),[this]{leave();app->setReadOnly(false);});
    auto *credentials=new QHBoxLayout;box->addLayout(credentials);
    credentials->addWidget(new QLabel(FscText::tr("Public client ID")));credentials->addWidget(app);
    login=button(credentials,FscText::tr("Sign in via browser"),[this]{signIn();});
    for (auto *label:{identity,status}) {label->setTextFormat(Qt::PlainText);label->setWordWrap(true);}
    box->addWidget(identity);box->addWidget(tools,1);
    auto *files=new QVBoxLayout(tools);files->setContentsMargins(0,0,0,0);
    auto *nav=new QHBoxLayout;files->addLayout(nav);
    button(nav,FscText::tr("Up"),[this]{if (!parents.isEmpty()) {parents.removeLast();list();}});
    button(nav,FscText::tr("Refresh"),[this]{list();});
    more=button(nav,FscText::tr("More"),[this]{list(true);});
    tree->setHeaderLabels({"/",FscText::tr("Bytes")});
    history->setHeaderLabels({FscText::tr("Account"),FscText::tr("Action"),FscText::tr("Status")});
    for (auto *view:{tree,history}) {
      view->setRootIsDecorated(false);
      view->header()->setStretchLastSection(false);
      view->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
      view->header()->setSectionResizeMode(view==tree?0:1,QHeaderView::Stretch);
      if (view==history) {view->header()->setSectionResizeMode(0,QHeaderView::Interactive);view->setColumnWidth(0,160);}
    }
    files->addWidget(tree,1);
    auto selected=[this]{
      auto *row=tree->currentItem();
      return row?entries.value(row->data(0,Qt::UserRole).toInt()):Item{};
    };
    connect(tree,&QTreeWidget::itemActivated,this,[this,selected]{
      auto it=selected();
      if (it.folder) {parents.append(it);list();}
    });
    auto *actions=new QHBoxLayout;files->addLayout(actions);
    button(actions,FscText::tr("New Folder"),[this]{
      modify({},QInputDialog::getText(this,windowTitle(),FscText::tr("Name")));
    });
    button(actions,FscText::tr("Rename"),[this,selected]{
      auto it=selected();
      if (!it.id.isEmpty()) modify(it,QInputDialog::getText(this,windowTitle(),FscText::tr("Name"),QLineEdit::Normal,it.name));
    });
    button(actions,FscText::tr("Delete"),[this,selected]{modify(selected(),{},true);});
    button(actions,FscText::tr("Upload"),[this]{upload(QFileDialog::getOpenFileName(this));});
    button(actions,FscText::tr("Download"),[this,selected]{
      auto it=selected();
      if (!it.id.isEmpty() && !it.folder) download(it,QFileDialog::getSaveFileName(this,{},it.name));
    });
    history->setMaximumHeight(145);box->addWidget(history);
    auto *bottom=new QHBoxLayout;box->addLayout(bottom);bottom->addWidget(status,1);
    button(bottom,FscText::tr("Stop"),[this]{stop();});
    loginTimer.setSingleShot(true);
    connect(&loginTimer,&QTimer::timeout,this,[this]{stop();});
    auto *timer=new QTimer(this);
    connect(timer,&QTimer::timeout,this,[this]{if (engine::credentialsLocked && (busy || current.valid())) leave();});
    timer->start(500);
    refresh();state(false);resize(690,580);
  }
};
}
