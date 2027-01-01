#pragma once
#include "i18n/notifications.h"
#include <QHash>
#include <functional>
#include <optional>

namespace notices {
struct Summary {
  int done = 0, failed = 0, skipped = 0, cancelled = 0, remaining = 0;

  bool send(bool foreground, bool successes, bool errors) const {
    if (foreground || remaining) return false;
    if (failed) return errors;
    return successes && done && !cancelled && !skipped;
  }
  QString title() const {
    return failed ? notices::text::attention() : notices::text::complete();
  }
  QString body() const {
    return notices::text::summary()
        .arg(done).arg(failed).arg(skipped).arg(cancelled);
  }
};

// Only terminal events enter the tally. Retries and pauses keep the original job ID.
class Batches {
  QHash<quint64, quint64> owners;
  QHash<quint64, Summary> batches;
public:
  void add(quint64 batch, quint64 id) {
    owners.insert(id, batch);
    ++batches[batch].remaining;
  }
  std::optional<Summary> finish(quint64 id, const QString & status) {
    if (!owners.contains(id)) return {};
    auto batch = owners.take(id);
    auto & result = batches[batch];
    if (status == "done") ++result.done;
    else if (status == "cancelled") ++result.cancelled;
    else if (status == "skipped") ++result.skipped;
    else ++result.failed;
    if (--result.remaining) return {};
    return batches.take(batch);
  }
};

#ifdef Q_OS_MACOS
enum class Permission { Unavailable, Undecided, Denied, Quiet, Allowed };
void install(std::function<void()> open,std::function<void(QString)> sync);
void postSync(QString id,QString title,QString body);
void postServer(QString title,QString body,std::function<void(bool)> done);
void permission(bool request, std::function<void(Permission)> reply);
void post(const Summary & result);
bool checkRequest();
bool checkSyncRequest(QString id,QString title,QString body);
#endif
}
