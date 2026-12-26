#pragma once
#include "buildinfo.h"
#include "releasecatalog.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QUrl>
#include <openssl/evp.h>
#include <unistd.h>
#include <fcntl.h>
#include <cstdio>

namespace updatePackage {
inline const QString origin="https://github.com/anli-xsigns/FreeSCP/releases";
inline QString filename() {
#ifdef Q_OS_MACOS
  return "FreeSCP-macos-"+QSysInfo::buildCpuArchitecture()+".zip";
#else
  return "FreeSCP-linux-"+QSysInfo::buildCpuArchitecture()+".AppImage";
#endif
}
struct Asset {
  QString version;
  QUrl url;
  qint64 size=0;
  QByteArray signature;
  releases::Entry row;
};
inline Asset select(const QJsonObject &release) {
  const auto tag=release["tag_name"].toString();
  const auto row=releases::parse(release);
  if (!releases::eligible(row,releases::channel())) return {};
  const auto expected=origin+"/download/"+tag+"/"+filename();
  for (const auto &entry:release["assets"].toArray()) {
    const auto o=entry.toObject();
    const auto sig=QByteArray::fromBase64(o["label"].toString().toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
    const auto n=o["size"].toInteger();
    if (o["name"]==filename() && o["browser_download_url"]==expected && sig.size()==64 &&
        n>0 && n<=512*1024*1024) return {row.version,QUrl(expected),n,sig,row};
  }
  return {};
}
inline bool verify(const Asset &asset,QString path,const QByteArray &key) {
  QFile file(path);
  if (key.size()!=32 || asset.signature.size()!=64 || !file.open(QIODevice::ReadOnly) ||
      file.size()!=asset.size) return false;
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!hash.addData(&file)) return false;
  const auto message=asset.url.toEncoded()+'\n'+hash.result().toHex()+'\n';
  auto bytes=[](const QByteArray &b){return reinterpret_cast<const unsigned char*>(b.constData());};
  auto *pub=EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519,nullptr,bytes(key),key.size());
  auto *ctx=EVP_MD_CTX_new();
  const bool ok=pub && ctx && EVP_DigestVerifyInit(ctx,nullptr,nullptr,nullptr,pub)==1 &&
    EVP_DigestVerify(ctx,bytes(asset.signature),asset.signature.size(),bytes(message),message.size())==1;
  EVP_MD_CTX_free(ctx);
  EVP_PKEY_free(pub);
  return ok;
}
inline QString target() {
#ifdef Q_OS_MACOS
  auto path=QDir::cleanPath(QCoreApplication::applicationDirPath()+"/../..");
  if (!path.endsWith("/FreeSCP.app")) return {};
#else
  auto path=qEnvironmentVariable("APPIMAGE");
  if (!path.endsWith(".AppImage") || !QFileInfo(path).isFile() ||
      !QCoreApplication::applicationFilePath().startsWith(qEnvironmentVariable("APPDIR")+"/usr/bin/")) return {};
#endif
  QFileInfo info(path);
  if (info.canonicalFilePath()!=path || info.ownerId()!=getuid() ||
      info.absolutePath()!=QDir::homePath()+"/Applications" || !QFileInfo(info.absolutePath()).isWritable())
    return {};
  return path;
}
inline bool swapPaths(QString a,QString b) {
#ifdef Q_OS_MACOS
  return renamex_np(QFile::encodeName(a),QFile::encodeName(b),RENAME_SWAP)==0;
#else
  return renameat2(AT_FDCWD,QFile::encodeName(a),AT_FDCWD,QFile::encodeName(b),RENAME_EXCHANGE)==0;
#endif
}
inline bool probe(QString path,QString version,qint64 build=0,int tier=0) {
#ifdef Q_OS_MACOS
  path+="/Contents/MacOS/winscp-qt";
#endif
  QProcess p;
  p.start(path,{"--version","--json"});
  if (!p.waitForFinished(15000) || p.exitStatus()!=QProcess::NormalExit || p.exitCode()!=0) return false;
  const auto data=QJsonDocument::fromJson(p.readAllStandardOutput()).object();
  return data["version"]==version && (!build ||
    (data["build"].toString().toLongLong()==build && data["channel"]==releases::channels.at(tier)));
}
inline bool prepare(QString file,QString candidate) {
#ifdef Q_OS_MACOS
  return QProcess::execute("/usr/bin/ditto",{"-x","-k",file,QFileInfo(candidate).absolutePath()})==0 &&
         !QFileInfo(candidate).isSymLink() &&
         QProcess::execute("/usr/bin/codesign",{"--verify","--strict","--deep",candidate})==0;
#else
  return QFile::copy(file,candidate) && QFile::setPermissions(candidate,
    QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
#endif
}
inline bool install(QString current,const Asset &asset,QString file,const QByteArray &key) {
  if (current.isEmpty() || !verify(asset,file,key)) return false;
  QLockFile lock(current+".update-lock");
  if (!lock.tryLock()) return false;
  const auto backup=current+".previous"+
    (current.endsWith(".app")?QString(".app"):QString(".AppImage"));
  if (QFileInfo::exists(backup)) return false;
  QTemporaryDir stage(QFileInfo(current).absolutePath()+"/.freescp-XXXXXX");
  if (!stage.isValid()) return false;
  const auto candidate=stage.filePath("FreeSCP.app");
  if (!prepare(file,candidate) || !probe(candidate,asset.version,asset.row.build,asset.row.tier)) return false;
  // Put the candidate at a known recovery path before the atomic exchange.
  if (!QDir().rename(candidate,backup)) return false;
  if (!swapPaths(current,backup)) {
    QDir().rename(backup,candidate);
    return false;
  }
  if (probe(current,asset.version,asset.row.build,asset.row.tier)) return true;
  if (swapPaths(current,backup)) QDir().rename(backup,candidate);
  return false;
}
}
