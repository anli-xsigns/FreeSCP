#pragma once
#include "gittransfer.h"
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QTimer>

namespace deployment {
struct Checks {
  QString files,url;
  int status=200,seconds=5;
  bool empty() const {return files.isEmpty() && url.isEmpty();}
  bool operator==(const Checks &b) const {
    return std::tie(files,url,status,seconds)==std::tie(b.files,b.url,b.status,b.seconds);
  }
  QList<QPair<QString,QString>> entries() const {
    QList<QPair<QString,QString>> out;
    static const QRegularExpression line("^([a-fA-F0-9]{64})  (.+)$");
    for (auto name:files.split('\n',Qt::SkipEmptyParts)) {
      auto match=line.match(name);
      out.append({match.hasMatch()?match.captured(2):name,match.captured(1).toLower()});
    }
    return out;
  }
  bool valid() const {
    if (files.size()>8192 || url.size()>1024 || status<100 || status>599 || seconds<1 || seconds>60) return false;
    QSet<QString> names;
    for (auto item:entries()) {
      if (!localGit::safePath(item.first) || names.contains(item.first)) return false;
      names.insert(item.first);
    }
    if (names.size()>64) return false;
    if (url.isEmpty()) return true;
    QUrl u(url,QUrl::StrictMode);
    return u.isValid() && (u.scheme()=="https" || u.scheme()=="http") && !u.host().isEmpty() &&
           !u.authority().contains('@') && !u.hasQuery() && !u.hasFragment();
  }
  QString summary() const {
    return files+(url.isEmpty()?QString():"\nHEAD "+url+" → "+QString::number(status)+" · "+QString::number(seconds)+" s");
  }
  QString http() const {
    QNetworkAccessManager manager;
    QNetworkRequest request{QUrl(url,QUrl::StrictMode)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::AuthenticationReuseAttribute,QNetworkRequest::Manual);
    auto *reply=manager.head(request);
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    bool expired=false;
    QObject::connect(&timer,&QTimer::timeout,reply,[&]{expired=true;reply->abort();});
    QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
    timer.start(seconds*1000);
    if (reply->isRunning()) loop.exec(QEventLoop::ExcludeUserInputEvents);
    if (expired) return FscText::tr("Timeout");
    auto code=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (!code) return FscText::tr("Connection failed");
    if (code!=status) return FscText::tr("Expected HTTP %1, received %2").arg(status).arg(code);
    return {};
  }
  bool edit(QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("Deployment checks"));
    dialog.resize(650,390);
    QFormLayout layout(&dialog);
    QPlainTextEdit paths(files);
    paths.setPlaceholderText(FscText::tr("Relative path per line, optionally preceded by SHA-256 and two spaces"));
    QLineEdit address(url);
    QSpinBox expected,timeout;
    expected.setRange(100,599);expected.setValue(status);
    timeout.setRange(1,60);timeout.setValue(seconds);
    layout.addRow(FscText::tr("Required files"),&paths);
    layout.addRow("HTTP(S) HEAD",&address);
    layout.addRow(FscText::tr("Expected status"),&expected);
    layout.addRow(FscText::tr("Timeout (s)"),&timeout);
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout.addRow(&buttons);
    QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,[&] {
      Checks next{paths.toPlainText(),address.text().trimmed(),expected.value(),timeout.value()};
      if (!next.valid()) {QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Check relative paths and URL. No credentials, query or fragment."));return;}
      if (!next.url.isEmpty() && QMessageBox::question(&dialog,dialog.windowTitle(),
          FscText::tr("Approve HEAD requests without redirects to this URL?")+"\n"+next.url,
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
      *this=next;
      dialog.accept();
    });
    return dialog.exec()==QDialog::Accepted;
  }
};
}
