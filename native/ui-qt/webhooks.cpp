#include "webhooks.h"
#include "eventsounds.h"
#include "syncalerts.h"
#include <QListWidget>
#include <QSet>
#include "automation.h"
#include "keychain.h"
#include "translations.h"
#include <QCheckBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QEventLoop>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPointer>
#include <QPushButton>
#include <QSslConfiguration>
#include <QTimer>

namespace webhooks {
namespace {
using Done=std::function<void(QString)>;
QString group(QString status) {
  if (status=="completed" || status=="changed" || status=="unchanged") return "success";
  if (status=="conflict" || status=="deletion-blocked" || status=="stale") return "conflict";
  if (status=="locked") return "locked";
  return "failure";
}
bool valid(const QUrl &u) {
  return u.isValid() && u.scheme()=="https" && !u.host().isEmpty() &&
    !u.authority().contains('@') && !u.hasQuery() && !u.hasFragment() && u.port(443)>0;
}
keychain::Item item(const QUrl &url) {
  const auto id=QCryptographicHash::hash(url.toEncoded(),QCryptographicHash::Sha256).toHex();
  return {"FreeSCP webhook",QString::fromLatin1(id),"FreeSCP webhook","Bearer token"};
}
bool tokenFor(const QUrl &url,QByteArray &token) {
  if (QSettings().value("security/locked").toBool() || keychain::sessionLocked()) return false;
  QString error;
  return keychain::read(item(url),token,&error)==keychain::Result::Found &&
         !token.isEmpty() && !token.contains('\r') && !token.contains('\n');
}
QJsonObject payload(QJsonObject run) {
  return {{"eventId",QUuid::createUuid().toString(QUuid::WithoutBraces)},
          {"runId",run["id"].toString()},{"time",run["end"]},{"status",run["status"]}};
}

class Delivery : public QObject {
  QNetworkAccessManager network;
  const QUrl url;
  const QByteArray body;
  QByteArray token;
  Done done;
  int tries=0;
public:
  Delivery(QUrl target,QJsonObject data,QByteArray auth,Done callback)
    :QObject(QCoreApplication::instance()),url(target),
      body(QJsonDocument(data).toJson(QJsonDocument::Compact)),token(auth),done(callback) {}
  void send() {
    ++tries;
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader,"application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute,QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
    if (!token.isEmpty()) request.setRawHeader("Authorization","Bearer "+token);
#ifdef FREESCP_SYNC_TEST
    if (url.host()=="127.0.0.1") {
      auto ssl=request.sslConfiguration();
      ssl.setCaCertificates(QSslCertificate::fromPath(qEnvironmentVariable("SYNC_ROOT")+"/ca.pem"));
      request.setSslConfiguration(ssl);
    }
#endif
    auto *reply=network.post(request,body);
    reply->setReadBufferSize(16384);
    connect(reply,&QNetworkReply::readyRead,reply,[reply]{reply->readAll();});
    connect(reply,&QNetworkReply::sslErrors,reply,[reply]{
      reply->setProperty("badCertificate",true);
      reply->abort();
    });
    QTimer::singleShot(2000,reply,[reply]{if (!reply->isFinished()) reply->abort();});
    connect(reply,&QNetworkReply::finished,this,[this,reply] {
      const auto status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      const auto tls=reply->property("badCertificate").toBool() ||
                     reply->error()==QNetworkReply::SslHandshakeFailedError;
      const bool ok=!tls && status>=200 && status<300 && reply->error()==QNetworkReply::NoError;
      reply->deleteLater();
      if (!ok && !tls && tries<3 && (!status || status==429 || status>=500)) {
        QTimer::singleShot(tries*200,this,[this]{send();});
        return;
      }
      token.fill(0);
      done(ok?"sent":tls?"certificate":status>=300 && status<400?"redirect":"failed");
      deleteLater();
    });
  }
};

const QString ruleKey="automation/notificationRules";
QSet<QString> handled;
QString destination() {
  QSettings db;
  const auto url=QUrl(db.value("webhook/url").toString(),QUrl::StrictMode);
  return db.value("webhook/enabled").toBool() && valid(url) ? item(url).account : QString();
}
QJsonArray rules() {
  return QJsonDocument::fromJson(QSettings().value(ruleKey).toByteArray()).array();
}
struct Channels {
  bool matched=false,notice=false,webhook=false;
  int tone=0;
};
Channels match(const QJsonObject &run,QString event) {
  Channels result;
  const QString profile=run.contains("site")?"sites/"+run["site"].toString():
    (run["kind"]=="workflow"?"projectFlows/":"syncProfiles/")+run["ref"].toString();
  const auto target=destination();
  for (const auto &entry:rules()) {
    const auto rule=entry.toObject();
    if (!rule["enabled"].toBool() || rule["event"]!=event ||
        (rule["profile"]!="*" && rule["profile"]!=profile)) continue;
    result.matched=true;
    result.notice|=rule["notice"].toBool();
    result.webhook|=!target.isEmpty() && rule["target"]==target;
    if (!result.tone) result.tone=qBound(0,rule["tone"].toInt(),2);
  }
  // Explicit webhook settings from before the rules editor remain opt-in.
  if (!QSettings().contains(ruleKey)) result.webhook=!target.isEmpty();
  return result;
}
void local(const QJsonObject &run,QString event,const Channels &channels,bool headless) {
  if (!channels.matched) return;
  const auto logs=run["logs"].toArray();
  if (!headless) for (const auto &log:logs) handled.insert(log.toString());
#ifdef FREESCP_SYNC_TEST
  QSettings db;
  if (channels.notice) db.setValue("test/notice",db.value("test/notice").toInt()+1);
  if (channels.tone) db.setValue("test/tone",db.value("test/tone").toInt()+1);
#else
  if (channels.tone && !eventSounds::play(channels.tone))
    QSettings().setValue("automation/soundFailure",run["id"].toString());
  if (!channels.notice) return;
  const auto id=logs.isEmpty()?run["id"].toString():logs.last().toString();
  const auto title=FscText::tr("Automated tasks");
  const auto text=event=="success"?FscText::tr("Completed"):event=="conflict"?FscText::tr("Conflict"):
                  event=="locked"?FscText::tr("Locked"):FscText::tr("Failed");
#ifdef Q_OS_MACOS
  notices::postSync(id,title,text);
#elif defined(Q_OS_LINUX)
  auto msg=QDBusMessage::createMethodCall("org.freedesktop.Notifications","/org/freedesktop/Notifications",
                                        "org.freedesktop.Notifications","Notify");
  msg<<QString("FreeSCP")<<uint(0)<<QString()<<title<<text<<QStringList{}<<QVariantMap{}<<int(-1);
  QDBusConnection::sessionBus().send(msg);
#endif
#endif
}
void dispatch(const QJsonObject &run,bool headless) {
  QSettings settings;
  const auto event=run["event"].toString(group(run["status"].toString()));
  const auto channels=match(run,event);
  local(run,event,channels,headless);
  if (!channels.webhook || !settings.value("webhook/enabled").toBool() ||
      !settings.value("webhook/events").toStringList().contains(event)) return;
  const QUrl url(settings.value("webhook/url").toString(),QUrl::StrictMode);
  const auto data=payload(run);
  auto save=[data](QString status){
    QSettings db;
    db.setValue("webhook/results/"+data["runId"].toString(),status);
    db.setValue("webhook/last",status);
  };
  if (!valid(url)) {save("invalid");return;}
  QByteArray token;
  if (settings.value("webhook/auth").toBool() && !tokenFor(url,token)) {save("locked");return;}
  if (!headless) {
    (new Delivery(url,data,token,save))->send();
    return;
  }
  QEventLoop loop;
  (new Delivery(url,data,token,[&](QString status){save(status);loop.quit();}))->send();
  loop.exec(QEventLoop::ExcludeUserInputEvents);
}
}

bool routed(const QString &id) {return handled.remove(id)>0;}
void configureRules(QWidget *parent) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Notification rules"));
  dialog.resize(660,420);
  QVBoxLayout layout(&dialog);
  QListWidget list;
  layout.addWidget(&list);
  auto draft=rules();
  QFormLayout form;
  layout.addLayout(&form);
  QComboBox profile,event,tone;
  profile.addItem(FscText::tr("All profiles"),"*");
  for (const auto &group:{"syncProfiles","sites","projectFlows"}) {
    QSettings db;
    db.beginGroup(group);
    for (const auto &key:db.childGroups()) {
      const bool site=QString(group)=="sites";
      const auto id=site?db.value(key+"/siteId").toString():key;
      if (QUuid(id).isNull()) continue;
      const auto kind=site?FscText::tr("Connection"):QString(group)=="projectFlows"?FscText::tr("Project workflows"):
                      FscText::tr("Synchronize");
      profile.addItem(kind+" · "+automation::safe(site?key:db.value(key+"/name").toString()),QString(group)+"/"+id);
    }
  }
  event.addItem(FscText::tr("Success"),"success");
  event.addItem(FscText::tr("Failure"),"failure");
  event.addItem(FscText::tr("Conflict"),"conflict");
  event.addItem(FscText::tr("Locked"),"locked");
  tone.addItems({FscText::tr("Silent"),FscText::tr("Chime"),FscText::tr("Warning")});
  QCheckBox notice(FscText::tr("Desktop notification")),hook(FscText::tr("HTTPS webhook")),
            enabled(FscText::tr("Enabled"));
  enabled.setChecked(true);
  form.addRow(FscText::tr("Profile"),&profile);
  form.addRow(FscText::tr("Event"),&event);
  form.addRow(FscText::tr("Sound"),&tone);
  form.addRow(&notice);
  form.addRow(&hook);
  form.addRow(&enabled);
  const auto target=destination();
  const auto allowed=QSettings().value("webhook/events").toStringList();
  auto update=[&] {
    hook.setEnabled(!target.isEmpty() && allowed.contains(event.currentData().toString()));
    if (!hook.isEnabled()) hook.setChecked(false);
  };
  QObject::connect(&event,&QComboBox::currentIndexChanged,&dialog,update);
  update();
  QLabel hint(FscText::tr("Only listed rules send webhooks after saving. Matching destinations receive one event."));
  hint.setWordWrap(true);
  layout.addWidget(&hint);
  QHBoxLayout actions;
  layout.addLayout(&actions);
  QPushButton add(FscText::tr("Add rule")),replace(FscText::tr("Update rule")),remove(FscText::tr("Remove"));
  for (auto *button:{&add,&replace,&remove}) actions.addWidget(button);
  auto refresh=[&] {
    list.clear();
    for (const auto &entry:draft) {
      const auto rule=entry.toObject();
      const auto index=profile.findData(rule["profile"].toString());
      QStringList labels{index<0?FscText::tr("Missing or changed reference"):profile.itemText(index),
        event.itemText(event.findData(rule["event"].toString()))};
      if (rule["notice"].toBool()) labels<<notice.text();
      if (rule["tone"].toInt()) labels<<tone.itemText(rule["tone"].toInt());
      if (!rule["target"].toString().isEmpty())
        labels<<(rule["target"]==target?hook.text():FscText::tr("Missing or changed reference"));
      if (!rule["enabled"].toBool()) labels<<FscText::tr("Paused");
      list.addItem(labels.join(" · "));
    }
  };
  QObject::connect(&list,&QListWidget::currentRowChanged,&dialog,[&](int i){
    if (i<0) return;
    const auto rule=draft.at(i).toObject();
    profile.setCurrentIndex(profile.findData(rule["profile"].toString()));
    event.setCurrentIndex(event.findData(rule["event"].toString()));
    tone.setCurrentIndex(rule["tone"].toInt());
    notice.setChecked(rule["notice"].toBool());
    hook.setChecked(hook.isEnabled() && rule["target"]==target);
    enabled.setChecked(rule["enabled"].toBool());
  });
  auto put=[&](bool edit) {
    const int row=list.currentRow();
    if (edit && row<0) return;
    if (profile.currentIndex()<0 || event.currentIndex()<0 ||
        (!tone.currentIndex() && !notice.isChecked() && !hook.isChecked())) {
      hint.setText(FscText::tr("Select a profile, event and at least one channel."));return;
    }
    const QJsonObject next{{"profile",profile.currentData().toString()},{"event",event.currentData().toString()},
      {"tone",tone.currentIndex()},{"enabled",enabled.isChecked()},{"notice",notice.isChecked()},
      {"target",hook.isChecked()?target:QString()}};
    if (edit) draft.replace(row,next); else draft.append(next);
    refresh();
    list.setCurrentRow(edit?row:int(draft.size())-1);
  };
  QObject::connect(&add,&QPushButton::clicked,&dialog,[&]{put(false);});
  QObject::connect(&replace,&QPushButton::clicked,&dialog,[&]{put(true);});
  QObject::connect(&remove,&QPushButton::clicked,&dialog,[&]{
    if (list.currentRow()>=0) {draft.removeAt(list.currentRow()); refresh();}
  });
  QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  layout.addWidget(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  refresh();
  if (dialog.exec()==QDialog::Accepted)
    QSettings().setValue(ruleKey,QJsonDocument(draft).toJson(QJsonDocument::Compact));
}

void initialize(bool headless) {
  automation::completed=[headless](QJsonObject run) {dispatch(run,headless);};
}
void configure(QWidget *parent) {
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("Webhook settings"));
  QFormLayout layout(&d);
  QSettings db;
  const auto original=db.value("webhook/url").toString();
  QLineEdit target(original),token;
  token.setEchoMode(QLineEdit::Password);
  QCheckBox enabled(FscText::tr("Enable HTTPS webhook")),auth(FscText::tr("Use a protected bearer token"));
  enabled.setChecked(db.value("webhook/enabled").toBool());
  auth.setChecked(db.value("webhook/auth").toBool());
  layout.addRow(&enabled);
  layout.addRow(FscText::tr("HTTPS destination"),&target);
  layout.addRow(&auth);
  layout.addRow(FscText::tr("New token"),&token);
  token.setEnabled(auth.isChecked());
  QObject::connect(&auth,&QCheckBox::toggled,&token,&QLineEdit::setEnabled);
  QMap<QString,QCheckBox*> events;
  const QMap<QString,QString> choices{{"success",FscText::tr("Success")},{"failure",FscText::tr("Failure")},
       {"conflict",FscText::tr("Conflict")},{"locked",FscText::tr("Locked")}};
  for (const auto &entry:choices.keys()) {
    auto *box=new QCheckBox(choices.value(entry));
    box->setChecked(db.value("webhook/events").toStringList().contains(entry));
    events.insert(entry,box);
    layout.addRow(box);
  }
  QLabel example,feedback;
  example.setTextFormat(Qt::PlainText);
  const auto sample=payload({{"id","example"},{"end",QDateTime::currentMSecsSinceEpoch()},{"status","test"}});
  example.setText(QString::fromUtf8(QJsonDocument(sample).toJson()));
  layout.addRow(FscText::tr("Example"),&example);
  QPushButton test(FscText::tr("Send test event"));
  layout.addRow(&test);
  layout.addRow(&feedback);
  auto status=[&](QString result) {
    feedback.setText(result.isEmpty()?QString():result=="sent"?FscText::tr("Delivered"):FscText::tr("Webhook delivery failed"));
  };
  status(db.value("webhook/last").toString());
  QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  layout.addRow(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  auto apply=[&](bool testing){
    const QUrl url(target.text().trimmed(),QUrl::StrictMode);
    QStringList selected;
    for (auto it=events.cbegin();it!=events.cend();++it) if (it.value()->isChecked()) selected<<it.key();
    if (((testing || enabled.isChecked() || auth.isChecked()) && !valid(url)) ||
        (!testing && enabled.isChecked() && selected.isEmpty())) {
      feedback.setText(FscText::tr("Check the HTTPS destination and events."));return;
    }
    QByteArray secret;
    if (auth.isChecked()) {
      secret=token.text().toUtf8();
      QString error;
      if ((secret.isEmpty() && !tokenFor(url,secret)) || secret.contains('\r') || secret.contains('\n') ||
          (!testing && !token.text().isEmpty() && !keychain::write(item(url),secret,&error))) {
        feedback.setText(FscText::tr("Protected token unavailable"));return;
      }
    }
    if (testing) {
      test.setEnabled(false);
      auto event=sample;
      event["eventId"]=QUuid::createUuid().toString(QUuid::WithoutBraces);
      event["time"]=QDateTime::currentMSecsSinceEpoch();
      (new Delivery(url,event,secret,[guard=QPointer<QDialog>(&d),status,&test](QString result){
        if (guard) {status(result);test.setEnabled(true);}
      }))->send();
      return;
    }
    const QUrl previous(original,QUrl::StrictMode);
    if (db.value("webhook/auth").toBool() && valid(previous) &&
        (!auth.isChecked() || previous!=url)) {
      QString error;
      if (!keychain::remove(item(previous),&error)) {
        feedback.setText(FscText::tr("Protected token unavailable"));return;
      }
    }
    db.setValue("webhook/enabled",enabled.isChecked());
    db.setValue("webhook/events",selected);
    db.setValue("webhook/url",valid(url)?url.toString():QString());
    db.setValue("webhook/auth",auth.isChecked());
    d.accept();
  };
  QObject::connect(&test,&QPushButton::clicked,&d,[&]{apply(true);});
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&d,[&]{apply(false);});
  d.exec();
}
}
