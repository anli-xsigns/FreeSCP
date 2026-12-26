#include "webhooks.h"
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

void dispatch(const QJsonObject &run,bool headless) {
  QSettings settings;
  if (!settings.value("webhook/enabled").toBool() ||
      !settings.value("webhook/events").toStringList().contains(group(run["status"].toString()))) return;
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
