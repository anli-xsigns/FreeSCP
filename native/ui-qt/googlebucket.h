#pragma once
#include "cloudpanel.h"

namespace cloudPanel {
class Bucket:public Panel {
public:
  explicit Bucket(QWidget *parent=nullptr):Panel(parent,"Google Cloud Storage",
    "openid email https://www.googleapis.com/auth/devstorage.read_write",true) {}
  bool validTarget() const override {
    auto b=bucket->text(),p=root->text();
    return QRegularExpression("\\A[a-z0-9][a-z0-9._-]{1,220}[a-z0-9]\\z").match(b).hasMatch()
      && (p.isEmpty() || (p.endsWith('/') && azure::safeKey(p)));
  }
  QString initial() const override {return root->text();}
  QString api(bool upload=false) const {
    return "https://storage.googleapis.com/"+QString(upload?"upload/":"")+"storage/v1/b/"+bucket->text()+"/o";
  }
  QString target(Row row) const {
    return api()+"/"+escaped(row.id)+"?ifGenerationMatch="+row.revision;
  }
  void list() override {
    auto url=api()+"?delimiter=%2F&prefix="+escaped(folder)+"&maxResults=500";
    if(!cursor.isEmpty()) url+="&pageToken="+escaped(cursor);
    request(url,"GET",{},[this](Object o){
      if(str(o,"kind")!="storage#objects") return fail();
      for(auto v:o["prefixes"].toArray()) {
        auto id=v.toString(),name=id.mid(folder.size());
        if(!id.startsWith(folder) || !azure::safeKey(id) || name.count('/')!=1 || !name.endsWith('/')) return fail();
        add({id,name,{},trc("Folder"),-1,{},true});
      }
      for(auto v:o["items"].toArray()) {
        auto item=v.toObject();
        auto id=str(item,"name"),name=id.mid(folder.size()),rev=str(item,"generation");
        bool ok=false;auto size=str(item,"size").toLongLong(&ok);
        if(!id.startsWith(folder) || str(item,"bucket")!=bucket->text() ||
           !ok || size<0 || !rev.toULongLong() || QString::number(rev.toULongLong())!=rev) return fail();
        if(id==folder) continue;
        if(!azure::safeKey(id) || name.contains('/')) return fail();
        add({id,name,rev,trc("File"),size});
      }
      listed(str(o,"nextPageToken"));
    });
  }
  void get(Row r,QString path,QString) override {
    send(target(r)+"&alt=media","GET",{},[this,r,path](QByteArray data,QNetworkReply *reply){
      if(data.size()!=r.size || reply->rawHeader("x-goog-generation")!=r.revision.toLatin1()) return fail();
      publish(path,data);
    });
  }
  void put(QString path,Row old) override {
    QByteArray data;
    auto id=folder+QFileInfo(path).fileName();
    if(!azure::safeKey(id) || (!old.id.isEmpty() && old.id!=id) || !azure::readFile(path,data)) return fail();
    auto url=api(true)+"?uploadType=media&name="+escaped(id)+"&ifGenerationMatch="+
      (old.id.isEmpty()?QString("0"):old.revision);
    auto md5=QCryptographicHash::hash(data,QCryptographicHash::Md5).toBase64();
    request(url,"POST",data,[this,id,md5,count=data.size()](Object o){
      if(str(o,"bucket")!=bucket->text() || str(o,"name")!=id || !str(o,"generation").toULongLong()
        || str(o,"size")!=QString::number(count) || str(o,"md5Hash").toLatin1()!=md5) return fail();
      done();
    },"application/octet-stream");
  }
  void erase(Row r) override {
    send(target(r),"DELETE",{},[this](QByteArray,QNetworkReply *reply){
      if(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=204) return fail();
      done();
    });
  }
};
}
