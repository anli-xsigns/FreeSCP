#pragma once
#include "translations.h"
#include <QInputDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QListWidget>
#include <QRegularExpression>
#include <QSettings>
#include <QPainter>
#include <QPlainTextEdit>
#include <QTextBlock>

class EditorText : public QPlainTextEdit {
  QWidget gutter{this};
  bool numbers=true, spaces=false;
  int width=8;
  bool autoIndent=QSettings().value("editor/autoIndent",true).toBool();
  bool complete=QSettings().value("editor/complete",true).toBool();
  QListWidget *choices=new QListWidget(this);
  QString prefix;
  QString mode() const {return property("syntaxMode").toString();}
  bool code() const {return mode()=="JavaScript" || mode()=="PHP";}
  static QString leading(QString line) {
    int i=0;
    while (i<line.size() && (line[i]==' ' || line[i]=='\t')) ++i;
    return line.left(i);
  }
  QString unindent(QString indent) const {
    if (indent.endsWith('\t')) indent.chop(1);
    else for(int i=0;i<width && indent.endsWith(' ');++i) indent.chop(1);
    return indent;
  }
  void newline() {
    auto c=textCursor();c.beginEditBlock();c.removeSelectedText();
    auto line=c.block().text();
    auto before=line.left(c.positionInBlock());
    auto tail=line.mid(c.positionInBlock());
    auto indent=leading(before);
    auto unit=spaces?QString(width,' '):QString("\t");
    bool opens=code() && before.trimmed().endsWith('{');
    bool closes=code() && tail.trimmed().startsWith('}');
    if (closes) {
      c.movePosition(QTextCursor::Right,QTextCursor::KeepAnchor,leading(tail).size());
      c.removeSelectedText();
    }
    c.insertBlock();c.insertText(opens?indent+unit:closes?unindent(indent):indent);
    if (opens && closes) {
      int position=c.position();
      c.insertBlock();c.insertText(indent);c.setPosition(position);
    }
    c.endEditBlock();setTextCursor(c);
  }
  void suggest() {
    choices->hide();
    if (!complete || isReadOnly() || textCursor().hasSelection()) return;
    auto c=textCursor();
    auto before=c.block().text().left(c.positionInBlock());
    static const QRegularExpression word(R"(\b[\p{L}_][\p{L}\p{N}_]*$)");
    prefix=word.match(before).captured();
    if (prefix.size()<2) return;
    QStringList pool;
    if (code()) {
      pool=QStringLiteral("class function return if else for while new true false null").split(' ');
      pool+=(mode()=="PHP"?QStringLiteral("echo public private static namespace foreach use"):
           QStringLiteral("const let var async await export import switch break")).split(' ');
    }
    static const QRegularExpression token(R"(\b[\p{L}_][\p{L}\p{N}_]{1,99})");
    auto block=document()->findBlock(qMax(0,c.position()-65536));
    int remaining=131072;
    while (block.isValid() && remaining>0 && pool.size()<256) {
      const auto line=block.text().left(remaining);
      auto it=token.globalMatch(line);
      while (it.hasNext() && pool.size()<256) {
        auto name=it.next().captured();
        if (name.startsWith(prefix) && !pool.contains(name)) pool.append(name);
      }
      remaining-=line.size()+1;block=block.next();
    }
    choices->clear();
    for (const auto &name:pool) if (name!=prefix && name.startsWith(prefix)) choices->addItem(name);
    if (!choices->count()) return;
    choices->setCurrentRow(0);
    auto rect=cursorRect().translated(viewport()->pos());
    int h=qMin(height(),6+choices->sizeHintForRow(0)*qMin(6,choices->count()));
    int w=qMin(QWidget::width(),qBound(130,choices->sizeHintForColumn(0)+30,300));
    int y=rect.bottom()+1;
    choices->setGeometry(qBound(0,rect.x(),QWidget::width()-w),y+h<=height()?y:qMax(0,rect.top()-h),w,h);
    choices->show();choices->raise();
  }
  void acceptChoice() {
    if (!choices->currentItem() || isReadOnly()) return;
    const auto value=choices->currentItem()->text();
    choices->hide();
    auto c=textCursor();
    if (!c.block().text().left(c.positionInBlock()).endsWith(prefix)) return;
    c.beginEditBlock();c.insertText(value.mid(prefix.size()));c.endEditBlock();setTextCursor(c);
  }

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
  void hideEvent(QHideEvent *e) override {choices->hide();QPlainTextEdit::hideEvent(e);}
  void focusOutEvent(QFocusEvent *e) override {choices->hide();QPlainTextEdit::focusOutEvent(e);}
  bool event(QEvent *e) override {
    if (e->type()==QEvent::ShortcutOverride && choices && choices->isVisible() &&
        static_cast<QKeyEvent*>(e)->key()==Qt::Key_Escape) {e->accept();return true;}
    return QPlainTextEdit::event(e);
  }
  void keyPressEvent(QKeyEvent *event) override {
    auto key=event->key();
    if (choices->isVisible()) {
      if (key==Qt::Key_Escape) {choices->hide();return;}
      if (key==Qt::Key_Up || key==Qt::Key_Down) {
        choices->setCurrentRow(qBound(0,choices->currentRow()+(key==Qt::Key_Up?-1:1),choices->count()-1));return;
      }
      if (key==Qt::Key_Enter || key==Qt::Key_Return) {acceptChoice();return;}
      choices->hide();
    }
    if (!isReadOnly() && autoIndent && event->modifiers()==Qt::NoModifier &&
        (key==Qt::Key_Return || key==Qt::Key_Enter)) {newline();return;}
    if (event->text()=="}" && code() && autoIndent && !isReadOnly() && !textCursor().hasSelection()) {
      auto c=textCursor();auto prior=c.block().text().left(c.positionInBlock());
      if (!prior.isEmpty() && prior.trimmed().isEmpty()) {
        c.beginEditBlock();c.movePosition(QTextCursor::StartOfBlock,QTextCursor::KeepAnchor);
        c.insertText(unindent(prior)+"}");c.endEditBlock();setTextCursor(c);return;
      }
    }
    if (key==Qt::Key_Space && event->modifiers()==Qt::ControlModifier) {suggest();return;}
    const bool out=event->key()==Qt::Key_Backtab ||
        (event->key()==Qt::Key_Tab && event->modifiers().testFlag(Qt::ShiftModifier));
    if ((!out && event->key()!=Qt::Key_Tab) || isReadOnly() ||
        (event->modifiers() & (Qt::ControlModifier|Qt::MetaModifier|Qt::AltModifier))) {
      QPlainTextEdit::keyPressEvent(event);
      if (!event->text().isEmpty() && event->text().back().isLetterOrNumber() &&
          !event->modifiers().testFlag(Qt::ControlModifier)) suggest();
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
    choices->setObjectName("completions");choices->setFocusPolicy(Qt::NoFocus);choices->hide();
    connect(choices,&QListWidget::itemClicked,this,[this]{acceptChoice();});
    connect(this,&QPlainTextEdit::cursorPositionChanged,choices,&QWidget::hide);
    connect(this,&QPlainTextEdit::textChanged,choices,&QWidget::hide);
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
    auto *automatic=menu->addAction(FscText::tr("Automatic indentation"));
    automatic->setObjectName("autoIndent");automatic->setCheckable(true);automatic->setChecked(autoIndent);
    connect(automatic,&QAction::toggled,this,[this](bool on){autoIndent=on;QSettings().setValue("editor/autoIndent",on);});
    auto *local=menu->addAction(FscText::tr("Local word completion"));
    local->setObjectName("completion");local->setCheckable(true);local->setChecked(complete);
    connect(local,&QAction::toggled,this,[this](bool on){complete=on;choices->hide();QSettings().setValue("editor/complete",on);});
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
