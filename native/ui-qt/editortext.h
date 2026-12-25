#pragma once
#include "translations.h"
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QPainter>
#include <QPlainTextEdit>
#include <QTextBlock>

class EditorText : public QPlainTextEdit {
  QWidget gutter{this};
  bool numbers=true, spaces=false;
  int width=8;

  void margins() {
    const int size=numbers ? fontMetrics().horizontalAdvance('9')*QString::number(blockCount()).size()+14 : 0;
    setViewportMargins(size,0,0,0);
    gutter.setGeometry(0,viewport()->y(),size,viewport()->height());
    gutter.update();
  }
  void decorate() {
    QList<QTextEdit::ExtraSelection> marks;
    QTextEdit::ExtraSelection line;
    line.cursor=textCursor();
    line.cursor.clearSelection();
    auto shade=palette().highlight().color();
    shade.setAlpha(30);
    line.format.setBackground(shade);
    line.format.setProperty(QTextFormat::FullWidthSelection,true);
    marks.append(line);
    const QString pairs="()[]{}";
    const auto doc=document();
    int pos=textCursor().position();
    int kind=pairs.indexOf(doc->characterAt(pos));
    if (kind<0 && pos>0) kind=pairs.indexOf(doc->characterAt(--pos));
    if (kind>=0) {
      const int step=kind%2 ? -1 : 1;
      int match=-1;
      QList<int> stack{kind};
      for (int i=pos+step; i>=0 && i<doc->characterCount()-1; i+=step) {
        int k=pairs.indexOf(doc->characterAt(i));
        if (k<0) continue;
        if (k%2==kind%2) stack.append(k);
        else if ((stack.takeLast()^1)!=k) break;
        else if (stack.isEmpty()) { match=i; break; }
      }
      for (int i : {pos,match}) if (i>=0) {
        QTextEdit::ExtraSelection mark;
        mark.cursor=QTextCursor(doc);
        mark.cursor.setPosition(i);
        mark.cursor.movePosition(QTextCursor::NextCharacter,QTextCursor::KeepAnchor);
        mark.format.setBackground(match<0 ? QColor("#b22030") : QColor("#12604f"));
        mark.format.setForeground(Qt::white);
        marks.append(mark);
      }
    }
    setExtraSelections(marks);
  }
protected:
  bool eventFilter(QObject *object,QEvent *event) override {
    if (object!=&gutter || event->type()!=QEvent::Paint) return QPlainTextEdit::eventFilter(object,event);
    QPainter paint(&gutter);
    paint.fillRect(gutter.rect(),palette().alternateBase());
    paint.setFont(font());
    for (auto block=firstVisibleBlock();block.isValid();block=block.next()) {
      int y=qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
      if (y>=gutter.height()) break;
      if (!block.isVisible()) continue;
      paint.setPen(block==textCursor().block() ? palette().highlight().color() : palette().text().color());
      paint.drawText(0,y,gutter.width()-6,fontMetrics().height(),Qt::AlignRight|Qt::AlignVCenter,
                     QString::number(block.blockNumber()+1));
    }
    return true;
  }
  void resizeEvent(QResizeEvent *e) override {
    QPlainTextEdit::resizeEvent(e);
    margins();
  }
  void keyPressEvent(QKeyEvent *event) override {
    const bool out=event->key()==Qt::Key_Backtab ||
        (event->key()==Qt::Key_Tab && event->modifiers().testFlag(Qt::ShiftModifier));
    if ((!out && event->key()!=Qt::Key_Tab) || isReadOnly() ||
        (event->modifiers() & (Qt::ControlModifier|Qt::MetaModifier|Qt::AltModifier))) {
      QPlainTextEdit::keyPressEvent(event);
      return;
    }
    auto cursor=textCursor();
    const QString indent=spaces ? QString(width,' ') : QString("\t");
    if (!cursor.hasSelection() && !out) { cursor.insertText(indent); return; }
    auto first=document()->findBlock(cursor.selectionStart());
    auto last=document()->findBlock(cursor.hasSelection() ? cursor.selectionEnd()-1 : cursor.position());
    const bool selected=cursor.hasSelection();
    cursor.beginEditBlock();
    for (auto block=first;block.isValid();block=block.next()) {
      cursor.setPosition(block.position());
      if (!out) cursor.insertText(indent);
      else {
        const auto str=block.text();
        int n=0;
        if (str.startsWith('\t')) n=1;
        else while (n<width && n<str.size() && str.at(n)==' ') ++n;
        cursor.setPosition(block.position()+n,QTextCursor::KeepAnchor);
        cursor.removeSelectedText();
      }
      if (block==last) break;
    }
    cursor.endEditBlock();
    if (selected) {
      cursor.setPosition(first.position());
      cursor.setPosition(last.position()+last.length()-1,QTextCursor::KeepAnchor);
      setTextCursor(cursor);
    }
  }
public:
  EditorText() {
    gutter.setObjectName("lineNumbers");
    gutter.installEventFilter(this);
    connect(this,&QPlainTextEdit::blockCountChanged,this,[this]{ margins(); });
    connect(this,&QPlainTextEdit::updateRequest,this,[this]{ gutter.update(); });
    connect(this,&QPlainTextEdit::cursorPositionChanged,this,[this]{ decorate(); gutter.update(); });
    connect(this,&QPlainTextEdit::textChanged,this,[this]{ decorate(); });
    metrics();
  }
  void metrics() {
    setTabStopDistance(width*fontMetrics().horizontalAdvance(' '));
    margins();
  }
  void configure(QMenu *menu) {
    auto number=menu->addAction(FscText::tr("Line numbers"));
    number->setObjectName("numbers");
    number->setCheckable(true);
    number->setChecked(numbers);
    connect(number,&QAction::toggled,this,[this](bool on){ numbers=on; gutter.setVisible(on); margins(); });
    auto use=menu->addAction(FscText::tr("Indent with spaces"));
    use->setObjectName("spaces");
    use->setCheckable(true);
    connect(use,&QAction::toggled,this,[this](bool on){spaces=on;});
    auto widths=menu->addMenu(FscText::tr("Indent width"));
    for (int n : {2,4,8}) {
      auto action=widths->addAction(QString::number(n),[this,n]{ width=n; metrics(); });
      action->setObjectName("indent"+QString::number(n));
    }
  }
};
