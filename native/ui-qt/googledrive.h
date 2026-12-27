#pragma once
#include "cloudpanel.h"

namespace cloudPanel {
class Drive:public Panel {
  const QString api="https://www.googleapis.com/drive/v3/files";
  const QString dir="application/vnd.google-apps.folder";
  const QString shortcut="application/vnd.google-apps.shortcut";
  const QString fields="id,name,version,size,mimeType,capabilities,exportLinks,md5Checksum,parents,trashed";
  QString query() const {return "'"+folder+"' in parents and trashed = false";}
  QString object(Row r) const {return api+"/"+escaped(r.id);}
  void check(Row r,QString permission,Action next) {
    request(object(r)+"?fields="+fields,"GET",{},[this,r,permission,next](Object o){
      if(str(o,"id")!=r.id || str(o,"version")!=r.revision || o["trashed"].toBool() ||
         !o["parents"].toArray().contains(parentId)) return fail(409);
      if(!o["capabilities"].toObject().value(permission).toBool()) return fail(403);
      next();
    });
  }
  QString parentId;
  void unused(QString name,Action next) {
    if(!writable) return fail(403);
    auto safe=name;safe.replace("'","\\'");
    request(api+"?fields=files(id),nextPageToken&q="+escaped(query()+" and name = '"+safe+"'"),"GET",{},
      [this,next](Object o){
        if(!o["files"].isArray() || !o["files"].toArray().isEmpty() || !str(o,"nextPageToken").isEmpty()
           || o["incompleteSearch"].toBool()) return fail(409);
        next();
      });
  }
  bool writable=false;
  void page() {
    auto url=api+"?fields=nextPageToken,incompleteSearch,files("+fields+")&q="+escaped(query());
    if(!cursor.isEmpty()) url+="&pageToken="+escaped(cursor);
    request(url,"GET",{},[this](Object o){
      if(!o["files"].isArray() || o["incompleteSearch"].toBool()) return fail();
      for(auto v:o["files"].toArray()) {
        auto f=v.toObject();auto mime=str(f,"mimeType");
        Row r{str(f,"id"),str(f,"name"),str(f,"version"),mime};
        if(!validId(r.id) || r.name.isEmpty() || r.revision.isEmpty() || mime.isEmpty()
           || !f["parents"].toArray().contains(parentId) || f["trashed"].toBool()) return fail();
        r.folder=mime==dir;
        r.downloadable=f["capabilities"].toObject().value("canDownload").toBool();
        if(mime==shortcut) {r.type=trc("Shortcut");r.downloadable=false;}
        else if(r.folder) r.type=trc("Folder");
        else if(mime.startsWith("application/vnd.google-apps.")) {
          r.formats=f["exportLinks"].toObject().keys();
          if(!r.downloadable || r.formats.empty()) {r.type=trc("No export available");r.downloadable=false;}
          else r.type=trc("Export");
        } else {
          bool ok=false;r.size=str(f,"size").toLongLong(&ok);
          if(!ok || r.size<0) r.downloadable=false;
        }
        add(r);
      }
      listed(str(o,"nextPageToken"));
    });
  }
public:
  explicit Drive(QWidget *parent=nullptr):Panel(parent,"Google Drive",
    "openid email https://www.googleapis.com/auth/drive") {
    root->setPlaceholderText(trc("My Drive"));
  }
  bool replaceExisting() const override {return false;}
  bool validTarget() const override {return root->text().isEmpty() || validId(root->text());}
  QString initial() const override {return root->text().isEmpty()?QString("root"):root->text();}
  void list() override {
    if(!cursor.isEmpty()) return page();
    writable=false;parentId.clear();
    request(api+"/"+folder+"?fields="+fields,"GET",{},[this](Object o){
      auto caps=o["capabilities"].toObject();
      parentId=str(o,"id");
      if(!validId(parentId) || (folder!="root" && folder!=parentId) || str(o,"mimeType")!=dir ||
        o["trashed"].toBool() || !caps["canListChildren"].toBool()) return fail(403);
      writable=caps["canAddChildren"].toBool();page();
    });
  }
  void get(Row r,QString path,QString format) override {
    if(!r.downloadable || r.folder || (r.formats.empty()?!format.isEmpty():!r.formats.contains(format))) return fail();
    check(r,"canDownload",[this,r,path,format]{
      auto url=object(r)+(format.isEmpty()?QString("?alt=media"):"/export?mimeType="+escaped(format));
      send(url,"GET",{},[this,r,path,format](QByteArray data,QNetworkReply*){
        if(format.isEmpty()?data.size()!=r.size:data.isEmpty()) return fail();
        check(r,"canDownload",[this,path,data]{publish(path,data);});
      });
    });
  }
  void edit(Row r,QString name) override {
    auto change=[this,r,name]{
      bool create=r.id.isEmpty();
      Object meta{{"name",name}};
      if(create) {meta["parents"]=QJsonArray{parentId};meta["mimeType"]=dir;}
      request((create?api:object(r))+"?fields="+fields,create?"POST":"PATCH",json(meta),
        [this,r,name](Object o){
          if(!validId(str(o,"id")) || (!r.id.isEmpty() && str(o,"id")!=r.id) ||
             str(o,"name")!=name || !o["parents"].toArray().contains(parentId)) return fail();
          done();
        });
    };
    unused(name,[this,r,change]{if(r.id.isEmpty()) change();else check(r,"canRename",change);});
  }
  void erase(Row r) override {
    check(r,"canTrash",[this,r]{
      request(object(r)+"?fields=id,trashed","PATCH",json({{"trashed",true}}),[this,r](Object o){
        if(str(o,"id")!=r.id || !o["trashed"].toBool()) return fail();
        done();
      });
    });
  }
  void put(QString path,Row existing) override {
    auto name=QFileInfo(path).fileName();
    if(!existing.id.isEmpty() || !validName(name)) return fail(409);
    unused(name,[this,path,name]{
      QByteArray data;
      if(!azure::readFile(path,data)) return fail();
      auto boundary=randomString();
      auto meta=json({{"name",name},{"parents",QJsonArray{parentId}}});
      auto body="--"+boundary+"\r\nContent-Type: application/json; charset=UTF-8\r\n\r\n"+meta+
        "\r\n--"+boundary+"\r\nContent-Type: application/octet-stream\r\n\r\n"+data+"\r\n--"+boundary+"--\r\n";
      auto digest=QCryptographicHash::hash(data,QCryptographicHash::Md5).toHex();
      request("https://www.googleapis.com/upload/drive/v3/files?uploadType=multipart&fields="+fields,
        "POST",body,[this,name,digest](Object o){
          if(!validId(str(o,"id")) || str(o,"name")!=name || str(o,"md5Checksum").toLatin1()!=digest ||
             !o["parents"].toArray().contains(parentId)) return fail();
          done();
        },"multipart/related; boundary="+boundary);
    });
  }
};
}
