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
  bool docker=false;
  bool gap=false;
  int transientFailures=0;
  bool snapshot(const engine::LogChunk &chunk) {
    auto frame=QByteArray::fromBase64(QByteArray::fromStdString(chunk.bytes),QByteArray::AbortOnBase64DecodingErrors);
    if (!frame.endsWith("\nFSC_OK")) return false;
    frame.chop(7);
    bool clipped=frame.size()>65536;
    if (clipped) frame.remove(0,frame.size()-65536);
    while (!frame.isEmpty() && (uchar(frame.front())&0xc0)==0x80) frame.remove(0,1);
    gap|=clipped || (!buffer.identity.empty() && (buffer.identity!=chunk.identity ||
      (!buffer.data.isEmpty() && !frame.contains(buffer.data.right(128)))));
    buffer.data=std::move(frame);
    buffer.identity=chunk.identity;
    if (gap) status->setText(FscText::tr("Log window changed · Some lines may be missing"));
    return true;
  }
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
      status->setText(docker?FscText::tr("Disconnected · Some lines may be missing"):FscText::tr("Disconnected"));
      pause->setEnabled(false);
      return;
    }
    QMutexLocker guard(&state->mutex);
    if (docker && pause->isChecked()) return;
    if (state->ready) {
      state->ready=false;
      pending=false;
      if (state->result.total<0 || (docker && !snapshot(state->result))) {
        if (docker && state->result.total>0 && !buffer.identity.empty() && ++transientFailures<=4) {
          gap=true;
          status->setText(FscText::tr("Log window changed · Some lines may be missing"));
          return;
        }
        status->setText(docker?FscText::tr("Container logs unavailable or interrupted. Some lines may be missing. Select the container again."):FscText::tr("Read denied or partial access unavailable."));
        timer.stop();
        state->stop=true;
        state->wake.wakeAll();
        pause->setEnabled(false);
        return;
      }
      if (docker) {transientFailures=0;render();return;}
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
  Viewer(QWidget *parent,int id,const QString &path,engine::ServerItem item={}):QDialog(parent),session(id),docker(!item.identity.empty()) {
    setWindowTitle(FscText::tr("Follow remote log")+" · "+path);
    resize(850,520);
    auto *layout=new QVBoxLayout(this);
    if (docker) {
      auto *source=new QLabel;
      source->setTextFormat(Qt::PlainText);
      source->setWordWrap(true);
      source->setText(path+" · "+QString::fromStdString(item.name)+"\n"+QString::fromStdString(item.identity));
      layout->addWidget(source);
    }
    status->setText(docker?FscText::tr("Last 200 lines · Up to 64 KiB in memory"):FscText::tr("Last 64 KiB · Up to 512 KiB in memory"));
    status->setWordWrap(true);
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
    auto probe=docker?engine::containerLogProbe(id,item):engine::logProbe(id,path.toStdString());
    if (!probe) {
      status->setText(docker?FscText::tr("Container logs unavailable or interrupted. Some lines may be missing. Select the container again."):FscText::tr("Read denied or partial access unavailable."));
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
    timer.start(docker?2000:500);
    tick();
  }
};
}
