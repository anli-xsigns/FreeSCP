#pragma once
#include "diagnostics.h"
#include "enginebridge.h"
#include <QTemporaryFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QRegularExpression>
#include <QSslConfiguration>
#include <memory>

namespace crashes {
inline QString folder() {
#ifdef FREESCP_SYNC_TEST
  return qEnvironmentVariable("SYNC_ROOT")+"/crash-reports";
#else
  return portable::state(QStandardPaths::AppLocalDataLocation)+"/crash-reports";
#endif
}
inline bool enabled() { return QSettings().value("crashes/collect",false).toBool(); }
struct Capture {
  std::unique_ptr<QTemporaryFile> file;
  bool set(bool active) {
    if (file) {
      engine::installCrashHandler(-1);
      file.reset();
    }
    if (!active) return true;
    const auto dir=folder();
    if (!QDir().mkpath(dir) || QFileInfo(dir).isSymLink() ||
        !QFile::setPermissions(dir,QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner)) return false;
    auto next=std::make_unique<QTemporaryFile>(dir+"/" FREESCP_VERSION "-" FSC_BUILD "-XXXXXX");
    if (!next->open() || next->fileName().isEmpty() || next->handle()<0) return false;
    file=std::move(next);
    engine::installCrashHandler(file->handle());
    return true;
  }
  ~Capture() { set(false); }
};
struct Report {
  QString path,text;
};
inline Report pending() {
  const QDir dir(folder());
  const QRegularExpression pattern(R"(\A([0-9]{1,6}\.[0-9]{1,6}\.[0-9]{1,6})-([0-9]{1,18})-[a-zA-Z0-9]{6}\z)");
  for (const auto &info:dir.entryInfoList(QDir::Files|QDir::NoSymLinks,QDir::Time)) {
    const auto m=pattern.match(info.fileName());
    if (!m.hasMatch() || info.size()!=1 || info.ownerId()!=getuid()) continue;
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly)) continue;
    const auto marker=file.read(2);
    const auto type=marker=="S"?"SIGSEGV":marker=="B"?"SIGBUS":marker=="A"?"SIGABRT":marker=="I"?"SIGILL":nullptr;
    if (!type) continue;
    return {file.fileName(),QString("FreeSCP %1\nBuild: %2\nSignal: %3\n%4 %5\nQt %6")
      .arg(m.captured(1),m.captured(2),type,QOperatingSystemVersion::current().name(),
           QSysInfo::buildCpuArchitecture(),qVersion())};
  }
  return {};
}
inline bool valid(const QUrl &url) {
  return url.isValid() && url.scheme()=="https" && !url.host().isEmpty() &&
         !url.authority().contains('@') && !url.hasQuery() && !url.hasFragment() &&
         url.port(443)>0;
}
inline bool deliver(const QUrl &url,const QString &text) {
  if (!valid(url)) return false;
  QNetworkAccessManager network;
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::ContentTypeHeader,"text/plain; charset=utf-8");
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
  request.setAttribute(QNetworkRequest::CookieLoadControlAttribute,QNetworkRequest::Manual);
#ifdef FREESCP_SYNC_TEST
  if (url.host()!="127.0.0.1") return false;
  auto config=request.sslConfiguration();
  config.setCaCertificates(QSslCertificate::fromPath(qEnvironmentVariable("SYNC_ROOT")+"/ca.pem"));
  request.setSslConfiguration(config);
#endif
  auto *reply=network.post(request,text.toUtf8());
  QEventLoop loop;
  QObject::connect(reply,&QNetworkReply::readyRead,reply,[reply]{reply->readAll();});
  QObject::connect(reply,&QNetworkReply::finished,&loop,&QEventLoop::quit);
  QTimer::singleShot(8000,reply,[reply]{if (reply->isRunning()) reply->abort();});
  if (reply->isRunning()) loop.exec(QEventLoop::ExcludeUserInputEvents);
  const auto status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  return reply->error()==QNetworkReply::NoError && status>=200 && status<300;
}
inline void show(QWidget *parent,Capture &capture) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Crash reports"));
  QVBoxLayout layout(&dialog);
  QLabel privacy(FscText::tr("Off by default. Only fatal signal type and build details are recorded locally. Sending requires confirmation each time. System crash reports are separate."));
  privacy.setWordWrap(true);
  layout.addWidget(&privacy);
  QCheckBox collect(FscText::tr("Record future crashes locally"));
  collect.setChecked(enabled());
  layout.addWidget(&collect);
  QLineEdit destination(QSettings().value("crashes/url").toString());
  destination.setPlaceholderText(FscText::tr("Optional HTTPS recipient"));
  layout.addWidget(&destination);
  QPushButton apply(FscText::tr("Save settings"));
  layout.addWidget(&apply);
  const auto report=pending();
  QPlainTextEdit preview;
  preview.setReadOnly(true);
  preview.setPlainText(report.text.isEmpty()?FscText::tr("No pending crash report."):report.text);
  layout.addWidget(&preview);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  auto *save=buttons.addButton(FscText::tr("Save locally"),QDialogButtonBox::ActionRole);
  auto *discard=buttons.addButton(FscText::tr("Discard"),QDialogButtonBox::ActionRole);
  auto *send=buttons.addButton(FscText::tr("Send report…"),QDialogButtonBox::ActionRole);
  for (auto *b:{save,discard,send}) b->setEnabled(!report.text.isEmpty());
  auto url=[&]{return QUrl(destination.text().trimmed(),QUrl::StrictMode);};
  auto update=[&] {send->setEnabled(!report.text.isEmpty() && valid(url()));};
  QObject::connect(&destination,&QLineEdit::textChanged,&dialog,update);
  update();
  layout.addWidget(&buttons);
  auto error=[&]{QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("Operation failed. No automatic retry."));};
  QObject::connect(&apply,&QPushButton::clicked,&dialog,[&] {
    if (!destination.text().isEmpty() && !valid(url())) return error();
    if (!capture.set(collect.isChecked())) return error();
    QSettings db;
    db.setValue("crashes/collect",collect.isChecked());
    db.setValue("crashes/url",url().toString(QUrl::FullyEncoded));
    db.sync();
    if (db.status()!=QSettings::NoError) return error();
    dialog.accept();
  });
  QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
    const auto folder=QFileDialog::getExistingDirectory(&dialog,FscText::tr("Choose output folder"));
    if (folder.isEmpty()) return;
    const auto path=diagnostics::save(folder,report.text,true);
    if (path.isEmpty()) return error();
    QMessageBox::information(&dialog,dialog.windowTitle(),QFileInfo(path).fileName());
  });
  auto remove=[&] {
    if (!QFile::remove(report.path)) return error();
    dialog.accept();
  };
  QObject::connect(discard,&QPushButton::clicked,&dialog,remove);
  QObject::connect(send,&QPushButton::clicked,&dialog,[&] {
    const auto recipient=url();
    if (!valid(recipient)) return;
    QMessageBox question(QMessageBox::Question,FscText::tr("Send this report?"),
        QString::fromLatin1(recipient.toEncoded())+"\n\n"+report.text,QMessageBox::Yes|QMessageBox::No,&dialog);
    question.setTextFormat(Qt::PlainText);
    question.setDefaultButton(QMessageBox::No);
    if (question.exec()!=QMessageBox::Yes) return;
    if (!deliver(recipient,report.text)) return error();
    remove();
  });
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  dialog.resize(620,450);
  dialog.exec();
}
}
