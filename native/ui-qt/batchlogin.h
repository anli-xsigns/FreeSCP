#pragma once

#include "translations.h"
#include "logindialog.h"
#include <QApplication>
#include <QDialog>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <atomic>
#include <future>
#include <mutex>
#include <deque>

// The dialog owns the event loop until every worker has returned. A worker
// asking a question waits for its own answer, never another site's response.
class BatchLogin final : public QDialog
{
  struct Job {
    QString name;
    engine::ConnectOptions options;
    engine::ConnectResult result;
    std::atomic<bool> cancelled{false};
    QPushButton * button = nullptr;
    std::future<std::shared_ptr<engine::PendingSession>> future;
  };
  std::deque<Job> jobs;
  std::mutex questions;
  void reject() override
  {
    for (auto & job : jobs) job.cancelled = true;
  }

  void ask(Job & job, const std::function<void()> & question)
  {
    std::lock_guard<std::mutex> guard(questions);
    if (!job.cancelled)
      QMetaObject::invokeMethod(this, [&] { if (!job.cancelled) question(); }, Qt::BlockingQueuedConnection);
  }

  std::shared_ptr<engine::PendingSession> open(Job & job)
  {
    engine::LoginCallbacks callbacks;
    callbacks.cancelled = [&] { return job.cancelled.load(); };
    callbacks.prompt = [&](engine::PromptRequest request, std::vector<std::string> & answers) {
      bool ok = false;
      ask(job, [&] {
        request.name = job.name.toStdString() + " — " + request.name;
        ok = showAuthPrompt(this, request, answers);
      });
      if (!ok) job.cancelled = true;
      return ok;
    };
    callbacks.query = [&](engine::ServerQuery query) {
      int answer = query.cancelIndex;
      ask(job, [&] {
        query.mainInstruction = job.name.toStdString() + " — " + query.mainInstruction;
        answer = askServerQuery(this, query);
      });
      if (answer == query.cancelIndex) job.cancelled = true;
      return answer;
    };
    return engine::openSession(job.options, callbacks, job.result);
  }

public:
  explicit BatchLogin(QWidget * parent) : QDialog(parent) { setWindowTitle(FscText::tr("Connecting")); }

  template<class Opened, class Failed>
  void run(const QStringList & names, Opened opened, Failed failed)
  {
    auto * outer = new QVBoxLayout(this);
    auto * scroll = new QScrollArea;
    auto * rows = new QWidget;
    auto * layout = new QFormLayout(rows);
    scroll->setWidget(rows);
    scroll->setWidgetResizable(true);
    outer->addWidget(scroll);
    resize(460, 280);
    for (const auto & name : names) {
      auto & job = jobs.emplace_back();
      job.name = name;
      if (!loadSite(name, job.options)) {
        failed(name, "Could not load saved credentials.");
        jobs.pop_back();
        continue;
      }
      auto * label = new QLabel(name);
      label->setTextFormat(Qt::PlainText);
      job.button = new QPushButton(FscText::tr("Cancel"));
      job.button->setAutoDefault(false);
      layout->addRow(label, job.button);
      connect(job.button, &QPushButton::clicked, this, [&job] {
        job.cancelled = true;
        job.button->setEnabled(false);
      });
    }
    if (jobs.empty()) return;
    size_t next = 0, running = 0;
    QTimer poll;
    connect(&poll, &QTimer::timeout, this, [&] {
      if (QApplication::activeModalWidget() != this || engine::insideEngine()) return;
      poll.stop();
      for (auto & job : jobs) {
        if (!job.future.valid() || job.future.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
          continue;
        --running;
        std::shared_ptr<engine::PendingSession> session;
        try { session = job.future.get(); }
        catch (...) { job.result.error = "Connection failed."; }
        job.button->setEnabled(false);
        if (!job.cancelled && engine::activateSession(session)) {
          job.button->setText(FscText::tr("Connected"));
          opened(job.options, job.result);
        } else {
          job.button->setText(job.cancelled ? FscText::tr("Cancelled") : FscText::tr("Failed"));
          failed(job.name, job.cancelled ? QString("Cancelled") : QString::fromStdString(job.result.error));
        }
      }
      while (next < jobs.size() && running < 8) {
        auto & job = jobs[next++];
        if (job.cancelled) { failed(job.name, "Cancelled"); continue; }
        try {
          job.future = std::async(std::launch::async, [this, &job] { return open(job); });
          ++running;
        } catch (...) { failed(job.name, "Cannot start connection."); }
      }
      if (running) poll.start();
      else accept();
    });
    poll.start(30);
    exec();
  }
};
