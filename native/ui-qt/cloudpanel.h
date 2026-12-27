#pragma once
#include "azureblob.h"
#include "onedrive.h"

namespace cloudPanel {
using namespace cloudDrive;
using Callback=std::function<void(Object)>;
using Action=std::function<void()>;
inline QString trc(const char *key) {return FscText::tr(key);}
inline QByteArray json(Object o) {return QJsonDocument(o).toJson(QJsonDocument::Compact);}
inline QString str(Object o,QString key) {return o.value(key).toString();}
inline QString escaped(QString value) {return QString::fromLatin1(component(value));}
struct Row {
  QString id,name,revision,type;
  qint64 size=-1;
  QStringList formats;
  bool folder=false,downloadable=true;
};
struct Job {QTreeWidgetItem *line; Action run;};
class Panel:public QDialog {
public:
  const QString provider,scope;
  Auth auth{[this](QString code){exchange(code);}};
  QNetworkAccessManager manager;
  QPointer<QNetworkReply> active;
  QByteArray token;
  QString user,identity,folder,cursor;
  QStringList binding;
  QVector<QPair<QString,QString>> parents;
  QSet<QString> seen,pages;
  QList<Row> rows;
  std::deque<Job> pending;
  quint64 generation=0;
  bool busy=false,working=false;
  QComboBox *saved=new QComboBox;
  QLineEdit *app=new QLineEdit,*secret=new QLineEdit,*project=new QLineEdit,
            *bucket=new QLineEdit,*root=new QLineEdit;
  QLabel *account=new QLabel,*status=new QLabel,*location=new QLabel;
  QTreeWidget *view=new QTreeWidget,*queue=new QTreeWidget;
  QPushButton *login,*leave,*save,*stop,*more,*up,*reload,*upload,*download,*remove,*rename,*mkdir;
  QFormLayout *form=new QFormLayout;
  std::function<bool(QUrl)> open=[](QUrl u){return QDesktopServices::openUrl(u);};
  std::function<bool(QString)> confirm=[this](QString s){
    QMessageBox box(QMessageBox::Warning,provider,s,QMessageBox::Yes|QMessageBox::No,this);
    box.setTextFormat(Qt::PlainText);box.setDefaultButton(QMessageBox::No);
    return box.exec()==QMessageBox::Yes;
  };
  virtual bool validTarget() const=0;
  virtual QString initial() const=0;
  virtual void list()=0;
  virtual void put(QString path,Row existing)=0;
  virtual void get(Row row,QString path,QString format)=0;
  virtual void erase(Row row)=0;
  virtual void edit(Row,QString) {fail();}
  virtual bool replaceExisting() const {return true;}
  virtual bool dropbox() const {return false;}
  virtual void identify() {
    request("https://openidconnect.googleapis.com/v1/userinfo","GET",{},[this](Object o){
      auto id=str(o,"sub");
      if(!validId(id)) return fail();
      connected(id,str(o,"email")+" ("+id+")");
    });
  }
  QStringList profile() const {
    return {app->text().trimmed(),project->text(),bucket->text(),root->text(),user,identity};
  }
  QString key() const {return "providers/"+provider;}
  void refresh() {
    QSignalBlocker b(saved);
    saved->clear();saved->addItem(trc("New connection"));
    for(auto value:QSettings().value(key()).toList()) {
      auto f=value.toStringList();
      if(f.size()==6 && !f[4].isEmpty())
        saved->addItem(f[5]+" / "+f[2]+" / "+f[3],f);
    }
  }
  void remember() {
    if(user.isEmpty() || busy) return;
    QVariantList list{QVariant(profile())};
    QSettings db;
    for(auto item:db.value(key()).toList())
      if(item.toStringList()!=profile()) list.append(item);
    db.setValue(key(),list);db.sync();refresh();saved->setCurrentIndex(1);
    status->setText(db.status()==QSettings::NoError?trc("Saved"):trc("Save failed"));
  }
  Row selected() const {
    auto *item=view->currentItem();
    return item?rows.value(item->data(0,Qt::UserRole).toInt()):Row{};
  }
  void controls() {
    bool online=!user.isEmpty(),ready=online && !busy;
    for(auto *field:{app,secret,project,bucket,root}) field->setEnabled(!busy && !online);
    app->setReadOnly(!binding.isEmpty());
    saved->setEnabled(!busy && !online);
    login->setEnabled(!online && !busy);leave->setEnabled(online);
    stop->setEnabled(busy);more->setEnabled(ready && !cursor.isEmpty());
    up->setEnabled(ready && !parents.isEmpty());
    save->setEnabled(ready);reload->setEnabled(ready);
    auto row=selected();
    bool canQueue=ready || working;
    upload->setEnabled(canQueue);
    download->setEnabled(canQueue && !row.id.isEmpty() && !row.folder && row.downloadable);
    remove->setEnabled(canQueue && !row.id.isEmpty() && !row.folder);
    mkdir->setEnabled(ready);rename->setEnabled(ready && !row.id.isEmpty());
  }
  void cancel() {
    ++generation;auth.reset();
    if(active) active->abort();
    active=nullptr;
    for(auto &j:pending) j.line->setText(1,trc("Cancelled"));
    pending.clear();busy=working=false;
    if(user.isEmpty()) {token.clear();secret->clear();}
    secret->clear();status->setText(trc("Cancelled"));controls();
  }
  void disconnectAccount() {
    cancel();token.clear();user.clear();identity.clear();rows.clear();view->clear();
    account->clear();location->clear();parents.clear();cursor.clear();status->clear();controls();
  }
  void fail(int code=0) {
    bool expired=code==401;
    QString msg=expired?trc("Session expired. Sign in again."):code==403?trc("Access denied"):
      code==409 || code==412?trc("Target changed. Refresh before retrying."):
      trc("Operation failed (HTTP %1)").arg(code);
    if(expired) {
      auto *failed=pending.empty()?nullptr:pending.front().line;
      disconnectAccount();
      if(failed) failed->setText(1,msg);
    }
    for(auto &j:pending) j.line->setText(1,trc("Cancelled"));
    if(!pending.empty()) pending.front().line->setText(1,msg);
    pending.clear();working=busy=false;
    if(user.isEmpty()) {token.clear();secret->clear();}
    status->setText(msg);controls();
  }
  void run() {
    if(pending.empty()){working=busy=false;controls();return;}
    working=busy=true;controls();
    auto j=pending.front();j.line->setText(1,trc("Running"));j.run();
  }
  void enqueue(QString label,Action action) {
    if(user.isEmpty() || (busy && !working)) return;
    auto *line=new QTreeWidgetItem(queue,{label,trc("Waiting")});
    queue->scrollToItem(line);
    pending.push_back({line,action});if(!working) run();
  }
  void done() {
    if(working) {
      pending.front().line->setText(1,trc("Completed"));pending.pop_front();
      if(!pending.empty()) return run();
    }
    working=busy=false;status->setText(trc("Completed"));controls();
  }
  using Raw=std::function<void(QByteArray,QNetworkReply*)>;
  qint64 resumeAt=0;
  void send(QString url,QByteArray method,QByteArray body,Raw cb,
            QByteArray type={},bool bearer=true,QByteArray arg={},bool retried=false) {
    auto delay=resumeAt-QDateTime::currentMSecsSinceEpoch();
    if(delay>0) {
      status->setText(trc("Rate limited. Waiting…"));
      QTimer::singleShot(int(qMin<qint64>(delay,60000)),this,[=,epoch=generation]{
        if(epoch==generation) send(url,method,body,cb,type,bearer,arg,retried);
      });
      return;
    }
    QUrl u=QUrl::fromEncoded(url.toUtf8(),QUrl::StrictMode);
    if(engine::credentialsLocked || !u.isValid() || u.scheme()!="https" ||
       (bearer && token.isEmpty())) return fail();
#ifdef FREESCP_SYNC_TEST
    int port=qEnvironmentVariableIntValue("CLOUD_TEST_PORT");
    if(port>0){u.setScheme("http");u.setHost("127.0.0.1");u.setPort(port);}
#endif
    QNetworkRequest req(u);
    req.setTransferTimeout(30000);
    req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    req.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    req.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    if(bearer) req.setRawHeader("Authorization","Bearer "+token);
    if(!type.isEmpty()) req.setRawHeader("Content-Type",type);
    if(!arg.isEmpty()) req.setRawHeader("Dropbox-API-Arg",arg);
    req.setRawHeader("Accept-Encoding","identity");
    auto *r=manager.sendCustomRequest(req,method,body);
    active=r;
    connect(r,&QIODevice::readyRead,this,[r]{if(r->bytesAvailable()>azure::limit) r->abort();});
    connect(r,&QNetworkReply::finished,this,[=,epoch=generation]{
      r->deleteLater();if(epoch!=generation) return;
      active=nullptr;
      int code=r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      if(code==429 && dropbox()) {
        bool ok=false;
        auto seconds=r->rawHeader("Retry-After").toUInt(&ok);
        resumeAt=QDateTime::currentMSecsSinceEpoch()+1000LL*(ok?qMax(1u,seconds):60u);
        if(!retried && ok && seconds<=120) return send(url,method,body,cb,type,bearer,arg,true);
        return fail(code);
      }
      if(r->error() || code<200 || code>=300 || engine::credentialsLocked || r->bytesAvailable()>azure::limit)
        return fail(code);
      cb(r->readAll(),r);
    });
  }
  void request(QString url,QByteArray method,QByteArray data,Callback cb,
               QByteArray type="application/json",bool bearer=true) {
    send(url,method,data,[this,cb](QByteArray bytes,QNetworkReply*){
      auto doc=QJsonDocument::fromJson(bytes);
      if(!doc.isObject()) return fail();
      cb(doc.object());
    },type,bearer);
  }
  void signIn() {
    auto id=app->text().trimmed();
    if(busy || !user.isEmpty() || (!binding.empty() && binding.first()!=id) || !validTarget() || !validId(id) ||
       (!dropbox() && (!id.endsWith(".apps.googleusercontent.com") || secret->text().isEmpty())))
      return fail();
    busy=true;controls();
    quint16 port=dropbox()?53687:0;
#ifdef FREESCP_SYNC_TEST
    port=0;
#endif
    ++generation;
    if(auth.begin(id,port).isEmpty()) return fail();
    auth.redirect.replace("localhost","127.0.0.1");
    auto challenge=QCryptographicHash::hash(auth.verifier,QCryptographicHash::Sha256)
      .toBase64(QByteArray::Base64UrlEncoding|QByteArray::OmitTrailingEquals);
    auto base=dropbox()?"https://www.dropbox.com/oauth2/authorize?":"https://accounts.google.com/o/oauth2/v2/auth?prompt=select_account&";
    auto url=QUrl::fromEncoded(base+QByteArray("response_type=code&client_id=")+component(id)+
      "&redirect_uri="+component(auth.redirect)+"&scope="+component(scope)+"&state="+auth.state+
      "&code_challenge_method=S256&code_challenge="+challenge);
    status->setText(trc("Continue in your browser"));
    if(!open(url)) {cancel();return fail();}
    QTimer::singleShot(180000,this,[this,epoch=generation]{if(epoch==generation && auth.listener.isListening()) cancel();});
  }
  void exchange(QString code) {
    QByteArray data="grant_type=authorization_code&code="+component(code)+"&client_id="+
      component(app->text().trimmed())+"&redirect_uri="+component(auth.redirect)+"&code_verifier="+auth.verifier;
    if(!dropbox()) data+="&client_secret="+component(secret->text());
    auth.reset();secret->clear();
    request(dropbox()?"https://api.dropboxapi.com/oauth2/token":"https://oauth2.googleapis.com/token",
      "POST",data,[this](Object o){
        token=str(o,"access_token").toUtf8();
        if(token.isEmpty() || token.contains('\n') || token.contains('\r')) return fail(401);
        identify();
      },"application/x-www-form-urlencoded",false);
  }
  void connected(QString id,QString label) {
    if(id.isEmpty() || (!binding.isEmpty() && binding[4]!=id)) return fail(403);
    user=id;identity=label;binding=profile();account->setText(identity);
    parents.clear();browse(initial());
  }
  void browse(QString id,bool append=false) {
    busy=true;
    if(!append) {
      folder=id;rows.clear();view->clear();seen.clear();pages.clear();cursor.clear();
    }
    location->setText(folder.isEmpty()?"/":folder);status->setText(trc("Loading…"));controls();list();
  }
  void add(Row row) {
    if(row.id.isEmpty() || seen.contains(row.id)) return;
    seen.insert(row.id);
    auto *item=new QTreeWidgetItem(view,{row.name,row.type,row.size<0?QString():QString::number(row.size),row.id});
    item->setIcon(0,style()->standardIcon(row.folder?QStyle::SP_DirIcon:QStyle::SP_FileIcon));
    item->setToolTip(1,row.type);item->setData(0,Qt::UserRole,rows.size());item->setToolTip(3,row.id);rows.append(row);
  }
  void listed(QString next) {
    if(!next.isEmpty() && pages.contains(next)) return fail();
    pages.insert(next);cursor=next;busy=false;controls();
    status->setText(trc("Objects and folders: %1").arg(rows.size()));
  }
  void publish(QString file,QByteArray data) {
    if(!azure::writeFile(file,data,std::nullopt)) return fail();
    done();
  }
  Panel(QWidget *parent,QString title,QString permissions,bool objectStore=false,bool dbx=false):
    QDialog(parent),provider(title),scope(permissions) {
    setWindowTitle(title);resize(820,620);
    auto *layout=new QVBoxLayout(this);
    auto bar=[&](){auto *b=new QHBoxLayout;layout->addLayout(b);return b;};
    auto button=[this](QHBoxLayout *b,QString name,Action fn){
      auto *p=new QPushButton(name);p->setAutoDefault(false);
      connect(p,&QPushButton::clicked,this,fn);b->addWidget(p);return p;
    };
    for(auto *l:{account,status,location}) {l->setTextFormat(Qt::PlainText);l->setWordWrap(true);}
    auto *top=bar();top->addWidget(saved,1);saved->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    save=button(top,trc("Save"),[this]{remember();});
    leave=button(top,trc("Disconnect"),[this]{disconnectAccount();});
    layout->addLayout(form);
    form->addRow(trc("Client ID"),app);
    secret->setEchoMode(QLineEdit::Password);
    if(!dbx) form->addRow(trc("Client secret"),secret);
    else {secret->setParent(this);secret->hide();}
    if(objectStore) {form->addRow(trc("Project (optional)"),project);form->addRow(trc("Bucket"),bucket);}
    else for(auto *f:{project,bucket}) {f->setParent(this);f->hide();}
    if(dbx) {root->setParent(this);root->hide();}
    else form->addRow(objectStore?trc("Start prefix"):trc("Start folder ID"),root);
    auto *authBar=bar();authBar->addWidget(account,1);
    login=button(authBar,trc("Sign in"),[this]{signIn();});
    stop=button(authBar,trc("Cancel"),[this]{cancel();});
    auto *nav=bar();
    up=button(nav,trc("Up"),[this]{if(!parents.empty()) browse(parents.takeLast().first);});
    nav->addWidget(location,1);
    more=button(nav,trc("More"),[this]{browse(folder,true);});
    reload=button(nav,trc("Refresh"),[this]{browse(folder);});
    view->setHeaderLabels({trc("Name"),trc("Type"),trc("Bytes"),trc("Object ID")});
    view->setRootIsDecorated(false);view->setColumnWidth(0,210);view->setColumnWidth(2,75);layout->addWidget(view,3);
    auto *ops=bar();
    upload=button(ops,trc("Upload"),[this]{
      auto path=QFileDialog::getOpenFileName(this);
      if(path.isEmpty()) return;
      Row found;
      for(auto r:rows) if(r.name==QFileInfo(path).fileName()) {
        if(!found.id.isEmpty() || r.folder) {status->setText(trc("Target changed. Refresh before retrying."));return;}
        found=r;
      }
      if(!found.id.isEmpty() && !replaceExisting()) {status->setText(trc("Choose an unused name."));return;}
      if(!found.id.isEmpty() && !confirm(trc("Overwrite %1?").arg(found.name))) return;
      enqueue(path,[this,path,found]{put(path,found);});
    });
    download=button(ops,trc("Download"),[this]{
      auto row=selected();QString format;
      if(!row.formats.isEmpty()) {
        format=QInputDialog::getItem(this,provider,trc("Export format"),row.formats,0,false);
        if(format.isEmpty()) return;
      }
      auto path=QFileDialog::getSaveFileName(this,provider,validName(row.name)?row.name:QString());
      if(path.isEmpty()) return;
      if(QFileInfo::exists(path)) {status->setText(trc("Choose an unused local name."));return;}
      enqueue(row.name,[this,path,row,format]{get(row,path,format);});
    });
    remove=button(ops,trc("Delete"),[this]{
      auto r=selected();
      if(confirm(trc("Delete %1?").arg(r.name+" ("+r.id+")"))) enqueue(r.name,[this,r]{erase(r);});
    });
    auto *extra=bar();
    auto prompt=[this](Row r){
      auto name=QInputDialog::getText(this,provider,trc("Name"),QLineEdit::Normal,r.name);
      if(validName(name)) enqueue(name,[this,r,name]{edit(r,name);});
    };
    mkdir=button(extra,trc("New folder"),[prompt]{prompt({});});
    rename=button(extra,trc("Rename"),[this,prompt]{prompt(selected());});
    if(objectStore){mkdir->hide();rename->hide();}
    queue->setHeaderLabels({trc("Queue"),trc("Status")});queue->setRootIsDecorated(false);
    queue->setColumnWidth(0,270);layout->addWidget(queue,1);layout->addWidget(status);
    connect(view,&QTreeWidget::itemSelectionChanged,this,[this]{controls();});
    connect(view,&QTreeWidget::itemDoubleClicked,this,[this]{
      auto r=selected();if(!busy && r.folder){parents.append({folder,r.name});browse(r.id);}
    });
    connect(saved,&QComboBox::activated,this,[this](int i){
      binding=saved->itemData(i).toStringList();secret->clear();app->setText(binding.value(0));controls();
      project->setText(binding.value(1));bucket->setText(binding.value(2));root->setText(binding.value(3));
    });
    refresh();controls();
  }
};
}
