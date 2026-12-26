#pragma once
#include "shortcuts.h"
#include <QDialog>
#include <QListWidget>
#include <QLineEdit>
#include <QVBoxLayout>

namespace quicksearch {
enum Kind { Site, Command, Setting };
struct Hit {
  Kind kind;
  QString id,title;
  QPointer<QAction> action;
};

// Static labels only. Constructing Preferences here would read private
// configuration, including editor command lines and credential state.
inline QList<Hit> settings() {
  return {
    {Setting,"language",FscText::tr("Language"),{}},
    {Setting,"showHidden",FscText::tr("Show hidden files"),{}},
    {Setting,"confirmDelete",FscText::tr("Confirm file deletion"),{}},
    {Setting,"confirmOverwrite",FscText::tr("Confirm overwrites"),{}},
    {Setting,"restoreSession",FscText::tr("Restore open tabs at startup (local tabs and saved connections)"),{}},
    {Setting,"updateCheck",FscText::tr("Check for new &versions at startup"),{}},
    {Setting,"updateChannel",FscText::tr("Update channel"),{}},
    {Setting,"installUpdates",FscText::tr("Install verified fork updates on safe exit"),{}},
    {Setting,"transferDefaults",FscText::tr("Transfer settings…"),{}},
    {Setting,"reopenInactiveTabs",FscText::tr("Reconnect inactive tabs"),{}},
    {Setting,"reopenAutoCheck",FscText::tr("&Automatically reconnect session, if it breaks during transfer"),{}},
    {Setting,"reopenAutoIdleCheck",FscText::tr("Automatically reconnect session, if it breaks &while idle"),{}},
    {Setting,"reopenAutoStallCheck",FscText::tr("Automatically reconnect session, if it &stalls"),{}},
    {Setting,"appearance",FscText::tr("Appearance"),{}},
    {Setting,"alternateRows",FscText::tr("Alternating row colors"),{}},
    {Setting,"compareTime",FscText::tr("Compare by &time (mark the newer file)"),{}},
    {Setting,"compareSize",FscText::tr("Compare by &size (mark files whose sizes differ)"),{}},
    {Setting,"editorList",FscText::tr("Editors"),{}},
    {Setting,"keySearch",FscText::tr("Keyboard shortcuts"),{}},
    {Setting,"masterButton",FscText::tr("Master password"),{}},
#ifdef Q_OS_MACOS
    {Setting,"macMenu",FscText::tr("Show FreeSCP in the menu bar"),{}},
    {Setting,"stayRunning",FscText::tr("Keep FreeSCP running when the main window closes"),{}},
    {Setting,"macDockProgress",FscText::tr("Show transfer progress in the Dock"),{}},
    {Setting,"finderIcons",FscText::tr("Show individual Finder icons for local files"),{}},
    {Setting,"thumbnails",FscText::tr("Show local PNG and JPEG thumbnails"),{}},
#endif
  };
}

inline bool available(const Hit &hit) {
  return hit.kind!=Command || (hit.action && hit.action->isEnabled() && hit.action->isVisible());
}

inline void bind(QAction *action) {
  const QString id="quickSearch";
  const QKeySequence key(Qt::CTRL|Qt::Key_K);
  shortcuts::define(id,shortcuts::Main,action->text(),{key});
  // Do not displace a previously customized command on first launch.
  if (!shortcuts::conflict(id,shortcuts::saved).isEmpty()) {
    shortcuts::commands[id].defaults.clear();
    shortcuts::saved.remove(id);
  }
  shortcuts::attach(id,action);
}

class Dialog final : public QDialog {
  QLineEdit *query=new QLineEdit;
  QListWidget *list=new QListWidget;
  QList<Hit> hits;
  void moveBy(int delta) {
    for (int i=list->currentRow()+delta;i>=0 && i<list->count();i+=delta)
      if (list->item(i)->flags() & Qt::ItemIsSelectable) {
        list->setCurrentRow(i);
        return;
      }
  }
  bool eventFilter(QObject *obj,QEvent *event) override {
    if (obj==query && event->type()==QEvent::KeyPress) {
      const auto key=static_cast<QKeyEvent*>(event)->key();
      if (key==Qt::Key_Down || key==Qt::Key_Up) {
        moveBy(key==Qt::Key_Down?1:-1);
        return true;
      }
    }
    return QDialog::eventFilter(obj,event);
  }
  void filter() {
    list->clear();
    const auto needle=query->text().trimmed();
    const QStringList groups{FscText::tr("Connections"),FscText::tr("Commands"),FscText::tr("Settings")};
    int last=-1;
    for (int i=0;i<hits.size();++i) {
      const auto &hit=hits[i];
      if (!hit.title.contains(needle,Qt::CaseInsensitive) || !available(hit)) continue;
      if (last!=hit.kind) {
        last=hit.kind;
        auto *header=new QListWidgetItem(groups[last],list);
        auto font=header->font();
        font.setBold(true);
        header->setFont(font);
        header->setFlags(Qt::ItemIsEnabled);
      }
      auto *item=new QListWidgetItem(hit.title,list);
      item->setData(Qt::UserRole,i);
      item->setToolTip(hit.title);
    }
    moveBy(1);
  }
public:
  explicit Dialog(QWidget *parent,QList<Hit> sites):QDialog(parent),hits(std::move(sites)) {
    setObjectName("quickSearch");
    setWindowTitle(FscText::tr("Search connections, commands and settings"));
    query->setAccessibleName(windowTitle());
    query->setPlaceholderText(windowTitle());
    query->installEventFilter(this);
    list->setAccessibleName(FscText::tr("Search results"));
    auto *layout=new QVBoxLayout(this);
    layout->addWidget(query);
    layout->addWidget(list);
    for (auto i=shortcuts::commands.cbegin();i!=shortcuts::commands.cend();++i) {
      if (i->scope!=shortcuts::Main || i.key()=="quickSearch") continue;
      for (auto action:i->actions) if (action) {
        hits.append({Command,i.key(),shortcuts::contextLabel(i->name,i.key()),action});
        break;
      }
    }
    hits.append(settings());
    for (auto &hit:hits) if (hit.kind==Setting) hit.title.remove('&');
    auto choose=[this]{
      const auto *item=list->currentItem();
      if (!item || !item->data(Qt::UserRole).isValid()) return;
      const auto hit=hits.at(item->data(Qt::UserRole).toInt());
      if (!available(hit)) return;
      chosen=hit;
      accept();
    };
    connect(query,&QLineEdit::textChanged,this,[this]{filter();});
    connect(query,&QLineEdit::returnPressed,this,choose);
    connect(list,&QListWidget::itemActivated,this,choose);
    resize(620,430);
    filter();
    query->setFocus();
  }
  Hit chosen{};
};
}
