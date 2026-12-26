#pragma once

// Remember the last matched pair while the user explores a missing subtree.
class SyncBrowse : public QWidget {
  QAction *enabled;
  FilePanel *source=nullptr,*target=nullptr;
  QString from,to,expected,child;
  int generation=0;
  bool busy=false;

  void mirror(FilePanel *a,FilePanel *b,const QString &name) {
    if (!enabled->isChecked() || busy) return;
    if (source) {
      if (target->path()==to && source->path()==from) reset();
      else if (target->path()==expected && source->path()==sourceGoal()) reset();
      else if (target->path()==to && source->path()==sourceGoal()) attempt(false);
      else create->setEnabled(false);
      return;
    }
    source=a;
    target=b;
    child=name;
    from=name.isEmpty()?a->path():u8(engine::parentDir(s8(a->path())));
    to=b->path();
    expected=name.isEmpty()?u8(engine::parentDir(s8(to))):u8(engine::joinPath(s8(to),s8(name)));
    attempt(false);
  }

  QString sourceGoal() const {
    return child.isEmpty()?from:u8(engine::joinPath(s8(from),s8(child)));
  }
  void pause(const QString &reason,bool missing=false) {
    status->setText(FscText::tr("Synchronized browsing paused. Expected %1 — %2").arg(expected,reason));
    create->setEnabled(missing);
    show();
  }
  void attempt(bool make) {
    if (!source || busy) return;
    QScopedValueRollback<bool> guard(busy,true);
    const int ticket=generation;
    const auto ready=[&] {return ticket==generation && source->path()==sourceGoal() &&
                                target->path()==to && !gTransferRunning.load();};
    if (!ready()) return pause(FscText::tr("Return to the original pair or choose a new pair."));
    QString problem;
    const auto unavailable=FscText::tr("Cannot access directory or connection.");
    if (!child.isEmpty()) {
      // Re-read the parent, including filtered entries. An unreadable parent is never empty.
      if (!target->navigate(to,&problem)) {
        if (ticket==generation) pause(unavailable+" "+problem);
        return;
      }
      if (!ready()) return;
      bool found=false;
      for (const auto &e:target->unfilteredEntries()) if (u8(e.name)==child) {
        if (!e.isDir) return pause(FscText::tr("A file already exists at this path."));
        found=true;
        break;
      }
      if (!found) {
        if (!make) return pause(FscText::tr("Directory missing."),true);
        if (child=="." || child==".." || child.contains('/') || child.contains('\\'))
          return pause(unavailable);
        std::string error;
        bool ok=target->isRemote() ?
          (!target->sessionList && engine::remoteCurrentDir()==s8(to) && engine::remoteMakeDir(s8(child),&error)) :
          engine::localMakeDir(s8(to),s8(child),&error);
        if (!ready()) return;
        if (!ok) return pause(unavailable+" "+u8(error));
      }
    }
    const bool ok=target->navigate(expected,&problem);
    if (ticket!=generation) return;
    if (ok) reset();
    else pause(unavailable+" "+problem);
  }
public:
  QLabel *status=new QLabel;
  QPushButton *create=new QPushButton(FscText::tr("Create directory…"));
  QPushButton *retry=new QPushButton(FscText::tr("Retry"));
  QPushButton *stop=new QPushButton(FscText::tr("Stop synchronized browsing"));
  void reset() {
    ++generation;
    source=target=nullptr;
    hide();
  }
  SyncBrowse(FilePanel *left,FilePanel *right,QAction *action,QWidget *parent)
    :QWidget(parent),enabled(action) {
    auto *row=new QHBoxLayout(this);
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    row->addWidget(status,1);
    for (auto *b:{create,retry,stop}) row->addWidget(b);
    reset();
    connect(action,&QAction::toggled,this,[this]{reset();});
    connect(stop,&QPushButton::clicked,this,[this]{enabled->setChecked(false);});
    connect(retry,&QPushButton::clicked,this,[this]{attempt(false);});
    connect(create,&QPushButton::clicked,this,[this] {
      const int ticket=generation;
      QMessageBox ask(QMessageBox::Question,FscText::tr("Create directory"),
                      FscText::tr("Create directory %1?").arg(expected),
                      QMessageBox::Yes|QMessageBox::No,this);
      ask.setTextFormat(Qt::PlainText);
      ask.setDefaultButton(QMessageBox::No);
      if (ask.exec()==QMessageBox::Yes && ticket==generation) attempt(true);
    });
    for (auto *a:{left,right}) {
      auto *b=a==left?right:left;
      a->onEnterDir=[this,a,b](const QString &n){mirror(a,b,n);};
      a->onLeaveDir=[this,a,b]{mirror(a,b,{});};
    }
  }
};
