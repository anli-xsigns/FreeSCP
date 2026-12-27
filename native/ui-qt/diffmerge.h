#pragma once
#include "writeguard.h"
#include "diffview.h"
#include "editor.h"
#include "editguard.h"
#include "fileversions.h"
#include "textdiff.h"
#include <QDialog>
#include <QMessageBox>
#include <memory>

namespace diffmerge {
using Lines=std::vector<std::string>;
struct Document {
  DiffSide side;
  QByteArray baseline;
  std::unique_ptr<EditorWindow> editor;
  Lines lines, saved;
  bool trailing=false;

  bool load(QWidget *parent,const DiffSide &input,const QByteArray &raw) {
    side=input;
    baseline=editguard::digest(raw);
    QString reason;
    editor.reset(EditorWindow::create(parent,input.title,raw,&reason));
    if (!editor) return false;
    auto text=editor->text();
    trailing=text.endsWith('\n');
    lines=saved=textdiff::splitLines(text.toStdString());
    return true;
  }
  bool dirty() const {return lines!=saved;}
  bool save(QWidget *parent) {
    if (!dirty()) return true;
    if (!side.writable) return false;
    auto prior=engine::activeSession();
    auto restore=qScopeGuard([&]{ if (side.session && prior>=0) engine::switchSession(prior); });
    if (side.session) {
      const auto index=engine::sessionIndex(side.session);
      if (index<0 || !engine::connectedSession(index)) {
        appMessage(parent,FscText::tr("Save"),FscText::tr("The original connection is unavailable."));
        return false;
      }
      engine::switchSession(index);
      if (engine::activeSessionId()!=side.session) return false;
    }
    QStringList text;
    for (const auto &line:lines) text.append(QString::fromStdString(line));
    editor->setText(text.join("\n")+(trailing && !lines.empty() ? "\n" : ""));
    editor->onSave=[&](const QByteArray &out) {
      QByteArray expected;
      const auto action=editguard::decide(parent,side.target,side.session,baseline,expected,false);
      if (action==editguard::Action::Copy) editguard::preserve(parent,side.target,&out);
      if (action!=editguard::Action::Write) return false;
      if (!writeGuard::allow(side.session!=0,side.target.toStdString())) return false;
      versions::Backup backup(side.session!=0);
      if (!backup.take(side.target,expected)) {
        appMessage(parent,FscText::tr("Save"),FscText::tr("Could not verify backup. Destination unchanged."));
        return false;
      }
      QTemporaryDir temp;
      if (side.session && !temp.isValid()) return false;
      const auto path=side.session ? temp.filePath(QFileInfo(side.target).fileName()) : side.target;
      QSaveFile file(path);
      if (!file.open(QIODevice::WriteOnly) || file.write(out)!=out.size() ||
          (!side.session && editguard::version(path,false)!=expected) || !file.commit()) {
        appMessage(parent,FscText::tr("Save"),FscText::tr("Write failed or destination changed."));
        return false;
      }
      std::string error;
      if (side.session && (engine::activeSessionId()!=side.session ||
          !editguard::upload(path,side.target,expected,error))) {
        appMessage(parent,FscText::tr("Save"),FscText::tr("Upload failed.")+" "+QString::fromStdString(error));
        return false;
      }
      backup.finish();
      baseline=editguard::digest(out);
      return true;
    };
    const bool ok=editor->save();
    editor->onSave={};
    if (ok) saved=lines;
    return ok;
  }
};

struct Change {
  int side;
  int offset;
  Lines before,after;
  void apply(Document *docs,bool forward) const {
    auto &dest=docs[side].lines;
    const auto &from=forward ? before : after;
    const auto &to=forward ? after : before;
    auto at=dest.begin()+offset;
    at=dest.erase(at,at+from.size());
    dest.insert(at,to.begin(),to.end());
  }
};

class Dialog : public QDialog {
public:
  using QDialog::QDialog;
  Document docs[2];
  void done(int result) override {
    for (int i : {0,1}) if (docs[i].dirty()) {
      const auto answer=QMessageBox::question(this,FscText::tr("Compare Files"),
        FscText::tr("Save changes to %1?").arg(docs[i].side.title),
        QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,QMessageBox::Cancel);
      if (answer==QMessageBox::Cancel || (answer==QMessageBox::Save && !docs[i].save(this))) return;
    }
    QDialog::done(result);
  }
};
}
