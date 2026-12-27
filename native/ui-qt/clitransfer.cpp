#include "writeguard.h"
#include "commandline.h"
#include "automation.h"
#include <QScopeGuard>
#include "logindialog.h"
#include "transfermetadata.h"
#include <QTemporaryDir>
#include <filesystem>
#include <csignal>
#include <unistd.h>

namespace commandLine {
namespace {
volatile std::sig_atomic_t interrupted=0;
void interrupt(int) { interrupted=1; }

struct Entry {
  QString from,to;
  transfer::Metadata source,target;
};

struct Plan {
  bool upload,overwrite;
  QList<Entry> entries;
  qint64 bytes=0;
  std::string error;

  Exit scan(const QString &from,const QString &to,bool newParent=false,int depth=0)
  {
    if (interrupted || automation::cancelled()) return Cancelled;
    if (depth>128 || entries.size()>=100000) return Failed;
    auto source=transfer::inspectPath(from,!upload,error);
    if (!error.empty() || !source.exists || source.link ||
        (upload && !source.folder && !QFileInfo(from).isFile())) return Failed;
    transfer::Metadata target;
    if (!newParent) target=transfer::inspectPath(to,upload,error);
    if (!error.empty()) return Failed;
    if (upload && !source.folder && !engine::editorSftp()) {
      const auto name=QFileInfo(to).fileName();
      if (name.contains('*') || name.contains('?') || name.trimmed()!=name || name.endsWith('.')) return Failed;
    }
    if (target.exists && (!overwrite || target.link || target.folder!=source.folder ||
        (!upload && !target.folder && !QFileInfo(to).isFile()))) return Conflict;
    entries.append(Entry{from,to,source,target});
    if (!source.folder) return Ok;
    QStringList children;
    if (upload) {
      namespace fs=std::filesystem;
      std::error_code ec;
      fs::directory_iterator it(from.toStdString(),ec);
      for (;!ec && it!=fs::directory_iterator();it.increment(ec)) {
        const auto raw=it->path().filename().string();
        const auto name=QString::fromStdString(raw);
        if (name.toStdString()!=raw) return Failed;
        children.append(name);
      }
      if (ec) return Failed;
    } else {
      for (const auto &row:engine::listRemoteDir(from.toStdString(),&error,true)) {
        if (row.isParent || row.name==".") continue;
        const auto name=QString::fromStdString(row.name);
        if (name.toStdString()!=row.name || row.isLink) return Failed;
        children.append(name);
      }
      if (!error.empty()) return Failed;
    }
    children.sort();
    QSet<QString> seen;
    for (const auto &child:children) {
      if (child.isEmpty() || child=="." || child==".." || child.contains('/') || child.contains(QChar::Null)
          || child.contains('\\') || seen.contains(child)) return Failed;
      seen.insert(child);
      const auto status=scan(from+"/"+child,to+"/"+child,!target.exists,depth+1);
      if (status!=Ok) return status;
    }
    return Ok;
  }

  bool copy(const Entry &entry)
  {
    if (!writeGuard::allow(upload,entry.to.toStdString())) return false;
    const QFileInfo target(entry.to);
    const auto folder=target.path().toStdString();
    if (entry.source.folder) {
      if (entry.target.exists) return true;
      if (!upload) return QDir().mkdir(entry.to);
      engine::listRemoteDir(folder,&error);
      return error.empty() && engine::remoteMakeDir(target.fileName().toStdString(),&error);
    }
    engine::TransferSettings settings;
    settings.resume=2;
    const auto from=entry.from.toStdString(),to=entry.to.toStdString();
    const auto stage="fsc-"+QUuid::createUuid().toString(QUuid::WithoutBraces);
    settings.targetName=stage.toStdString();
    if (!upload) {
      QTemporaryDir temp(target.path()+"/.freescp-XXXXXX");
      if (!temp.isValid() || !engine::downloadFromRemote(from,temp.path().toStdString(),&error,false,&settings))
        return false;
      const auto file=temp.filePath(stage);
      const QFileInfo info(file);
      if (interrupted || !info.isFile() || info.isSymLink() || info.size()!=entry.source.size) return false;
      const auto local=file.toStdString();
      return entry.target.exists ? ::rename(local.c_str(),to.c_str())==0 : ::link(local.c_str(),to.c_str())==0;
    }
    if (!engine::editorSftp()) {
      // Other protocols lack the exclusive SFTP rename. Never allow a
      // non-atomic direct upload without an explicit replacement policy.
      if (!overwrite) return false;
      settings.targetName=target.fileName().toStdString();
      if (!engine::uploadToRemote(from,folder,&error,false,&settings)) return false;
      const auto actual=transfer::inspectPath(entry.to,true,error);
      return error.empty() && actual.exists && !actual.link && actual.size==entry.source.size;
    }
    const auto staged=QDir(target.path()).filePath(stage);
    if (transfer::inspectPath(staged,true,error).exists || !error.empty()) return false;
    const auto remote=staged.toStdString();
    if (engine::uploadToRemote(from,folder,&error,false,&settings) && !interrupted) {
      const auto actual=transfer::inspectPath(staged,true,error);
      if (error.empty() && actual.exists && !actual.link && actual.size==entry.source.size &&
          engine::publishEditorFile(remote,to,entry.target.exists,error)) return true;
    }
    std::string ignored;
    engine::remoteDelete(remote,&ignored,true);
    return false;
  }

  Exit execute(const QString &from,const QString &to)
  {
    if (upload && !engine::editorSftp() && !overwrite) return Conflict;
    const auto checked=scan(from,to);
    if (checked!=Ok) return checked;
    for (const auto &entry:entries) {
      if (interrupted || automation::cancelled()) return Cancelled;
      auto current=transfer::inspectPath(entry.to,upload,error);
      if (!error.empty()) return Failed;
      if (current.exists!=entry.target.exists || (current.exists && !current.sameAs(entry.target))) return Conflict;
      const auto source=transfer::inspectPath(entry.from,!upload,error);
      if (!error.empty() || !source.sameAs(entry.source) || !copy(entry) || !engine::remoteConnected())
        return interrupted ? Cancelled : Failed;
      if (!entry.source.folder) bytes+=entry.source.size;
    }
    return interrupted ? Cancelled : Ok;
  }
};
}

Result transferFiles(const QStringList &args)
{
  const bool upload=args.first()=="--upload";
  auto options=args.mid(4);
  const bool execute=options.removeOne("--execute");
  const bool overwrite=options.removeOne("--overwrite");
  if (args.size()<4 || !options.isEmpty() || args[1].startsWith('-')) return {Usage,"usage",{}};
  const auto local=args[upload?2:3],remote=args[upload?3:2];
  if (!remote.startsWith('/') || remote=="/" || QDir::cleanPath(remote)!=remote ||
      remote.contains('\\') || local.isEmpty() || local.endsWith('/') ||
      local.split('/').contains("..") || QFileInfo(local).fileName()=="." || QFileInfo(local).fileName()=="..") return {Usage,"usage",{}};
  auto profile=lookup(args[1]);
  if (execute && profile.code==Locked) {
    automation::Run locked("cli",upload?"upload":"download",QString(),QString());
    locked.finish("locked");
  }
  if (profile.code!=Ok) return {profile.code,profile.status,{}};
  const auto absolute=QFileInfo(local).absoluteFilePath();
  const auto from=upload?absolute:remote,to=upload?remote:absolute;
  QJsonObject info{{"profile",profile.name},{"direction",upload?"upload":"download"},
                   {"source",from},{"target",to},{"conflict",overwrite?"overwrite":"fail"},{"bytes",0}};
  if (!execute) return {Ok,"preview",info};
  automation::Run activity("cli",upload?"upload":"download",profile.name,profile.name);
  activity.data["site"]=QSettings().value("sites/"+profile.name+"/siteId").toString();
  activity.data["from"]=automation::safe(from);
  activity.data["to"]=automation::safe(to);
  activity.data["overwrite"]=overwrite;
  engine::ConnectOptions site;
  if (!loadUnattendedSite(profile.name,site)) {activity.finish("locked"); return {Locked,"locked",info};}
  site.remoteDir.clear();
  site.localDir.clear();
  site.forwardAgent=false;
  if (site.proxyMethod==5 && !site.proxyProgramApproved) {activity.finish("locked"); return {Locked,"locked",info};}
  std::signal(SIGINT,interrupt);
  std::signal(SIGTERM,interrupt);
  engine::setEndurance({0,0,1000});
  engine::setQueueWorker(true);
  bool untrusted=false;
  engine::setQueryCallback([&](const engine::ServerQuery &q) {
    untrusted|=q.identity;
    return q.cancelIndex;
  });
  engine::setPromptCallback([](const auto &,auto &) { return false; });
  engine::setProgressSink([](const auto &) { return interrupted!=0 || automation::cancelled(); });
  Plan plan{upload,overwrite,{},0,{}};
  auto code=Connection;
  try {
    if (engine::connect(site).ok) code=plan.execute(from,to);
  } catch (...) { code=Failed; }
  if (!engine::shutdown(3000)) code=Failed;
  engine::setQueueWorker(false);
  engine::setQueryCallback({});
  engine::setProgressSink({});
  engine::setPromptCallback({});
  info.insert("bytes",plan.bytes);
  activity.data["bytes"]=plan.bytes;
  if (automation::cancelled()) code=Cancelled;
  activity.finish(interrupted || code==Cancelled?"cancelled":code==Ok?"completed":
                  code==Conflict?"conflict":plan.bytes?"partial":"failed");
  if (interrupted || code==Cancelled) return {Cancelled,"cancelled",info};
  if (untrusted) return {Connection,"untrusted",info};
  if (code==Conflict) return {Conflict,"conflict",info};
  if (code==Connection) return {Connection,"connection",info};
  if (code!=Ok) return {Failed,"failed",info};
  return {Ok,"completed",info};
}
}
