#pragma once
#include "cloudpanel.h"

namespace cloudPanel {
class Dropbox:public Panel {
  const QString rpc="https://api.dropboxapi.com/2/";
  const QString content="https://content.dropboxapi.com/2/files/";
  static constexpr int block=4*1024*1024;
  static QByteArray digest(const QByteArray &data) {
    QByteArray hashes;
    for(int pos=0;pos<data.size();pos+=block)
      hashes+=QCryptographicHash::hash(data.mid(pos,block),QCryptographicHash::Sha256);
    return QCryptographicHash::hash(hashes,QCryptographicHash::Sha256).toHex();
  }
  static QByteArray header(Object o) {
    // The content endpoints expect ASCII JSON, including surrogate pairs.
    QByteArray bytes;
    for(auto c:QString::fromUtf8(json(o))) {
      if(c.unicode()<127) bytes+=c.toLatin1();
      else bytes+="\\u"+QByteArray::number(c.unicode(),16).rightJustified(4,'0');
    }
    return bytes;
  }
  QString path(QString name) const {return folder+"/"+name;}
  void call(QString endpoint,Object body,Callback cb) {
    request(rpc+"files/"+endpoint,"POST",json(body),cb);
  }
  void chunk(QByteArray data,Object commit,QString session={},int offset=0) {
    bool single=data.size()<=block;
    bool first=!single && session.isEmpty();
    bool last=offset+block>=data.size();
    Object cursorInfo{{"session_id",session},{"offset",offset}};
    Object args=single?commit:first?Object{{"close",false}}:Object{{"cursor",cursorInfo}};
    if(last && !single) args["commit"]=commit;
    auto endpoint=single?"upload":first?"upload_session/start":last?"upload_session/finish":"upload_session/append_v2";
    send(content+endpoint,"POST",data.mid(offset,block),
      [this,data,commit,first,last,session,offset](QByteArray bytes,QNetworkReply*){
        auto o=QJsonDocument::fromJson(bytes).object();
        if(last) {
          if(str(o,"path_display")!=str(commit,"path") || str(o,"rev").isEmpty() ||
             str(o,"content_hash").toLatin1()!=digest(data)) return fail();
          return done();
        }
        auto id=first?str(o,"session_id"):session;
        if(id.isEmpty()) return fail();
        chunk(data,commit,id,offset+block);
      },"application/octet-stream",true,header(args));
  }
public:
  explicit Dropbox(QWidget *parent=nullptr):Panel(parent,"Dropbox",
    "account_info.read files.metadata.read files.content.read files.content.write",false,true) {
    form->setRowVisible(root,false);
    app->setPlaceholderText(trc("Dropbox App Folder key"));
  }
  bool dropbox() const override {return true;}
  bool validTarget() const override {return root->text().isEmpty();}
  QString initial() const override {return {};}
  void identify() override {
    request(rpc+"users/get_current_account","POST","null",[this](Object o){
      auto id=str(o,"account_id");
      auto label=str(o,"email")+" · "+trc("App scope")+" / ("+app->text()+")";
      connected(id,label);
    });
  }
  void list() override {
    bool next=!cursor.isEmpty();
    Object args=next?Object{{"cursor",cursor}}:Object{{"path",folder},{"recursive",false}};
    call(next?"list_folder/continue":"list_folder",args,[this](Object o){
      if(!o["entries"].isArray() || !o["has_more"].isBool()) return fail();
      for(auto value:o["entries"].toArray()) {
        auto f=value.toObject();auto kind=str(f,".tag");
        if(kind!="file" && kind!="folder") continue;
        auto id=str(f,"id"),name=str(f,"name");
        if(!id.startsWith("id:") || name.isEmpty() || name.contains('/') || name=="." || name==".." ||
           str(f,"path_display").compare(path(name),Qt::CaseInsensitive)) return fail();
        bool dir=kind=="folder";
        Row row{id,name,str(f,"rev"),dir?trc("Folder"):trc("File"),-1,{},dir};
        if(!dir) {
          row.size=f["size"].toInteger(-1);
          if(row.revision.isEmpty() || row.size<0) return fail();
          row.downloadable=f.value("is_downloadable").toBool(true);
        }
        if(dir) row.id=path(name);
        add(row);
      }
      auto next=str(o,"cursor");
      if(o["has_more"].toBool() && next.isEmpty()) return fail();
      listed(o["has_more"].toBool()?next:QString());
    });
  }
  void put(QString file,Row old) override {
    auto name=QFileInfo(file).fileName();
    QByteArray data;
    if(!validName(name) || !azure::readFile(file,data)) return fail();
    Object commit{{"path",path(name)},{"autorename",false},{"mode","add"},{"strict_conflict",true}};
    if(!old.id.isEmpty()) {
      if(old.name!=name || old.revision.isEmpty()) return fail(409);
      commit["mode"]=Object{{".tag","update"},{"update",old.revision}};
    }
    chunk(data,commit);
  }
  void get(Row row,QString file,QString) override {
    send(content+"download","POST",{},[this,row,file](QByteArray bytes,QNetworkReply *reply){
      auto meta=QJsonDocument::fromJson(reply->rawHeader("Dropbox-API-Result")).object();
      if(str(meta,"id")!=row.id || str(meta,"rev")!=row.revision || bytes.size()!=row.size ||
         str(meta,"content_hash").toLatin1()!=digest(bytes)) return fail();
      publish(file,bytes);
    },{},true,header({{"path",row.id}}));
  }
  void erase(Row row) override {
    call("delete_v2",{{"path",row.id},{"parent_rev",row.revision}},[this,row](Object o){
      if(str(o["metadata"].toObject(),"id")!=row.id) return fail();
      done();
    });
  }
  void edit(Row row,QString name) override {
    bool create=row.id.isEmpty();
    Object args{{"autorename",false}};
    if(create) args["path"]=path(name);
    else {args["from_path"]=row.id;args["to_path"]=path(name);}
    call(create?"create_folder_v2":"move_v2",args,[this,name,row](Object o){
      auto meta=o["metadata"].toObject();
      if(str(meta,"path_display")!=path(name) || (!row.id.isEmpty() && !row.folder && str(meta,"id")!=row.id))
        return fail();
      done();
    });
  }
};
}
