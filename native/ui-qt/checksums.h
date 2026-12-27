#pragma once
#include "contentreader.h"
#include "transfermetadata.h"
#include "translations.h"
#include <QCryptographicHash>
#include <QDialogButtonBox>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressDialog>
#include <QTimer>
#include <QVBoxLayout>
#include <atomic>
#include <thread>

namespace checksums {
struct File {
  QString path;
  bool remote;
  transfer::Metadata meta;
  bool native=false;
  QByteArray digest;
  int conversion=0;

  bool current() const {
    std::string error;
    return meta.sameAs(transfer::inspectPath(path,remote,error)) && error.empty();
  }
  bool compute(const content::Stop &stop) {
    if (stop(0) || !current()) return false;
    if (native) {
      auto value=QByteArray::fromStdString(engine::serverSha256(path.toStdString())).toLower();
      if (value.size()!=64 || QByteArray::fromHex(value).toHex()!=value) return false;
      digest=value;
    } else {
      QCryptographicHash hash(QCryptographicHash::Sha256);
      bool carry=false;
      if (!content::read(path,remote,meta.size,stop,[&](const QByteArray &b){
        if (!conversion) hash.addData(b);
        else {
          QByteArray out;
          out.reserve(b.size());
          for (char c:b) {
            if (carry && c!='\n') out+='\r';
            if (c=='\n' && conversion==1) out+='\r';
            carry=c=='\r';
            if (!carry) out+=c;
          }
          hash.addData(out);
        }
        return true;
      })) return false;
      if (carry) hash.addData(QByteArray("\r"));
      digest=hash.result().toHex();
    }
    return !stop(meta.size) && current();
  }
};

enum class Result { Cancelled,Incomplete,Complete };
inline Result verify(QWidget *parent, QList<File> &files,bool automatic=false) {
  QStringList reads;
  const auto incomplete=FscText::tr("Incomplete verification. Read failed, file changed or operation cancelled.");
  for (auto &file : files) {
    std::string error;
    const auto expected=file.meta.size;
    file.meta=transfer::inspectPath(file.path,file.remote,error);
    if (!error.empty() || !file.meta.exists || file.meta.folder || file.meta.link || (expected>=0 && file.meta.size!=expected)) {
      QMessageBox::warning(parent,"SHA-256",incomplete+"\n"+file.path);
      return Result::Cancelled;
    }
    file.native=file.remote && !file.conversion && engine::serverSha256Supported();
    if (!file.native && (file.remote || !automatic)) {
      const auto bytes=file.meta.size<0 ? FscText::tr("size unknown") : FscText::tr("%1 bytes").arg(file.meta.size);
      reads << (file.remote ? FscText::tr("Download") : FscText::tr("Local read"))+" · "+bytes+" · "+file.path;
    }
  }
  if (!reads.isEmpty()) {
    QMessageBox consent(QMessageBox::Question,"SHA-256",FscText::tr("Read the following files completely?")+"\n"+reads.join("\n"),
                        QMessageBox::Yes|QMessageBox::Cancel,parent);
    consent.setTextFormat(Qt::PlainText);
    consent.setDefaultButton(QMessageBox::Cancel);
    if (consent.exec()!=QMessageBox::Yes) return Result::Cancelled;
  }
  bool complete=true;
  for (auto &file : files) {
    QProgressDialog progress(file.path,FscText::tr("Stop"),0,0,parent);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setAutoClose(false);
    progress.setAutoReset(false);
    std::atomic<bool> cancel{false}, done{false};
    std::atomic<int> percent{-1};
    QTimer poll;
    QObject::connect(&poll,&QTimer::timeout,&progress,[&] {
      if (done.load()) progress.accept();
      else if (percent.load()>=0) {
        progress.setMaximum(100);
        progress.setValue(percent.load());
      }
    });
    QObject::connect(&progress,&QProgressDialog::canceled,&progress,[&]{ cancel=true; progress.reject(); });
    poll.start(60);
    std::thread worker([&] {
      try {
        complete=file.compute([&](qint64 n) {
          if (file.meta.size>0 && !file.native) percent=int(100.*n/file.meta.size);
          return cancel.load();
        });
      } catch (...) { complete=false; }
      done=true;
    });
    if (progress.exec()!=QDialog::Accepted) cancel=true;
    poll.stop();
    worker.join();
    if (cancel || !complete) { complete=false; break; }
  }
  for (const auto &file : files) if (complete && !file.current()) complete=false;
  return complete?Result::Complete:Result::Incomplete;
}

inline void run(QWidget *parent, QList<File> files) {
  const auto state=verify(parent,files);
  if (state==Result::Cancelled) return;
  const bool complete=state==Result::Complete;
  const auto incomplete=FscText::tr("Incomplete verification. Read failed, file changed or operation cancelled.");
  QDialog dialog(parent);
  dialog.setWindowTitle("SHA-256");
  dialog.setObjectName("checksumResult");
  auto layout=new QVBoxLayout(&dialog);
  auto output=new QPlainTextEdit;
  output->setReadOnly(true);
  layout->addWidget(output);
  if (!complete) output->appendPlainText(incomplete);
  for (const auto &file : files) {
    output->appendPlainText(file.path+" — SHA-256");
    if (complete) output->appendPlainText(QString::fromLatin1(file.digest));
  }
  if (complete && files.size()==2) output->appendPlainText(files[0].digest==files[1].digest ?
      FscText::tr("Identical contents") : FscText::tr("Different contents"));
  auto buttons=new QDialogButtonBox(QDialogButtonBox::Close);
  layout->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  dialog.resize(700,240);
  dialog.exec();
}
}
