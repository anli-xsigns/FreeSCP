#pragma once
#include "filepanel.h"
#include <QDialog>
#include <QScopeGuard>
#include <QTimer>
#include <QStackedWidget>
#include <QCheckBox>
#include <QPushButton>

// A modeless pair keeps its own panels and navigation history. The normal
// Commander commands and the foreground session never act on the other pane.
class ServerPair : public QDialog {
public:
  struct Endpoint { int id; QString label, path, scope; };
  using Resolve = std::function<int(int)>;
  using Copy = std::function<void(FilePanel *, const QStringList &, int, int, const QString &, bool,FilePanel::DropCheck)>;

  ServerPair(QWidget * parent, const QList<Endpoint> & endpoints, Resolve resolve, Copy copy)
    : QDialog(parent), resolve(std::move(resolve)), copy(std::move(copy)) {
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(FscText::tr("Two remote folders"));
    resize(1100, 620);
    auto * layout = new QVBoxLayout(this);
    auto * row = new QHBoxLayout;
    layout->addLayout(row, 1);
    for (int i : {0, 1}) {
      auto * column = new QVBoxLayout;
      row->addLayout(column, 1);
      lists[i] = new QComboBox;
      lists[i]->setObjectName(i ? "rightServer" : "leftServer");
      for (const auto & endpoint : endpoints) {
        lists[i]->addItem(endpoint.label, endpoint.id);
        initial.insert(endpoint.id, endpoint.path);
        scopes.insert(endpoint.id, endpoint.scope);
      }
      lists[i]->setCurrentIndex(i);
      column->addWidget(lists[i]);
      stacks[i] = new QStackedWidget;
      column->addWidget(stacks[i]);
    }
    message = new QLabel;
    message->setTextFormat(Qt::PlainText);
    layout->addWidget(message);
    auto * footer = new QHBoxLayout;
    layout->addLayout(footer);
    sync = new QCheckBox(FscText::tr("Synchronized browsing"));
    footer->addWidget(sync);
    footer->addStretch();
    auto *diff = new QPushButton(FscText::tr("Compare files…"));
    diff->setAutoDefault(false);
    connect(diff,&QPushButton::clicked,this,[this]{ if (compareFiles) compareFiles(); });
    footer->addWidget(diff);
    auto * compare = new QPushButton(FscText::tr("Synchronize…"));
    compare->setAutoDefault(false);
    connect(compare, &QPushButton::clicked, this, [this] {
      if (synchronize && id(0) != id(1) && this->resolve(id(0)) >= 0 && this->resolve(id(1)) >= 0)
        synchronize();
    });
    footer->addWidget(compare);
    auto * move = new QPushButton(FscText::tr("Move (F6)…"));
    move->setAutoDefault(false);
    move->setShortcut(Qt::Key_F6);
    connect(move, &QPushButton::clicked, this, [this] { transfer(active, true); });
    footer->addWidget(move);
    auto * close = new QPushButton(FscText::tr("Return to local view"));
    close->setAutoDefault(false);
    footer->addWidget(close);
    connect(close, &QPushButton::clicked, this, &QDialog::close);
    for (int i : {0,1}) {
      select(i);
      connect(lists[i], &QComboBox::currentIndexChanged, this, [this,i] { select(i); });
    }
    auto * action = new QAction(this);
    action->setShortcut(Qt::Key_F5);
    addAction(action);
    connect(action, &QAction::triggered, this, [this] { transfer(active); });
    auto * timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, [this] {
      if (gTransferRunning.load() || engine::insideEngine()) return;
      for (int i : {0,1}) {
        const bool online = this->resolve(id(i)) >= 0;
        panel(i)->setEnabled(online);
        if (!online) message->setText(FscText::tr("Connection unavailable. Choose another server or return to local view."));
      }
      if (refreshNeeded) {
        refreshNeeded = false;
        for (int i : {0,1}) if (panel(i)->isEnabled()) panel(i)->refresh();
      }
    });
    timer->start(500);
    panel(0)->view()->setFocus();
  }
  std::function<void()> synchronize, compareFiles;
  FilePanel * panel(int side) const { return static_cast<FilePanel *>(stacks[side]->currentWidget()); }
  int id(int side) const { return lists[side]->currentData().toInt(); }

private:
  Resolve resolve;
  Copy copy;
  QComboBox * lists[2];
  QStackedWidget * stacks[2];
  QMap<int, FilePanel *> panels[2];
  QMap<int, QString> initial,scopes;
  QLabel * message;
  QCheckBox * sync;
  int active = 0;
  bool refreshNeeded = false;

  void transfer(int i, bool moving = false) {
    if (gTransferRunning.load() || resolve(id(i)) < 0 || resolve(id(1-i)) < 0 || id(i) == id(1-i)) {
      message->setText(FscText::tr("Choose two available connections and wait for the current transfer."));
      return;
    }
    auto * from = panel(i);
    copy(from, from->selectedItems(), id(1-i), id(i), panel(1-i)->path(), moving,{});
    refreshNeeded = gTransferRunning.load();
  }
  void select(int i) {
    const int session = id(i);
    if (panels[i].contains(session)) {
      stacks[i]->setCurrentWidget(panels[i][session]);
      return;
    }
    auto * p = new FilePanel(nullptr, true);
    panels[i].insert(session, p);
    stacks[i]->addWidget(p);
    stacks[i]->setCurrentWidget(p);
    p->spaceSession = session;
    p->setRemote(lists[i]->currentText(),scopes.value(session));
    p->setTransferCaption(FscText::tr("Copy (F5)"), "copy");
    p->sessionList = [this,session](const QString & path, std::string * error) {
      const auto owner = resolve(session);
      if (owner < 0 || engine::insideEngine() || (gTransferRunning.load() && !queueNavigation)) {
        if (error) *error = "Session unavailable";
        return std::vector<engine::DirEntry>{};
      }
      const auto previous = engine::activeSession();
      if (owner != previous) engine::switchSession(owner);
      const auto restore = qScopeGuard([&] { if (owner != previous) engine::switchSession(previous); });
      if (engine::activeSessionId() != session) {
        if (error) *error = "Session unavailable";
        return std::vector<engine::DirEntry>{};
      }
      const auto cwd = engine::remoteCurrentDir();
      auto entries = engine::listRemoteDir(s8(path), error);
      if (!cwd.empty() && engine::remoteCurrentDir() != cwd) engine::listRemoteDir(cwd);
      return entries;
    };
    p->onListError = [this](const QString & error) { message->setText(error); };
    p->onActivated = [this,i] {
      active = i;
      for (int side : {0,1}) if (panel(side)) panel(side)->setActive(i == side);
    };
    p->onHome = [this,p,session] { p->navigate(initial.value(session)); };
    p->onSwitchPanel = [this,i] { panel(1-i)->view()->setFocus(); };
    p->onCommand = [this,i](const QString & cmd) { if (cmd == "transfer") transfer(i); };
    p->dropAt=[this,i,p](FilePanel *source,QStringList names,QString dest,bool move,FilePanel::DropCheck valid) {
      if (source!=panel(1-i) || p!=panel(i) || resolve(id(i))<0 || resolve(id(1-i))<0) return;
      copy(source,names,id(i),id(1-i),dest,move,valid);
      refreshNeeded=gTransferRunning.load();
    };
    p->onDropFiles = [this,i](FilePanel * source, const QStringList & names) {
      if (source != panel(1-i)) return;
      source->selectNames(names);
      transfer(1-i);
    };
    p->onEnterDir = [this,i](const QString & name) { if (sync->isChecked()) panel(1-i)->enterSubdir(name); };
    p->onLeaveDir = [this,i] { if (sync->isChecked()) panel(1-i)->upOne(); };
    p->navigate(initial.value(session));
  }
};
