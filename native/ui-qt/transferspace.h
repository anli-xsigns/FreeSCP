#pragma once
#include "transferjob.h"
#include "translations.h"
#include <QStorageInfo>
#include <QMessageBox>
#include <future>
#include <limits>

namespace transferSpace {
struct Need {
  qint64 bytes=0,temporary=0;
  bool complete=true;
  void add(qint64 size,qint64 resumed=0,qint64 appended=0,bool upload=false,bool ftp=false) {
    if (size<0 || resumed<0 || resumed>size || appended<0) {complete=false;return;}
    auto increase=[&](qint64 n) {
      if (n>std::numeric_limits<qint64>::max()-bytes) {complete=false;bytes=std::numeric_limits<qint64>::max();}
      else bytes+=n;
    };
    increase(size-resumed);
    increase(appended);
    if (upload && appended && size<=std::numeric_limits<qint64>::max()-appended)
      temporary=qMax(temporary,size+appended);
    if (ftp && resumed) {
      temporary=qMax(temporary,size);
      if (upload && size<=std::numeric_limits<qint64>::max()-resumed)
        temporary=qMax(temporary,size+resumed);
    }
  }
};
struct Result {
  qint64 bytes,available;
  bool complete;
  QString path;
  bool shortfall() const {return available>=0 && bytes>available;}
  QString text() const {
    const auto unknown=FscText::tr("Unchecked");
    auto msg=FscText::tr("%1 · Required: %2 B · Available: %3").arg(path).arg(bytes)
      .arg(available<0?unknown:QString::number(available)+" B");
    if (!complete) msg+=" · "+FscText::tr("Incomplete sizes — unchecked");
    if (shortfall()) msg+=" · "+FscText::tr("Missing: %1 B").arg(bytes-available);
    return msg;
  }
};
inline qint64 available(engine::SpaceInfo value) {
  if (value.unusedForUser<0) return -1;
  return value.total>0 && value.unused>=0 ?
    qMin<qint64>(value.unused,value.unusedForUser) : value.unusedForUser;
}
inline qint64 probe(engine::SpaceProbe query,int timeout=1800) {
  if (!query) return -1;
  // Only the private noninteractive probe may outlive this deadline.
  std::packaged_task<qint64()> task([query]() -> qint64 {
    engine::SpaceInfo value;
    return query(value)?available(value):-1;
  });
  auto result=task.get_future();
  std::thread(std::move(task)).detach();
  return result.wait_for(std::chrono::milliseconds(timeout))==std::future_status::ready?result.get():-1;
}
inline Result check(Need need,QString path,int session) {
  if (session) return {need.bytes,probe(engine::spaceProbe(session,path.toStdString())),need.complete,path};
  QStorageInfo volume(path);
  if (need.temporary && volume.device()==QStorageInfo(QDir::tempPath()).device()) need.add(need.temporary);
  return {need.bytes,volume.isValid() && volume.isReady()?volume.bytesAvailable():-1,need.complete,path};
}
inline bool fits(QWidget *parent,Need need,QString dir,int session) {
  const auto test=[&](Need budget,QString path,int id){
    for (;;) {
      auto result=check(budget,path,id);
      if (!result.shortfall()) return true;
      QMessageBox box(QMessageBox::Warning,FscText::tr("Insufficient space"),result.text(),
                      QMessageBox::Retry|QMessageBox::Cancel,parent);
      box.setTextFormat(Qt::PlainText);
      if (box.exec()!=QMessageBox::Retry) return false;
    }
  };
  if (!test(need,dir,session)) return false;
  return !need.temporary || test({need.temporary},QDir::tempPath(),0);
}
}
