#pragma once

#include "translations.h"
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMenu>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QStackedWidget>
#include <functional>
#include "panellogic.h"
#include "uicommon.h"

// Keep each destination with its rectangle. Labels can repeat or be elided.
class PathCaption : public QStackedWidget
{
  struct Part { QRect rect; QString text, path; };
  QWidget * bar = new QWidget;
  QLineEdit * edit = new QLineEdit;
  QString path;
  QList<Part> parts;
  QStringList hidden;
  int hover = -1;
  bool active = false;

  void layoutPath()
  {
    parts.clear(); hidden.clear(); hover = -1;
    const auto steps = panellogic::pathHierarchy(s8(path));
    const QFontMetrics fm(bar->font());
    const int gap = 10, h = bar->height(), w = bar->width();
    int total = 0;
    for (const auto & step : steps) {
      const QString label = u8(step.label);
      const int width = fm.horizontalAdvance(label) + gap;
      parts.append(Part{QRect(0, 0, width, h), label, u8(step.path)});
      total += width;
    }
    if (total > w && parts.size() > 1) {
      const int more = fm.horizontalAdvance("…") + gap;
      while (parts.size() > 2 && total + more > w) {
        total -= parts[1].rect.width();
        hidden << parts.takeAt(1).path;
      }
      if (!hidden.isEmpty()) parts.insert(1, Part{QRect(0, 0, more, h), "…", {}});
    }
    int x = 0;
    for (auto & part : parts) {
      part.rect.moveLeft(x);
      if (&part == &parts.last()) {
        part.rect.setWidth(qMin(part.rect.width(), qMax(gap, w - x)));
        part.text = fm.elidedText(part.text, Qt::ElideMiddle, part.rect.width() - gap);
      }
      x += part.rect.width();
    }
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

  explicit PathCaption(QWidget * parent = nullptr) : QStackedWidget(parent)
  {
    bar->setMouseTracking(true);
    bar->setFocusPolicy(Qt::StrongFocus);
    bar->installEventFilter(this);
    edit->setFrame(false);
    edit->installEventFilter(this);
    addWidget(bar); addWidget(edit);
    setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    connect(edit, &QLineEdit::returnPressed, this, [this] {
      const QString p = edit->text();
      if (!p.isEmpty()) visit(p); else setCurrentWidget(bar);
    });
  }

  void setPath(const QString & p) { path = p; bar->setToolTip(path); layoutPath(); }
  void setActive(bool a) { active = a; bar->update(); }
  void startEdit() { edit->setText(path); setCurrentWidget(edit); edit->setFocus(); edit->selectAll(); }
  bool editing() const { return currentWidget() == edit; }
  QSize sizeHint() const override { return QSize(120, edit->sizeHint().height() + 2); }
  QSize minimumSizeHint() const override { return QSize(88, sizeHint().height()); }

protected:
  bool eventFilter(QObject * obj, QEvent * ev) override
  {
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
      if (obj == edit && key->key() == Qt::Key_Escape) {
        key->accept();
        if (ev->type() == QEvent::KeyPress) { setCurrentWidget(bar); bar->setFocus(); }
        return true;
      }
    }
    if (obj == edit) {
      if (ev->type() == QEvent::FocusOut &&
          static_cast<QFocusEvent *>(ev)->reason() != Qt::PopupFocusReason) setCurrentWidget(bar);
      return false;
    }
    if (ev->type() == QEvent::Resize || ev->type() == QEvent::FontChange) layoutPath();
    if (ev->type() == QEvent::Paint) {
      QPainter painter(bar);
      painter.fillRect(bar->rect(), palette().brush(active ? QPalette::Highlight : QPalette::Mid));
      painter.setPen(palette().color(active ? QPalette::HighlightedText : QPalette::WindowText));
      for (int i = 0; i < parts.size(); ++i) {
        const auto & p = parts[i];
        auto f = bar->font(); f.setUnderline(i == hover); painter.setFont(f);
        if (i > 1) painter.drawText(p.rect.adjusted(-3,0,0,0), Qt::AlignVCenter, "›");
        painter.drawText(p.rect, Qt::AlignCenter | Qt::TextSingleLine, p.text);
      }
      return true;
    }
    if (ev->type() == QEvent::MouseMove || ev->type() == QEvent::Leave) {
      hover = ev->type() == QEvent::Leave ? -1 : hit(static_cast<QMouseEvent *>(ev)->position().toPoint());
      bar->setCursor(hover >= 0 && hover < parts.size()-1 ? Qt::PointingHandCursor : Qt::IBeamCursor);
      bar->update();
    }
    if (ev->type() == QEvent::MouseButtonRelease) {
      auto * mouse = static_cast<QMouseEvent *>(ev);
      if (mouse->button() != Qt::LeftButton) return false;
      const int i = hit(mouse->position().toPoint());
      if (i < 0 || i == parts.size()-1) { if (onClicked) onClicked(); startEdit(); }
      else if (parts[i].path.isEmpty()) {
        if (onClicked) onClicked();
        QMenu menu;
        for (const QString & p : hidden) {
          auto * action = menu.addAction(QString(p).replace("&", "&&"));
          action->setData(p);
        }
        if (auto * action = menu.exec(mouse->globalPosition().toPoint())) visit(action->data().toString());
      } else { const QString p = parts[i].path; visit(p); }
      return true;
    }
    return false;
  }
};
