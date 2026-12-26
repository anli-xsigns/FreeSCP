#pragma once
#include "transfermetadata.h"
#include <QCryptographicHash>
#include <QDataStream>
#include <QDir>

// A bounded, content-verified SFTP tree. Keep only the digest and total locally.
// Children precede parents so cleanup never needs a recursive delete.
struct TrashProof {
  struct Entry { QString path; bool folder; };
  QList<Entry> entries;
  qint64 bytes=0;
  QByteArray digest;
  static TrashProof capture(int session,const QString &path,const QStringList &receipt) {
    TrashProof proof;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QByteArray header;
    QDataStream stream(&header,QIODevice::WriteOnly);
    stream.setVersion(QDataStream::Qt_6_0);
    stream<<path<<receipt;
    hash.addData(header);
    int budget=256;
    std::function<bool(QString,int)> visit=[&](QString item,int depth) {
      if (session!=engine::activeSessionId() || --budget<0 || depth>32) return false;
      std::string error;
      engine::DirEntry detail;
      const auto meta=transfer::inspectPath(item,true,error,nullptr,&detail);
      if (!error.empty() || !meta.exists || meta.link || meta.partial || !meta.precise) return false;
      QByteArray record;
      QDataStream out(&record,QIODevice::WriteOnly);
      out.setVersion(QDataStream::Qt_6_0);
      out<<item<<meta.folder<<meta.size<<meta.wall;
      out<<QString::fromStdString(detail.rights)<<QString::fromStdString(detail.owner);
      hash.addData(record);
      if (meta.folder) {
        QStringList children;
        for (const auto &entry:engine::listRemoteDir(item.toStdString(),&error,true)) {
          if (entry.isParent) continue;
          const auto name=QString::fromStdString(entry.name);
          if (entry.isLink || name.isEmpty() || name=="." || name==".." || name.contains('/') ||
              name.contains(QChar::Null) || name.toStdString()!=entry.name || children.size()>=budget ||
              children.contains(name)) return false;
          children<<name;
        }
        if (!error.empty()) return false;
        children.sort();
        for (const auto &name:children) if (!visit(QDir(item).filePath(name),depth+1)) return false;
      } else {
        if (meta.size<0 || meta.size>16*1024*1024-proof.bytes) return false;
        proof.bytes+=meta.size;
        if (meta.size && !engine::readSftpPrefix(item.toStdString(),meta.size,[&](const char *data,size_t count){
          hash.addData(QByteArray::fromRawData(data,qsizetype(count)));
        })) return false;
      }
      if (session!=engine::activeSessionId() || !transfer::inspectPath(item,true,error).sameAs(meta) ||
          !error.empty()) return false;
      proof.entries.append({item,meta.folder});
      return true;
    };
    if (!visit(path,0)) return {};
    proof.digest=hash.result();
    return proof;
  }
};
