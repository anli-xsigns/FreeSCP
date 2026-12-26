#pragma once
#include "enginebridge.h"
#include "translations.h"
#include <QApplication>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileOpenEvent>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrl>
#include <optional>

namespace connectionLinks {
inline bool safe(const QString &field) {
  static const QRegularExpression controls(QStringLiteral("[\\p{Cc}\\p{Cf}\\p{Zl}\\p{Zp}\\x{fffd}]"));
  return !field.contains(controls);
}
inline std::optional<engine::ConnectOptions> parse(const QUrl &url) {
  const bool ftp=url.scheme()=="ftp";
  const auto user=url.userName(QUrl::FullyDecoded);
  const auto path=url.path(QUrl::FullyDecoded);
  const auto host=url.host(QUrl::FullyEncoded);
  const int port=url.port(ftp?21:22);
  if (!url.isValid() || (!ftp && url.scheme()!="sftp") || host.isEmpty() ||
      url.hasQuery() || url.hasFragment() || url.authority().endsWith(':') ||
      url.userInfo(QUrl::FullyEncoded).contains(':') || user.contains(':') ||
      !safe(user) || !safe(host) || !safe(path) || port<=0 || port>65535 ||
      host.contains('%') || url.toEncoded().size()>8192 ||
      (!path.isEmpty() && !path.startsWith('/'))) return {};
  engine::ConnectOptions o;
  o.host=host.toStdString();
  o.port=port;
  o.protocol=ftp?engine::Protocol::Ftp:engine::Protocol::Sftp;
  o.remoteDir=path.toStdString();
  o.user=user.toStdString();
  o.useAgent=false;
  return o;
}

class Receiver final: public QObject {
public:
  std::function<void()> notify;
  QStringList shares;
  QList<std::optional<engine::ConnectOptions>> requests;
  Receiver() { qApp->installEventFilter(this); }
  bool eventFilter(QObject *,QEvent *event) override {
    if (event->type()!=QEvent::FileOpen) return false;
    auto *open=static_cast<QFileOpenEvent*>(event);
    if (open->url().isLocalFile()) {
      const auto path=QDir::cleanPath(open->url().toLocalFile());
      if (!path.endsWith(".freescpshare") || shares.size()>=8) return false;
      shares.append(path);
      if (notify) notify();
      event->accept();
      return true;
    }
    if (requests.size()<16) requests.append(parse(open->url()));
    if (notify) notify();
    event->accept();
    return true;
  }
};

inline bool confirm(QWidget *owner,engine::ConnectOptions &o) {
  QDialog dialog(owner);
  dialog.setWindowTitle(FscText::tr("Open connection link"));
  dialog.setObjectName("connectionLink");
  QFormLayout form(&dialog);
  const bool ftp=o.protocol==engine::Protocol::Ftp;
  auto label=[&](const QString &value) {
    auto *text=new QLabel(value);
    text->setTextFormat(Qt::PlainText);
    text->setTextInteractionFlags(Qt::TextSelectableByMouse);
    text->setWordWrap(true);
    form.addRow(text);
  };
  label(QString("%1   %2   ·   %3").arg(ftp?"FTP":"SFTP",QString::fromStdString(o.host)).arg(o.port));
  label(QString::fromStdString(o.remoteDir));
  if (ftp) label(FscText::tr("FTP transmits your password and files without encryption."));
  QLineEdit user(QString::fromStdString(o.user)),password;
  user.setObjectName("linkUser");
  password.setObjectName("linkPassword");
  password.setEchoMode(QLineEdit::Password);
  form.addRow(FscText::tr("User name"),&user);
  form.addRow(FscText::tr("Password"),&password);
  QDialogButtonBox buttons(QDialogButtonBox::Cancel);
  buttons.addButton(FscText::tr("Connect"),QDialogButtonBox::AcceptRole);
  buttons.button(QDialogButtonBox::Cancel)->setDefault(true);
  form.addRow(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  dialog.resize(450,220);
  if (dialog.exec()!=QDialog::Accepted || !safe(user.text())) return false;
  o.user=user.text().toStdString();
  o.password=password.text().toStdString();
  return true;
}
}
