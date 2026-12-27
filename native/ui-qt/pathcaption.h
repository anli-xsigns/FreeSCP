#pragma once

#include "translations.h"
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QTimer>
#include <QMenu>
#include <QDropEvent>
#include <QToolTip>
#include <QTextDocument>
#include <QToolButton>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <QFontMetricsF>
#include <cmath>
#include <QStackedWidget>
#include <functional>
#include "panellogic.h"
#include "uicommon.h"

// Only internal targets use Shift. File operations remain owned by the transfer job.
namespace folderDrag {
inline Qt::DropAction action(const QDropEvent *event) {
  const auto requested=event->modifiers().testFlag(Qt::ShiftModifier)?Qt::MoveAction:Qt::CopyAction;
  return event->possibleActions().testFlag(requested)?requested:Qt::IgnoreAction;
}
inline void hint(QWidget *widget,QPoint pos,const QString &dest,Qt::DropAction action) {
  const auto label=action==Qt::MoveAction?QStringLiteral("➜ ")+FscText::tr("Move"):
                                          QStringLiteral("+ ")+FscText::tr("Copy");
  QToolTip::showText(widget->mapToGlobal(pos),Qt::convertFromPlainText(label+" → "+dest),widget);
}
}

// Keep each destination with its rectangle. Labels can repeat. Only the current label scrolls.
class PathCaption : public QStackedWidget
{
  struct Part { QRect rect; QString text, path; };
  QWidget * bar = new QWidget;
  QLineEdit * edit = new QLineEdit;
  QString path;
  QList<Part> parts;
  QStringList hidden;
  int hover = -1, dropIndex = -1;
  quint64 dragRevision=0;
  bool tracking=false;
  void clearDrop() {
    tracking=false;
    dropIndex=-1;
    QToolTip::hideText();
    bar->update();
  }
  int offset = 0, limit = 0;
  bool active = false;
  quint64 revision = 0;
  QPointer<QListWidget> matches=new QListWidget(this);
  QTimer delay;
  quint64 request=0;
  QString level;
  QStringList children;
  int begin=0,end=0;
  bool loading=false;
  void dismiss() {
    ++request;
    delay.stop();
    matches->hide();
  }
  void suggest() {
    if (!editing() || !edit->hasFocus() || !onChildren) return;
    if (loading) { delay.start(); return; }
    const auto text=edit->text();
    const int cursor=edit->cursorPosition();
    if (!text.startsWith('/') || cursor<1) return;
    const int start=text.lastIndexOf('/',cursor-1)+1;
    const QString parent=text.left(qMax(1,start-1));
    if (parent!=level) {
      const auto token=request;
      bool ok=false;
      loading=true;
      const auto names=onChildren(parent,ok);
      loading=false;
      if (token!=request || !ok || !editing() || !edit->hasFocus()) return;
      level=parent;
      children=names;
    }
    begin=start;
    end=text.indexOf('/',cursor);
    if (end<0) end=text.size();
    const auto prefix=text.mid(begin,cursor-begin);
    matches->clear();
    for (const auto &name:children)
      if (name.startsWith(prefix,Qt::CaseInsensitive)) matches->addItem(name);
    if (!matches->count()) return;
    matches->setCurrentRow(0);
    matches->setParent(window());
    matches->setGeometry(QRect(edit->mapTo(window(),QPoint(0,edit->height())),
       QSize(edit->width(),matches->sizeHintForRow(0)*qMin(8,matches->count())+6)));
    matches->show();
    matches->raise();
  }
  void completeSegment() {
    if (!matches->currentItem()) return;
    const auto name=matches->currentItem()->text();
    edit->setSelection(begin,end-begin);
    edit->insert(name);
    dismiss();
  }
  static constexpr int arrow = 16;

  void populate(QMenu * menu, const QString & parent, quint64 version) {
    if (version!=revision || !onChildren) return;
    bool ok=false;
    const auto names = onChildren(parent,ok);
    if (version!=revision) return;
    if (!ok || names.isEmpty()) {
      menu->addAction(ok ? FscText::tr("No subfolders") : FscText::tr("Cannot read directory"))->setEnabled(false);
      return;
    }
    for (auto name : names) {
      const auto target = QDir(parent).filePath(name);
      auto * action = menu->addAction(QString(name).replace("&","&&"),this,[this,version,target] {
        if (version==revision) visit(target);
      });
      action->setData(target);
    }
  }


  void hiddenMenu(QPoint position) {
    if (onClicked) onClicked();
    QMenu menu;
    const auto version = revision;
    for (const QString & p : hidden) {
      auto * action = menu.addAction(QString(p).replace("&", "&&"));
      action->setData(p);
      auto * sub = menu.addMenu(FscText::tr("Subfolders of %1").arg(QString(p).replace("&","&&")));
      connect(sub,&QMenu::aboutToShow,this,[this,version,p,sub] {
        sub->clear();
        populate(sub,p,version);
      });
    }
    auto * action = menu.exec(position);
    if (action && version==revision && action->parent()==&menu && action->data().isValid()) visit(action->data().toString());
  }

  // The bar still paints and handles pointer gestures. Native buttons expose
  // the same destinations to keyboard navigation and platform accessibility.
  QList<QToolButton*> segments;
  void syncSegments() {
    while (segments.size()>parts.size()) {
      auto *button=segments.takeLast();
      button->hide();
      button->deleteLater();
    }
    for (int i=0;i<parts.size();++i) {
      if (i==segments.size()) {
        auto *button=new QToolButton(bar);
        button->setAttribute(Qt::WA_TransparentForMouseEvents);
        button->setStyleSheet("QToolButton { background:transparent; border:0; }"
                              "QToolButton:focus { border:2px solid palette(window-text); }");
        button->setFocusPolicy(Qt::TabFocus);
        segments.append(button);
        connect(button,&QToolButton::clicked,this,[this,i,button]{
          if (segments.value(i)!=button) return;
          const auto target=parts[i].path;
          if (target.isEmpty()) hiddenMenu(button->mapToGlobal(button->rect().bottomLeft()));
          else if (i==parts.size()-1) startEdit();
          else visit(target);
        });
      }
      auto *button=segments[i];
      const auto &part=parts[i];
      button->setAccessibleName(part.path.isEmpty()?FscText::tr("Hidden directories"):part.path);
      button->setGeometry(part.rect.intersected(bar->rect()));
      button->setVisible(!button->geometry().isEmpty());
    }
  }

  void layoutPath()
  {
    parts.clear(); hidden.clear(); hover = -1;
    const auto steps = panellogic::pathHierarchy(s8(path));
    const QFontMetricsF fm(bar->font(), bar);
    const int gap = 10, h = bar->height(), w = bar->width();
    int total = 0;
    for (const auto & step : steps) {
      const QString label = u8(step.label);
      const int width = int(std::ceil(fm.horizontalAdvance(label))) + gap + arrow;
      parts.append(Part{QRect(0, 0, width, h), label, u8(step.path)});
      total += width;
    }
    if (total > w && parts.size() > 1) {
      const int more = int(std::ceil(fm.horizontalAdvance("…"))) + gap;
      while (parts.size() > 2 && total + more > w) {
        total -= parts[1].rect.width();
        hidden << parts.takeAt(1).path;
      }
      if (!hidden.isEmpty()) parts.insert(1, Part{QRect(0, 0, more, h), "…", {}});
    }
    int x = 0;
    for (auto &part : parts) {
      part.rect.moveLeft(x);
      x += part.rect.width();
    }
    limit = parts.size()>1 ? qMax(0,x-w) : 0;
    if (limit) parts.last().rect.setRight(w-1);
    offset = qMin(offset,limit);
    syncSegments();
    bar->update();
  }

  void scrollText(int position)
  {
    offset = qBound(0,position,limit);
    bar->update();
  }

  int hit(QPoint pos) const
  {
    for (int i = 0; i < parts.size(); ++i) if (parts[i].rect.contains(pos)) return i;
    return -1;
  }

  void visit(const QString & target)
  {
    if (onClicked) onClicked();
    setCurrentWidget(bar);
    if (onNavigate) onNavigate(target);
  }

  void paste()
  {
    const auto * data = QApplication::clipboard()->mimeData();
    const QString text = data ? data->text() : QString();
    if (!text.startsWith('/') || text.contains('\n') || text.contains('\r') ||
        text.contains(QChar::Null) || (data && data->urls().size() > 1)) {
      if (onError) onError("Paste a single absolute directory path starting with /.");
      return;
    }
    visit(text);
  }

  void context(bool input, QPoint pos)
  {
    QMenu menu;
    if (input) {
      menu.addAction(FscText::tr("Cut"), edit, &QLineEdit::cut)->setEnabled(edit->hasSelectedText());
      menu.addAction(FscText::tr("Copy"), edit, &QLineEdit::copy)->setEnabled(edit->hasSelectedText());
      menu.addAction(FscText::tr("Select All"), edit, &QLineEdit::selectAll);
      menu.addSeparator();
    }
    menu.addAction(FscText::tr("Copy path"), [this] { QApplication::clipboard()->setText(path); });
    menu.addAction(FscText::tr("Paste"), [this] { paste(); });
    menu.exec(pos);
  }

public:
  std::function<void(const QString &)> onNavigate, onError;
  std::function<void()> onClicked;
  std::function<QStringList(const QString &,bool &)> onChildren;
  std::function<bool(const QString &,bool,bool)> dropFolder;
  void invalidate() { if (tracking) clearDrop(); ++revision; dismiss(); level.clear(); children.clear(); }

  explicit PathCaption(QWidget * parent = nullptr) : QStackedWidget(parent)
  {
    matches->setObjectName("folderSuggestions");
    matches->setFocusPolicy(Qt::NoFocus);
    matches->hide();
    delay.setSingleShot(true);
    delay.setInterval(160);
    connect(&delay,&QTimer::timeout,this,[this]{suggest();});
    auto update=[this]{ dismiss(); if (editing()) delay.start(); };
    connect(edit,&QLineEdit::textChanged,this,update);
    connect(edit,&QLineEdit::cursorPositionChanged,this,update);
    connect(matches,&QListWidget::itemClicked,this,[this]{completeSegment();});
    bar->setAcceptDrops(true);
    bar->setMouseTracking(true);
    bar->setFocusPolicy(Qt::StrongFocus);
    bar->installEventFilter(this);
    edit->setAccessibleName(FscText::tr("Directory path"));
    edit->setFrame(false);
    edit->installEventFilter(this);
    addWidget(bar); addWidget(edit);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect(edit, &QLineEdit::returnPressed, this, [this] {
      const QString p = edit->text();
      if (!p.isEmpty()) visit(p); else setCurrentWidget(bar);
    });
  }

  ~PathCaption() override { delete matches.data(); }
  void setPath(const QString & p) { invalidate(); if (path!=p) offset=0; path = p; bar->setToolTip(path); bar->setAccessibleName(path); layoutPath(); }
  void setActive(bool a) { active = a; bar->update(); }
  void startEdit() { edit->setText(path); setCurrentWidget(edit); edit->setFocus(); edit->selectAll(); }
  bool editing() const { return currentWidget() == edit; }
  QSize sizeHint() const override { return QSize(120, edit->sizeHint().height() + 2); }
  QSize minimumSizeHint() const override { return QSize(88, sizeHint().height()); }

protected:
  bool eventFilter(QObject * obj, QEvent * ev) override
  {
    if (obj==bar && ev->type()==QEvent::DragLeave) clearDrop();
    if (obj==bar && (ev->type()==QEvent::DragEnter || ev->type()==QEvent::DragMove || ev->type()==QEvent::Drop)) {
      auto *e=static_cast<QDropEvent*>(ev);
      if (ev->type()==QEvent::DragEnter) { tracking=true; dragRevision=revision; }
      const bool commit=ev->type()==QEvent::Drop;
      const auto pos=e->position().toPoint();
      const int i=hit(pos);
      const auto dest=parts.value(i).path;
      const auto action=folderDrag::action(e);
      if (tracking && dragRevision==revision && !dest.isEmpty() && pos.x()<=parts[i].rect.right()-arrow &&
          action!=Qt::IgnoreAction && dropFolder && dropFolder(dest,action==Qt::MoveAction,commit)) {
        if (dropIndex!=i) {
          dropIndex=i;
          bar->repaint();
        }
        e->setDropAction(action);
        e->accept();
        if (!commit) folderDrag::hint(bar,pos,dest,action);
      } else {
        // Qt sends no moves if the drag enters on a separator and is rejected.
        // Track the gesture without advertising a valid operation there.
        if (ev->type()==QEvent::DragEnter && dropFolder) {
          e->setDropAction(Qt::IgnoreAction);
          e->accept();
        } else e->ignore();
        dropIndex=-1;
        bar->update();
        QToolTip::hideText();
      }
      if (commit) clearDrop();
      return true;
    }
    if (ev->type() == QEvent::ContextMenu) {
      if (onClicked) onClicked();
      context(obj == edit, static_cast<QContextMenuEvent *>(ev)->globalPos());
      return true;
    }
    if (ev->type() == QEvent::ShortcutOverride || ev->type() == QEvent::KeyPress) {
      auto * key = static_cast<QKeyEvent *>(ev);
      if (key->matches(QKeySequence::Paste) || key->matches(QKeySequence::Copy)) {
        key->accept();
        if (ev->type() == QEvent::ShortcutOverride) return true;
        if (key->matches(QKeySequence::Paste)) paste();
        else if (obj == edit) edit->copy();
        else QApplication::clipboard()->setText(path);
        return true;
      }
      if (obj==edit && matches->isVisible() &&
          (key->key()==Qt::Key_Up || key->key()==Qt::Key_Down ||
           key->key()==Qt::Key_Tab || key->key()==Qt::Key_Escape)) {
        key->accept();
        if (ev->type()==QEvent::ShortcutOverride) return true;
        if (key->key()==Qt::Key_Escape) dismiss();
        else if (key->key()==Qt::Key_Tab) completeSegment();
        else matches->setCurrentRow(qBound(0,matches->currentRow()+(key->key()==Qt::Key_Down?1:-1),matches->count()-1));
        return true;
      }
      if (obj == edit && key->key() == Qt::Key_Escape) {
        key->accept();
        if (ev->type() == QEvent::KeyPress) { setCurrentWidget(bar); bar->setFocus(); }
        return true;
      }
    }
    if (obj == edit) {
      if (ev->type()==QEvent::FocusOut || ev->type()==QEvent::Hide) dismiss();
      if (ev->type() == QEvent::FocusOut &&
          static_cast<QFocusEvent *>(ev)->reason() != Qt::PopupFocusReason) setCurrentWidget(bar);
      return false;
    }
    if (ev->type() == QEvent::Resize || ev->type() == QEvent::FontChange) layoutPath();
    if (limit && ev->type()==QEvent::Wheel) {
      auto *wheel=static_cast<QWheelEvent*>(ev);
      const auto pixels=wheel->pixelDelta();
      const auto angle=wheel->angleDelta();
      auto mainAxis=[](QPoint delta){ return delta.x() ? delta.x() : delta.y(); };
      const int distance=pixels.isNull() ? mainAxis(angle)*bar->fontMetrics().height()/60 : mainAxis(pixels);
      scrollText(offset-distance);
      wheel->accept();
      return true;
    }
    if (limit && ev->type()==QEvent::KeyPress) {
      auto *key=static_cast<QKeyEvent*>(ev);
      if (key->modifiers()==Qt::NoModifier) {
        switch (key->key()) {
          case Qt::Key_Left: scrollText(offset-bar->fontMetrics().height()); return true;
          case Qt::Key_Right: scrollText(offset+bar->fontMetrics().height()); return true;
          case Qt::Key_Home: scrollText(0); return true;
          case Qt::Key_End: scrollText(limit); return true;
          default: break;
        }
      }
    }
    if (ev->type() == QEvent::Paint) {
      QPainter painter(bar);
      painter.fillRect(bar->rect(), palette().brush(active ? QPalette::Highlight : QPalette::Mid));
      painter.setPen(palette().color(active ? QPalette::HighlightedText : QPalette::WindowText));
      for (int i = 0; i < parts.size(); ++i) {
        const auto & p = parts[i];
        if (i==dropIndex) painter.drawRect(p.rect.adjusted(1,1,-arrow,-2));
        auto f = bar->font(); f.setUnderline(i == hover); painter.setFont(f);
        auto label = p.rect;
        if (!p.path.isEmpty()) {
          label.adjust(0,0,-arrow,0);
          painter.drawText(p.rect.adjusted(p.rect.width()-arrow,0,0,0),Qt::AlignCenter,"›");
        }
        painter.save();
        painter.setClipRect(label);
        if (limit && i==parts.size()-1) {
          auto full=label.adjusted(-offset,0,limit-offset,0);
          painter.drawText(full,Qt::AlignCenter | Qt::TextSingleLine,p.text);
          // A position indicator stays entirely within the scrollable label.
          const int thumb=qMax(2,label.width()*label.width()/qMax(1,full.width()));
          const int x=label.left()+qRound(double(offset)*(label.width()-thumb)/limit);
          painter.fillRect(x,label.bottom()-1,thumb,2,painter.pen().color());
        } else painter.drawText(label, Qt::AlignCenter | Qt::TextSingleLine, p.text);
        painter.restore();
      }
      return true;
    }
    if (ev->type() == QEvent::MouseMove || ev->type() == QEvent::Leave) {
      hover = ev->type() == QEvent::Leave ? -1 : hit(static_cast<QMouseEvent *>(ev)->position().toPoint());
      const bool link = hover>=0 && (hover<parts.size()-1 ||
        static_cast<QMouseEvent *>(ev)->position().toPoint().x()>parts[hover].rect.right()-arrow);
      bar->setCursor(link ? Qt::PointingHandCursor : Qt::IBeamCursor);
      bar->update();
    }
    if (ev->type() == QEvent::MouseButtonRelease) {
      auto * mouse = static_cast<QMouseEvent *>(ev);
      if (mouse->button() != Qt::LeftButton) return false;
      const int i = hit(mouse->position().toPoint());
      const int x=mouse->position().toPoint().x();
      if (i==0 && path!="/" && x<=parts.first().rect.right()-arrow) {
        visit("/");
      } else if (i>=0 && !parts[i].path.isEmpty() && x>parts[i].rect.right()-arrow) {
        const auto version = revision;
        const auto parent = parts[i].path;
        if (onClicked) onClicked();
        auto * menu = new QMenu(this);
        menu->setAttribute(Qt::WA_DeleteOnClose);
        populate(menu,parent,version);
        if (revision==version) menu->popup(mouse->globalPosition().toPoint());
        else menu->deleteLater();
      }
      else if (i < 0 || i == parts.size()-1) { if (onClicked) onClicked(); startEdit(); }
      else if (parts[i].path.isEmpty()) {
        hiddenMenu(mouse->globalPosition().toPoint());
      } else { const QString p = parts[i].path; visit(p); }
      return true;
    }
    return false;
  }
};
