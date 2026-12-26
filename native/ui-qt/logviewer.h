#pragma once
#include "enginebridge.h"
#include "translations.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStringDecoder>
#include <QTimer>
#include <QVBoxLayout>
#include <QThreadPool>
#include <QWaitCondition>
#include <QMutex>
#include <memory>

namespace liveLog {
struct Buffer {
  static constexpr int capacity=512*1024;
  QByteArray data;
  std::string identity;
  qint64 next=-1;
  int overlap() const {return qMin(64,int(data.size()));}
  qint64 offset() const {return next<0?-1:next-overlap();}
  QString append(const engine::LogChunk &chunk) {
    auto bytes=QByteArray::fromStdString(chunk.bytes);
    const bool shorter=next>chunk.total;
    const bool replaced=next>=0 && (identity!=chunk.identity || chunk.offset!=offset() ||
      !bytes.startsWith(data.right(overlap())));
    QString notice;
    if (shorter || replaced) {
      notice=shorter?FscText::tr("Log truncated"):FscText::tr("Log rotated or rewritten");
      data.clear();
      next=-1;
      if (chunk.offset>0) return notice;
    }
    if (next>=0) bytes.remove(0,overlap());
    data.append(bytes);
    next=chunk.offset+chunk.bytes.size();
    identity=chunk.identity;
    if (data.size()>capacity) data.remove(0,data.size()-capacity);
    while (!data.isEmpty() && (uchar(data.front())&0xc0)==0x80) data.remove(0,1);
    return notice;
  }
  QString text() const {
    QStringDecoder decoder(QStringDecoder::Utf8);
    return decoder(data);
  }
};

struct State {
  QMutex mutex;
  QWaitCondition wake;
  bool stop=false,queued=false,ready=false;
  qint64 offset=-1;
  engine::LogChunk result;
  void finish() {
    QMutexLocker guard(&mutex);
    stop=true;
    wake.wakeAll();
  }
};
class Viewer final: public QDialog {
  std::shared_ptr<State> state=std::make_shared<State>();
  bool pending=false;
  int session;
  QTimer timer;
  void render() {
    auto lines=buffer.text().split('\n');
    if (!filter->text().isEmpty()) lines=lines.filter(filter->text(),Qt::CaseInsensitive);
    const auto before=output->textCursor();
    const int position=output->verticalScrollBar()->value();
    const bool follow=position==output->verticalScrollBar()->maximum() && !before.hasSelection();
    const auto content=lines.join("\n");
    if (output->toPlainText()==content) return;
    const int anchor=before.anchor(),cursor=before.position();
    output->setPlainText(content);
    if (follow) output->verticalScrollBar()->setValue(output->verticalScrollBar()->maximum());
    else {
      QTextCursor selection(output->document());
      selection.setPosition(qMin(anchor,output->document()->characterCount()-1));
      selection.setPosition(qMin(cursor,output->document()->characterCount()-1),QTextCursor::KeepAnchor);
      output->setTextCursor(selection);
      output->verticalScrollBar()->setValue(position);
    }
  }
  void tick() {
    if (engine::credentialsLocked || session!=engine::activeSessionId() || !engine::remoteConnected()) {
      finish();
      status->setText(FscText::tr("Disconnected"));
      return;
    }
    QMutexLocker guard(&state->mutex);
    if (state->ready) {
      state->ready=false;
      pending=false;
      if (state->result.total<0) {
        status->setText(FscText::tr("Read denied or partial access unavailable."));
        timer.stop();
        state->stop=true;
        state->wake.wakeAll();
        pause->setEnabled(false);
        return;
      }
      const auto notice=buffer.append(state->result);
      if (!notice.isEmpty()) status->setText(notice);
      render();
      return;
    }
    if (state->stop || pending || pause->isChecked()) return;
    pending=true;
    state->offset=buffer.offset();
    state->queued=true;
    state->wake.wakeOne();
  }
public:
  Buffer buffer;
  QLabel *status=new QLabel;
  QLineEdit *filter=new QLineEdit,*search=new QLineEdit;
  QPlainTextEdit *output=new QPlainTextEdit;
  QPushButton *pause=new QPushButton(FscText::tr("Pause"));
  void finish() {timer.stop();state->finish();}
  ~Viewer() override {finish();}
  void done(int code) override {finish();QDialog::done(code);}
  Viewer(QWidget *parent,int id,const QString &path):QDialog(parent),session(id) {
    setWindowTitle(FscText::tr("Follow remote log")+" · "+path);
    resize(850,520);
    auto *layout=new QVBoxLayout(this);
    status->setText(FscText::tr("Last 64 KiB · Up to 512 KiB in memory"));
    layout->addWidget(status);
    filter->setPlaceholderText(FscText::tr("Filter loaded lines"));
    layout->addWidget(filter);
    auto *row=new QHBoxLayout;
    search->setPlaceholderText(FscText::tr("Find in loaded text"));
    row->addWidget(search);
    for (bool back:{true,false}) {
      auto *button=new QPushButton(back?FscText::tr("Previous"):FscText::tr("Next"));
      button->setAutoDefault(false);
      row->addWidget(button);
      QObject::connect(button,&QPushButton::clicked,this,[this,back] {
        auto options=back?QTextDocument::FindBackward:QTextDocument::FindFlags{};
        if (!output->find(search->text(),options)) {
          output->moveCursor(back?QTextCursor::End:QTextCursor::Start);
          output->find(search->text(),options);
        }
      });
    }
    layout->addLayout(row);
    output->setReadOnly(true);
    output->setUndoRedoEnabled(false);
    output->setLineWrapMode(QPlainTextEdit::NoWrap);
    layout->addWidget(output);
    pause->setCheckable(true);
    pause->setAutoDefault(false);
    layout->addWidget(pause);
    auto *close=new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(close);
    QObject::connect(close,&QDialogButtonBox::rejected,this,&QDialog::reject);
    QObject::connect(filter,&QLineEdit::textChanged,this,[this]{render();});
    QObject::connect(pause,&QPushButton::toggled,this,[this](bool paused){
      pause->setText(paused?FscText::tr("Resume"):FscText::tr("Pause"));
      status->setText(paused?FscText::tr("Paused"):FscText::tr("Resumed · Some lines may be missing"));
      if (!paused) tick();
    });
    auto probe=engine::logProbe(id,path.toStdString());
    if (!probe) {
      status->setText(FscText::tr("Read denied or partial access unavailable."));
      pause->setEnabled(false);
      return;
    }
    QThreadPool::globalInstance()->start([state=state,probe=std::move(probe)] {
      QMutexLocker guard(&state->mutex);
      for (;;) {
        while (!state->stop && !state->queued) state->wake.wait(&state->mutex);
        if (state->stop) return;
        const auto offset=state->offset;
        state->queued=false;
        guard.unlock();
        auto result=probe(offset);
        guard.relock();
        if (state->stop) return;
        state->result=std::move(result);
        state->ready=true;
      }
    });
    QObject::connect(&timer,&QTimer::timeout,this,[this]{tick();});
    timer.start(500);
    tick();
  }
};
}
