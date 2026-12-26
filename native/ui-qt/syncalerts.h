#pragma once
#include "synclog.h"
#include "transfernotifications.h"
#include <QApplication>
#include <QCheckBox>
#include <QDialogButtonBox>
#ifdef Q_OS_LINUX
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#endif

namespace syncAlerts {
struct Alert {
  QString key,title,body;
  bool enabled() const {return !key.isEmpty() && QSettings().value("syncAlerts/"+key,false).toBool();}
};
inline Alert summarize(QJsonObject run) {
  int done=0,errors=0,pending=0,skipped=0;
  for (auto entry:run["rows"].toArray()) {
    switch (entry.toArray().at(2).toInt()) {
      case syncLog::Done: ++done;break;
      case syncLog::Conflict: ++pending;break;
      case syncLog::Skipped: case syncLog::Excluded: ++skipped;break;
      case syncLog::Cancelled: return {};
      default: ++errors;
    }
  }
  const int code=run["result"].toInt();
  if (run.isEmpty() || code==syncLog::Cancelled) return {};
  if (!errors && code>=syncLog::Failed && code!=syncLog::Excluded) ++errors;
  auto body=FscText::tr("Completed: %1 · Errors: %2 · Decisions: %3 · Skipped: %4")
      .arg(done).arg(errors).arg(pending).arg(skipped);
  if (pending) return {"decision",FscText::tr("Synchronization needs a decision"),body};
  if (errors) return {"error",FscText::tr("Synchronization failed"),body};
  if (!done && QSettings().value("syncAlerts/quiet",true).toBool()) return {};
  return {"success",FscText::tr("Synchronization completed"),body};
}

inline void configure(QWidget *parent) {
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Synchronization notifications"));
  QVBoxLayout box(&d);
  QSettings s;
  QCheckBox success(FscText::tr("Successful runs")),failure(FscText::tr("Final errors")),
    decision(FscText::tr("Pending decisions")),quiet(FscText::tr("Mute runs without changes"));
  const QList<QPair<QCheckBox*,QString>> choices{{&success,"success"},{&failure,"error"},{&decision,"decision"},{&quiet,"quiet"}};
  for (auto choice:choices) {
    box.addWidget(choice.first);
    choice.first->setChecked(s.value("syncAlerts/"+choice.second,choice.first==&quiet).toBool());
  }
  QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  box.addWidget(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  if (!d.exec()) return;
  for (auto choice:choices) s.setValue("syncAlerts/"+choice.second,choice.first->isChecked());
#ifdef Q_OS_MACOS
  if (success.isChecked() || failure.isChecked() || decision.isChecked())
    notices::permission(true,[](notices::Permission){});
#endif
}
#ifdef Q_OS_LINUX
class Desktop : public QObject {
  Q_OBJECT
  QHash<uint,QString> ids;
  const QString name="org.freedesktop.Notifications",path="/org/freedesktop/Notifications";
public:
  std::function<void(QString)> open;
  Desktop() {
    auto bus=QDBusConnection::sessionBus();
    bus.connect(name,path,name,"ActionInvoked",this,SLOT(action(uint,QString)));
    bus.connect(name,path,name,"NotificationClosed",this,SLOT(closed(uint,uint)));
  }
  void post(QString id,Alert a) {
    auto m=QDBusMessage::createMethodCall(name,path,name,"Notify");
    m<<QString("FreeSCP")<<uint(0)<<QString()<<a.title<<a.body<<QStringList{"default",FscText::tr("Open")}
     <<QVariantMap()<<int(-1);
    auto *watch=new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(m),this);
    connect(watch,&QDBusPendingCallWatcher::finished,this,[this,id,watch] {
      QDBusPendingReply<uint> reply=*watch;
      if (!reply.isError()) ids[reply.value()]=id;
      watch->deleteLater();
    });
  }
private slots:
  void action(uint n,QString key) { if (key=="default" && ids.contains(n)) open(ids.take(n)); }
  void closed(uint n,uint) { ids.remove(n); }
};
#endif
}
