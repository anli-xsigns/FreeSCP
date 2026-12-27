#pragma once
#include "checksums.h"
#include "transferjob.h"

namespace transfer {
// A queue proof belongs to two concrete sessions, including both ends of
// a relay. Never treat the private staging copy as the original file.
inline bool verifyCopy(QWidget *parent,const Job &job) {
  if (job.folder || job.cancelled->load() || !job.appendExpected.isEmpty()) return false;
  const auto prior=engine::activeSessionId();
  auto select=[](int id){
    if (!id) return true;
    const int index=engine::sessionIndex(id);
    if (index<0 || !engine::connectedSession(index)) return false;
    engine::switchSession(index);
    return engine::activeSessionId()==id;
  };
  const auto restore=qScopeGuard([&]{select(prior);});
  const auto source=job.relay.to?job.relay.source:job.source;
  const auto destination=job.relay.to?job.relay.destination:job.destination;
  const auto from=job.relay.to?job.relay.from:job.download?job.session:0;
  const auto to=job.relay.to?job.relay.to:job.upload?job.session:0;
  if ((job.download && !from) || (job.upload && !to) || (job.relay.to && !from)) return false;
  if (!select(to?to:from)) return false;
  const auto conversion=(to||from)?engine::verificationConversion(job.settings,
       source.toStdString(),bool(to),job.size):0;
  if (conversion<0) return false;
  auto digest=[&](int id,QString path,int transform,checksums::File &proof) {
    if (!select(id) || job.cancelled->load()) return false;
    QList<checksums::File> files{{path,bool(id),{},false,{},transform}};
    if (checksums::verify(parent,files,true)!=checksums::Result::Complete) return false;
    proof=files.first();
    return !proof.digest.isEmpty() && (!id || engine::activeSessionId()==id);
  };
  checksums::File a,b;
  return digest(from,source,conversion,a) && digest(to,destination,0,b) &&
         a.digest==b.digest && select(from) && a.current() && select(to) && b.current() &&
         !job.cancelled->load();
}
}
