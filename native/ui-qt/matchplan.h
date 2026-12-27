#pragma once
#include "translations.h"
#include <QProgressDialog>
#include <QRegularExpression>
#include <QThreadPool>
#include <QThread>
#include <QApplication>
#include <atomic>
#include <memory>

namespace matchPlan {
struct Hit {int start,length;QString value;};
struct Result {
  QList<Hit> hits;
  QString error;
  bool cancelled=false;
};
struct Pattern {
  QRegularExpression re;
  QString error;
  struct Part {int index;QString literal;};
  QList<Part> parts;
  bool regex;
  Pattern(QString term,QString replacement,bool mode,bool sensitive):regex(mode) {
    auto options=QRegularExpression::PatternOptions(QRegularExpression::UseUnicodePropertiesOption|QRegularExpression::MultilineOption);
    if (!sensitive) options|=QRegularExpression::CaseInsensitiveOption;
    re=QRegularExpression(mode?term:QRegularExpression::escape(term),options);
    if (!re.isValid()) {
      error=FscText::tr("Pattern error at %1: %2").arg(re.patternErrorOffset()+1).arg(re.errorString());
      return;
    }
    if (!mode) {parts.append({-1,replacement});return;}
    QString literal;
    for (int i=0;i<replacement.size();++i) {
      if (replacement[i]!='$') {literal+=replacement[i];continue;}
      if (i+1<replacement.size() && replacement[i+1]=='$') {literal+='$';++i;continue;}
      int begin=i+1;
      while (i+1<replacement.size() && replacement[i+1].isDigit()) ++i;
      bool ok=false;
      auto index=replacement.mid(begin,i-begin+1).toInt(&ok);
      if (!ok || index<0 || index>re.captureCount()) {
        error=FscText::tr("Invalid group at %1. Use $1 for a group and $$ for a dollar.").arg(begin);return;
      }
      if (!literal.isEmpty()) parts.append({-1,literal});
      literal.clear();parts.append(Part{index,QString()});
    }
    if (!literal.isEmpty()) parts.append({-1,literal});
  }
  Result collect(const QString &text,int cap,const std::atomic<bool> &stop) const {
    Result out;
    out.error=error;
    if (!error.isEmpty()) return out;
    auto matches=re.globalMatch(text);
    qint64 size=0;
    while (!stop && matches.hasNext()) {
      auto m=matches.next();
      if (out.hits.size()>=cap) {out.error=FscText::tr("Too many matches. Narrow the search.");break;}
      QString value;
      for (const auto &p:parts) {
        auto fragment=p.index<0?p.literal:m.captured(p.index);
        size+=fragment.size();
        if (size>32*1024*1024) {
          out.error=FscText::tr("Replacement text is too large.");return out;
        }
        value+=fragment;
      }
      out.hits.append({int(m.capturedStart()),int(m.capturedLength()),value});
    }
    if (!matches.isValid()) out.error=FscText::tr("Pattern matching stopped. Simplify the pattern.");
    return out;
  }
  Result run(QString text,int cap,QProgressDialog &progress) const {
    struct State {std::atomic<bool> stop{false},done{false};Result result;};
    auto state=std::make_shared<State>();
    if (progress.wasCanceled()) return {{},{},true};
    if (!regex && text.size()<65536) return collect(text,cap,state->stop);
    // A cancelled regex may still be inside PCRE. Only immutable copies are
    // retained by that worker. It cannot reach a document or apply changes.
    static QThreadPool pool;
    pool.setMaxThreadCount(2);
    pool.start([pattern=*this,text,state,cap]{
      if (!state->stop) state->result=pattern.collect(text,cap,state->stop);
      state->done=true;
    });
    while (!state->done) {
      QApplication::processEvents();
      if (progress.wasCanceled()) {state->stop=true;return {{},{},true};}
      QThread::msleep(1);
    }
    return state->result;
  }
};
}
