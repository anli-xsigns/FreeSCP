#pragma once
#include "enginebridge.h"
#include "deletionreview.h"
#include <QXmlStreamReader>
#include <QUrl>

namespace s3Prefix {
using Result=engine::S3Result;
using Action=engine::S3Action;
inline bool safe(QString name) {
  if (name.endsWith('/')) name.chop(1);
  for (const auto &part:name.split('/'))
    if (part.isEmpty() || part=="." || part==".." || part.contains('\\') ||
        std::any_of(part.cbegin(),part.cend(),[](QChar c){return c.category()==QChar::Other_Control;})) return false;
  return !name.contains(QChar::ReplacementCharacter);
}
inline bool matches(const Result &a,const Result &b,bool original=true) {
  return !a.missing && !b.missing && !a.etag.empty() && a.etag==b.etag && a.size==b.size &&
         a.type==b.type && a.metadata==b.metadata && (!original || (a.modified==b.modified && a.version==b.version));
}
struct Entry {
  QString from,to;
  Result source,destination;
  bool conflict=false,copied=false,verified=false,removed=false;
};
struct Plan {
  int session=engine::activeSessionId();
  QString bucket,prefix,target,error;
  QList<Entry> rows;
  qint64 bytes=0;
  int conflicts=0;
  bool move=false;
  std::function<bool()> cancelled=[] {return false;};
  std::function<void(QString,QString,QString,bool)> record=[](auto,auto,auto,auto){};
  QString path(QString key) const {return "/"+bucket+"/"+key;}
  bool request(Action action,QString key,Result &out,QString argument={}) {
    if (cancelled() || session!=engine::activeSessionId()) return false;
    std::string why;
    if (engine::s3Request(session,action,bucket.toStdString(),key.toStdString(),argument.toStdString(),out,why)) return true;
    error=QString::fromStdString(why);
    return false;
  }
  bool inventory(QStringList &keys) {
    QString marker;
    QSet<QString> seen;
    for (;;) {
      QString query="max-keys=200&prefix="+QString::fromLatin1(QUrl::toPercentEncoding(prefix));
      if (!marker.isEmpty()) query+="&marker="+QString::fromLatin1(QUrl::toPercentEncoding(marker));
      Result list;
      if (!request(Action::List,prefix,list,query)) return false;
      QXmlStreamReader xml(QByteArray::fromStdString(list.xml));
      if (!xml.readNextStartElement() || xml.name()!=QStringLiteral("ListBucketResult")) return false;
      QString more,last;
      while (xml.readNextStartElement()) {
        if (xml.name()==QStringLiteral("IsTruncated")) more=xml.readElementText();
        else if (xml.name()==QStringLiteral("Contents")) {
          QString key;
          while (xml.readNextStartElement()) {
            if (xml.name()==QStringLiteral("Key")) key=xml.readElementText();
            else xml.skipCurrentElement();
          }
          if (!key.startsWith(prefix) || !safe(key) || seen.contains(key)) return false;
          seen.insert(key);
          keys.append(key);
          last=key;
        } else if (xml.name()==QStringLiteral("CommonPrefixes")) return false;
        else xml.skipCurrentElement();
      }
      while (!xml.atEnd()) xml.readNext();
      if (xml.hasError()) return false;
      if (more=="false") return true;
      if (more!="true" || last.isEmpty()) return false;
      marker=last;
    }
  }
  bool prepare(QString from,QString to,bool moving) {
    move=moving;
    if (!from.startsWith('/') || !to.startsWith('/') || !safe(from.mid(1)) || !safe(to.mid(1))) return false;
    bucket=from.section('/',1,1);
    if (bucket!=to.section('/',1,1)) return false;
    prefix=from.section('/',2);
    target=to.section('/',2);
    if (prefix.isEmpty() || target.isEmpty()) return false;
    if (!prefix.endsWith('/')) prefix+='/';
    if (!target.endsWith('/')) target+='/';
    if (prefix.startsWith(target) || target.startsWith(prefix)) return false;
    QStringList keys;
    if (!inventory(keys) || keys.isEmpty()) return false;
    for (const auto &key:keys) {
      Entry row;
      row.from=key;
      row.to=target+key.mid(prefix.size());
      Result dest;
      if (!request(Action::Stat,key,row.source) || row.source.missing || row.source.etag.empty() ||
          row.source.size>5ULL*1024*1024*1024 || !request(Action::Stat,row.to,dest)) return false;
      row.conflict=!dest.missing;
      conflicts+=row.conflict;
      bytes+=row.source.size;
      rows.append(row);
    }
    return true;
  }
  bool unchanged(const Entry &e) {
    Result actual;
    const bool ok=request(Action::Stat,e.from,actual) && matches(e.source,actual);
    if (!ok) record(FscText::tr("Verify"),path(e.from),path(e.to),false);
    return ok;
  }
  bool check(Entry &e) {
    Result actual;
    const bool ok=request(Action::Stat,e.to,actual) && matches(e.source,actual,false) &&
                  (!e.verified || matches(e.destination,actual));
    record(FscText::tr("Verify"),path(e.from),path(e.to),ok);
    if (!ok) return false;
    e.destination=actual;
    e.verified=true;
    return true;
  }
  bool execute() {
    if (conflicts || rows.isEmpty()) return false;
    error.clear();
    for (auto &e:rows) {
      if (e.removed) continue;
      if (!e.copied) {
        Result before,copy;
        bool ok=unchanged(e) && request(Action::Stat,e.to,before) && before.missing &&
                request(Action::Copy,e.from,copy,e.to);
        if (ok) {
          QXmlStreamReader xml(QByteArray::fromStdString(copy.xml));
          ok=xml.readNextStartElement() && xml.name()==QStringLiteral("CopyObjectResult");
          while (!xml.atEnd()) xml.readNext();
          ok=ok && !xml.hasError();
        }
        record(FscText::tr("Copy"),path(e.from),path(e.to),ok);
        if (!ok) return false;
        e.copied=true;
      }
      if (!check(e)) return false;
    }
    if (!move) return true;
    // No source mutation until every copy, the complete membership and all originals match.
    QStringList current,expected;
    for (const auto &e:rows) if (!e.removed) expected.append(e.from);
    if (!inventory(current) || current!=expected) {
      record(FscText::tr("Verify"),path(prefix),path(target),false);
      return false;
    }
    for (const auto &e:rows) {
      if (e.removed) continue;
      std::string why;
      if (!writeGuard::allow(true,QDir::cleanPath(path(e.from)).toStdString(),&why)) {
        error=QString::fromStdString(why);
        record(FscText::tr("Delete"),path(e.from),path(e.to),false);
        return false;
      }
    }
    for (auto &e:rows) if (!e.removed && (!unchanged(e) || !check(e))) return false;
    for (auto &e:rows) {
      if (e.removed) continue;
      Result ignored;
      const bool ok=unchanged(e) && check(e) &&
        request(Action::Remove,e.from,ignored,QString::fromStdString(e.source.etag));
      record(FscText::tr("Delete"),path(e.from),path(e.to),ok);
      if (!ok) return false;
      e.removed=true;
    }
    return true;
  }
};
}
