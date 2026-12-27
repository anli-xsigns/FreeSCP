#pragma once
#include "enginebridge.h"
#include "translations.h"
#include <QDialog>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>
#include <future>

namespace connectionTest {
enum Result { Success,Cancelled,Resolution,Trust,Authentication,Timeout,Connection,Locked };

inline Result check(engine::ConnectOptions options,std::atomic<bool> &stop,QString *hop=nullptr) {
  bool trust=false,auth=false;
  engine::LoginCallbacks callbacks;
  callbacks.query=[&](const engine::ServerQuery &q) {
    trust=trust || q.identity;
    return q.cancelIndex;
  };
  callbacks.prompt=[&](const engine::PromptRequest &,std::vector<std::string> &) {
    auth=true;
    return false;
  };
  const auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(qBound(5,options.timeout,60));
  auto overdue=[&]{return std::chrono::steady_clock::now()>=deadline;};
  callbacks.cancelled=[&]{return stop.load() || engine::credentialsLocked || overdue();};
  engine::ConnectResult result;
  callbacks.diagnosticOnly=true;
  // Never publish a test terminal. Close it on its worker before showing the result.
  engine::openSession(options,callbacks,result);
  if (hop && !options.jumps.empty() && result.error.rfind("SSH jump ",0)==0)
    *hop=QString::fromStdString(result.error);
  if (engine::credentialsLocked) return Locked;
  if (stop) return Cancelled;
  if (result.ok) return Success;
  const auto message=QString::fromStdString(result.error).toLower();
  if (trust || message.contains("certificate") || message.contains("host key")) return Trust;
  if (overdue() || message.contains("timeout") || message.contains("timed out")) return Timeout;
  if (auth || message.contains("authentication") || message.contains("login") ||
      message.contains("access denied") || message.contains("password") || message.contains("530")) return Authentication;
  if (message.contains("resolve") || message.contains("unknown host") || message.contains("host does not exist") ||
      message.contains("name or service") || message.contains("nodename") || message.contains("host not found")) return Resolution;
  return Connection;
}

inline QString describe(Result result) {
  switch (result) {
    case Success: return FscText::tr("Login succeeded. The test connection is closed.");
    case Cancelled: return FscText::tr("Connection test cancelled.");
    case Resolution: return FscText::tr("The host name could not be resolved.");
    case Trust: return FscText::tr("The host key or certificate could not be verified. Check the server identity before logging in.");
    case Authentication: return FscText::tr("Login failed or requires additional authentication.");
    case Timeout: return FscText::tr("The connection test timed out.");
    case Locked: return FscText::tr("Unlock saved passwords before connecting.");
    default: return FscText::tr("Could not establish a connection. Check the server and connection settings.");
  }
}

class Dialog final : public QDialog {
  std::atomic<bool> stop{false};
  bool running=true;
  void reject() override {
    if (running) stop=true;
    else QDialog::reject();
  }
public:
  Dialog(QWidget *parent,const engine::ConnectOptions &options) : QDialog(parent) {
    setWindowTitle(FscText::tr("Test connection"));
    setObjectName("connectionTest");
    auto *layout=new QVBoxLayout(this);
    auto *label=new QLabel(FscText::tr("Testing connection…"));
    label->setWordWrap(true);
    label->setMinimumWidth(320);
    layout->addWidget(label);
    auto *button=new QPushButton(FscText::tr("Cancel"));
    layout->addWidget(button);
    connect(button,&QPushButton::clicked,this,&Dialog::reject);
    QString hop;
    auto task=std::async(std::launch::async,[&,options] {
      try { return check(options,stop,&hop); } catch (...) { return Connection; }
    });
    QTimer timer;
    connect(&timer,&QTimer::timeout,this,[&] {
      if (stop) button->setEnabled(false);
      if (task.wait_for(std::chrono::milliseconds(0))!=std::future_status::ready) return;
      timer.stop();
      running=false;
      const auto result=stop?Cancelled:task.get();
      label->setText(result==Cancelled || hop.isEmpty()?describe(result):hop);
      button->setText(FscText::tr("Close"));
      button->setEnabled(true);
      setProperty("outcome",int(result));
      adjustSize();
    });
    timer.start(50);
    exec();
    stop=true;
  }
};
}
