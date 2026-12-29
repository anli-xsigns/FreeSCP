#pragma once
#include "translations.h"
#include <QAction>
#include <QApplication>
#include <QDialogButtonBox>
#include <QKeyEvent>
#include <QKeySequenceEdit>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <QHeaderView>

namespace shortcuts {
#ifdef Q_OS_MACOS
inline const QString store="shortcuts/macos";
#else
inline const QString store="shortcuts/linux";
#endif
enum Context { Main, Panel, Editor, Login };
struct Command {
  Context scope=Main;
  QString name;
  QList<QKeySequence> defaults;
  QList<QPointer<QAction>> actions;
};
inline QMap<QString,Command> commands;
inline QVariantMap saved;
inline QList<QKeySequence> keys(QString id,const QVariantMap &map) {
  if (!map.contains(id)) {
    auto defaults=commands.value(id).defaults;
    if (id=="main-back" || id=="main-forward") {
      for (auto it=map.cbegin();it!=map.cend();++it) {
        if (!commands.contains(it.key()) || commands.value(it.key()).scope>Panel) continue;
        defaults.removeAll(QKeySequence::fromString(it.value().toString(),QKeySequence::PortableText));
      }
    }
    return defaults;
  }
  auto k=QKeySequence::fromString(map.value(id).toString(),QKeySequence::PortableText);
  if (k.isEmpty()) return {};
  return {k};
}
inline QString label(QString id,const QVariantMap &map) {
  QStringList result;
  for (auto k : keys(id,map)) result<<k.toString(QKeySequence::NativeText);
  return result.join(", ");
}
// Only advertise the binding. Installing another QAction shortcut here
// would compete with the real command while the popup is open.
inline QString contextLabel(QString title,const QString &id) {
  const auto current=label(id,saved);
  return title.section('\t',0,0).remove('&')+(current.isEmpty()?QString():"\t"+current);
}
inline void define(QString id,Context scope,QString name,QList<QKeySequence> defaults) {
  commands.insert(id,{scope,name,defaults,{}});
}
inline void init() {
  saved=QSettings().value(store).toMap();
  define("deleteSite",Login,FscText::tr("Delete site"),{Qt::SHIFT|Qt::Key_Delete,Qt::ALT|Qt::Key_Delete,
        Qt::SHIFT|Qt::Key_Backspace,Qt::ALT|Qt::Key_Backspace});
  define("save",Editor,FscText::tr("Save"),{QKeySequence::Save});
  define("refresh",Editor,FscText::tr("Reload"),{Qt::CTRL|Qt::Key_R});
  define("find",Editor,FscText::tr("Find"),{QKeySequence::Find});
  define("goto",Editor,FscText::tr("Go to line"),{Qt::CTRL|Qt::Key_G});
  define("forward",Editor,FscText::tr("Find next"),{Qt::Key_F3});
#ifdef Q_OS_MACOS
  define("replace",Editor,FscText::tr("Replace"),{Qt::CTRL|Qt::ALT|Qt::Key_F});
#else
  define("replace",Editor,FscText::tr("Replace"),{Qt::CTRL|Qt::Key_H});
#endif
  define("larger",Editor,FscText::tr("Zoom in"),QKeySequence::keyBindings(QKeySequence::ZoomIn));
  define("smaller",Editor,FscText::tr("Zoom out"),QKeySequence::keyBindings(QKeySequence::ZoomOut));
  define("resetZoom",Editor,FscText::tr("Reset zoom"),{Qt::CTRL|Qt::Key_0});
  define("parent",Panel,FscText::tr("Parent directory"),{Qt::Key_Backspace});
  define("selectAll",Panel,FscText::tr("Select all"),QKeySequence::keyBindings(QKeySequence::SelectAll));
  define("copyFiles",Panel,FscText::tr("Copy to clipboard"),QKeySequence::keyBindings(QKeySequence::Copy));
  define("cutFiles",Panel,FscText::tr("Cut files"),QKeySequence::keyBindings(QKeySequence::Cut));
  define("pasteFiles",Panel,FscText::tr("Paste files"),QKeySequence::keyBindings(QKeySequence::Paste));
}
inline bool matches(QString id,QKeyEvent *event,QKeySequence::StandardKey fallback) {
  if (!saved.contains(id)) return event->matches(fallback);
  return keys(id,saved).contains(QKeySequence(event->keyCombination()));
}
inline void update(const QString &id,QAction *action) {
  action->setShortcuts(keys(id,saved));
  if (commands[id].scope==Editor) {
    auto hint=label(id,saved);
    action->setToolTip(action->text()+(hint.isEmpty()?QString():" ("+hint+")"));
  }
}
inline void attach(QString id,QAction *action) {
  if (!commands.contains(id)) return;
  auto &actions=commands[id].actions;
  actions.removeAll(nullptr);
  actions.append(action);
  update(id,action);
}
inline void bind(QString id,QString name,QAction *action,Context scope=Main) {
  if (!commands.contains(id)) define(id,scope,name,action->shortcuts());
  attach(id,action);
}
inline QString conflict(QString id,const QVariantMap &map) {
  const auto scope=commands[id].scope;
  for (auto k : keys(id,map)) {
    if (k.count()!=1 || k[0].key()==Qt::Key_Tab || k[0].key()==Qt::Key_Backtab ||
        k[0].key()==Qt::Key_Escape || ((k[0].key()==Qt::Key_Return || k[0].key()==Qt::Key_Enter) && k[0].keyboardModifiers()==Qt::NoModifier) ||
        (k[0].keyboardModifiers()==Qt::NoModifier && k[0].key()>=Qt::Key_Exclam &&
         k[0].key()<=Qt::Key_ydiaeresis)) return FscText::tr("Typing or navigation");
    if (scope==Editor || scope==Login) {
      for (auto standard : {QKeySequence::Cut,QKeySequence::Copy,QKeySequence::Paste,QKeySequence::Undo,
                            QKeySequence::Redo,QKeySequence::SelectAll})
        if (QKeySequence::keyBindings(standard).contains(k)) return FscText::tr("Text editing");
    }
    for (auto it=commands.cbegin();it!=commands.cend();++it) {
      if (it.key()==id || (it->scope!=scope && (scope>Panel || it->scope>Panel))) continue;
      if (keys(it.key(),map).contains(k)) return it->name;
    }
  }
  return {};
}

// Only main-window commands are suppressed while typing. Editor and login
// actions are scoped to their own windows or widgets.
inline bool editing(QWidget *w) {
  return w && (qobject_cast<QLineEdit*>(w) || qobject_cast<QPlainTextEdit*>(w) || w->inherits("QTextEdit"));
}
class Guard : public QObject {
  QWidget *mainWindow;
public:
  explicit Guard(QWidget *window) : QObject(window),mainWindow(window) { qApp->installEventFilter(this); }
  bool eventFilter(QObject *target,QEvent *event) override {
    if (event->type()!=QEvent::ShortcutOverride) return false;
    auto *w=qobject_cast<QWidget*>(target);
    if (!w || w->window()!=mainWindow ||
        !editing(w)) return false;
    const auto sequence=QKeySequence(static_cast<QKeyEvent*>(event)->keyCombination());
    for (auto it=commands.cbegin();it!=commands.cend();++it)
      if (it->scope==Main && keys(it.key(),saved).contains(sequence)) { event->accept(); return true; }
    return false;
  }
};

inline void hints(QWidget *window) {
  QMap<QString,QString> names;
  for (auto it=commands.cbegin();it!=commands.cend();++it)
    if (it->scope<=Panel) for (auto k : it->defaults) names[k.toString(QKeySequence::PortableText)]=it.key();
  auto replace=[&](QString text) {
    int tab=text.lastIndexOf('\t');
    int start=tab>=0 ? tab : text.lastIndexOf(" (");
    if (start<0 || (tab<0 && !text.endsWith(')'))) return text;
    auto suffix=tab>=0 ? text.mid(tab+1) : text.mid(start+2,text.size()-start-3);
    auto id=names.value(QKeySequence::fromString(suffix,QKeySequence::PortableText).toString(QKeySequence::PortableText));
    if (id.isEmpty()) return text;
    auto key=label(id,saved);
    return text.left(start)+(key.isEmpty()?QString():tab>=0 ? "\t"+key : " ("+key+")");
  };
  for (auto *a : window->findChildren<QAction*>()) {
    if (a->property("keyCommand").isValid()) {
      auto key=label(a->property("keyCommand").toString(),saved);
      a->setToolTip(a->text()+(key.isEmpty()?QString():" ("+key+")"));
    }
    auto *owner=qobject_cast<QWidget*>(a->parent());
    if (owner && owner->window()!=window && owner->window()->inherits("QMainWindow")) continue;
    if (!a->property("baseMenu").isValid() && a->text().contains('\t')) a->setProperty("baseMenu",a->text());
    if (a->property("baseMenu").isValid()) a->setText(replace(a->property("baseMenu").toString()));
    if (a->property("keyCommand").isValid()) continue;
    if (!a->property("baseHint").isValid() && a->toolTip().contains(" (")) a->setProperty("baseHint",a->toolTip());
    if (a->property("baseHint").isValid()) a->setToolTip(replace(a->property("baseHint").toString()));
  }
  for (auto *b : window->findChildren<QToolButton*>()) {
    if (b->window()!=window || b->defaultAction() || !b->parentWidget()) continue;
    if (!b->property("baseHint").isValid()) b->setProperty("baseHint",b->toolTip());
    b->setToolTip(replace(b->property("baseHint").toString()));
    if (b->parentWidget()->objectName()=="fkeys") {
      if (!b->property("baseLabel").isValid()) b->setProperty("baseLabel",b->text());
      const auto original=b->property("baseLabel").toString();
      auto id=names.value(original.section(' ',0,0));
      if (!id.isEmpty()) b->setText((label(id,saved)+" "+original.section(' ',1)).trimmed());
    }
  }
}

class Settings : public QWidget {
  QTableWidget *table=new QTableWidget;
  QVariantMap draft=saved;
  QStringList ids=commands.keys();
  bool loading=false;
  void set(int row,bool reset) {
    loading=true;
    if (reset) draft.remove(ids[row]);
    else draft[ids[row]]=QString();
    auto *edit=static_cast<QKeySequenceEdit*>(table->cellWidget(row,2));
    edit->setKeySequence(keys(ids[row],draft).value(0));
    edit->setToolTip(label(ids[row],draft));
    loading=false;
  }
public:
  Settings() {
    auto *layout=new QVBoxLayout(this);
    auto *search=new QLineEdit;
    search->setPlaceholderText(FscText::tr("Search commands and shortcuts"));
    search->setObjectName("keySearch");
    layout->addWidget(search);
    table->setObjectName("keyTable");
    table->setColumnCount(3);
    table->setHorizontalHeaderLabels({FscText::tr("Command"),FscText::tr("Context"),FscText::tr("Shortcut")});
    table->setRowCount(ids.size());
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setSelectionMode(QAbstractItemView::SingleSelection);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    const QStringList scopes{FscText::tr("Main window"),FscText::tr("File list"),FscText::tr("Editor"),FscText::tr("Login")};
    for (int i=0;i<ids.size();++i) {
      const auto id=ids[i];
      const auto &command=commands[id];
      table->setItem(i,0,new QTableWidgetItem(command.name));
      table->setItem(i,1,new QTableWidgetItem(scopes.at(command.scope)));
      auto *edit=new QKeySequenceEdit(keys(id,draft).value(0));
      edit->setObjectName("key-"+id);
      edit->setToolTip(label(id,draft));
#if QT_VERSION >= QT_VERSION_CHECK(6,5,0)
      edit->setMaximumSequenceLength(1);
#endif
      table->setCellWidget(i,2,edit);
      connect(edit,&QKeySequenceEdit::keySequenceChanged,this,[this,id,i,edit](QKeySequence sequence) {
        if (loading) return;
        if (sequence==commands[id].defaults.value(0) && !sequence.isEmpty()) draft.remove(id);
        else draft[id]=sequence.toString(QKeySequence::PortableText);
        edit->setToolTip(label(id,draft));
        table->selectRow(i);
      });
    }
    table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    table->resizeRowsToContents();
    table->selectRow(0);
    layout->addWidget(table);
    connect(search,&QLineEdit::textChanged,this,[this](QString text) {
      int first=-1;
      for (int i=0;i<ids.size();++i) {
        auto words=table->item(i,0)->text()+" "+table->item(i,1)->text()+" "+label(ids[i],draft);
        bool match=words.contains(text,Qt::CaseInsensitive);
        table->setRowHidden(i,!match);
        if (first<0 && match) first=i;
      }
      table->setCurrentCell(first,0);
    });
    auto *row=new QHBoxLayout;
    layout->addLayout(row);
    for (auto id : {QString("clearKey"),QString("resetKey"),QString("resetAllKeys")}) {
      auto *button=new QPushButton(id=="clearKey" ? FscText::tr("Clear") :
                                   id=="resetKey" ? FscText::tr("Reset") : FscText::tr("Reset all"));
      button->setObjectName(id);
      row->addWidget(button);
      connect(button,&QPushButton::clicked,this,[this,id] {
        if (id=="resetAllKeys") for (int i=0;i<ids.size();++i) set(i,true);
        else if (table->currentRow()>=0) set(table->currentRow(),id=="resetKey");
      });
    }
  }
  bool validate() {
    for (int i=0;i<ids.size();++i) {
      auto id=ids[i];
      auto error=conflict(id,draft);
      if (!error.isEmpty() && draft.contains(id)) {
        findChild<QLineEdit*>("keySearch")->clear();
        table->selectRow(i);
        QMessageBox::warning(this,FscText::tr("Shortcut conflict"),
          commands[id].name+" — "+label(id,draft)+" — "+error+"\n"+
          FscText::tr("Clear or change the conflicting shortcut before saving."));
        return false;
      }
    }
    return true;
  }
  void save(QWidget *window) {
    saved=draft;
    QSettings().setValue(store,saved);
    for (auto it=commands.cbegin();it!=commands.cend();++it)
      for (auto action : it->actions) if (action) shortcuts::update(it.key(),action);
    hints(window);
  }
};
}
