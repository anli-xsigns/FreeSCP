//---------------------------------------------------------------------------
// editor.cpp — see editor.h.
//---------------------------------------------------------------------------
#include "translations.h"
#include "shortcuts.h"
#include "editor.h"
#include "matchplan.h"
#include <QDockWidget>
#include "displaylayout.h"
#include "editorfont.h"
#include "editorsyntax.h"
#include "editortext.h"
#include "editorformatter.h"
#include "structured.h"

#include <QAction>
#include <QScrollBar>
#include <QTimer>
#include <QPushButton>
#include <QCheckBox>
#include <QCloseEvent>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStatusBar>
#include <QStringConverter>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QToolBar>
#include <QToolButton>
#include <QVBoxLayout>

#include "icons.h"
#include "uicommon.h"

using editorlogic::Encoding;
using editorlogic::Eol;

EditorWindow * EditorWindow::create(QWidget * parent, const QString & title, const QByteArray & bytes, QString * refusal)
{
  auto * w = new EditorWindow(parent, title);
  if (!w->load(bytes, refusal)) { delete w; return nullptr; }
  return w;
}

EditorWindow::EditorWindow(QWidget * parent, const QString & title) : QMainWindow(parent), FBase(title)
{
  setAttribute(Qt::WA_DeleteOnClose);
  auto * central = new QWidget;
  auto * lay = new QVBoxLayout(central);
  lay->setContentsMargins(0, 0, 0, 0); lay->setSpacing(0);
  auto *editorText = new EditorText;
  FEdit = editorText;
  FEdit->setLineWrapMode(QPlainTextEdit::NoWrap);
  auto zoom=[this](int delta) {
    const int base=editorfont::standard().pointSize();
    zoomOffset=delta ? qBound(6,FEdit->font().pointSize()+delta,96)-base : 0;
    applyStyle();
  };
  zoom(0);
  FEdit->setFrameShape(QFrame::NoFrame);
  lay->addWidget(FEdit, 1);

  // --- find / replace bar (hidden until asked for) ---
  FFindBar = new QWidget;
  auto * fl = new QVBoxLayout(FFindBar);
  fl->setContentsMargins(6, 4, 6, 4); fl->setSpacing(4);
  auto * row1 = new QHBoxLayout;
  FFindEdit = new QLineEdit; FFindEdit->setObjectName("find"); FFindEdit->setPlaceholderText(FscText::tr("Find"));
  FPattern=new QCheckBox(".*");
  FPattern->setObjectName("regex");
  FPattern->setToolTip(FscText::tr("Regular expression ($1 for groups, $$ for a dollar)"));
  FPattern->setAccessibleName(FPattern->toolTip());
  connect(FFindEdit,&QLineEdit::textChanged,this,[this]{emptyPosition=-1;});
  FCase = new QCheckBox(FscText::tr("&Case sensitive"));
  auto * nextBtn = new QPushButton(FscText::tr("Find &Next")); auto * prevBtn = new QPushButton(FscText::tr("Find &Previous"));
  auto * closeBtn = new QToolButton; closeBtn->setIcon(appIcon("delete")); closeBtn->setAutoRaise(true); closeBtn->setToolTip(FscText::tr("Close (Esc)"));
  row1->addWidget(new QLabel(FscText::tr("Find:"))); row1->addWidget(FFindEdit, 1); row1->addWidget(FPattern); row1->addWidget(FCase); row1->addWidget(nextBtn); row1->addWidget(prevBtn); row1->addWidget(closeBtn);
  fl->addLayout(row1);
  FReplaceRow = new QWidget;
  auto * row2 = new QHBoxLayout(FReplaceRow); row2->setContentsMargins(0, 0, 0, 0);
  FReplaceEdit = new QLineEdit; FReplaceEdit->setObjectName("replace"); FReplaceEdit->setPlaceholderText(FscText::tr("Replace with"));
  auto * replBtn = new QPushButton(FscText::tr("&Replace")); auto * replAllBtn = new QPushButton(FscText::tr("Replace &All"));
  row2->addWidget(new QLabel(FscText::tr("Replace:"))); row2->addWidget(FReplaceEdit, 1); row2->addWidget(replBtn); row2->addWidget(replAllBtn);
  fl->addWidget(FReplaceRow);
  FFindBar->setStyleSheet("QWidget#findbar { border-top:1px solid palette(mid); }"); FFindBar->setObjectName("findbar");
  FFindBar->hide();
  lay->addWidget(FFindBar);
  setCentralWidget(central);

  auto notFound = [this](const QString & what) { if (!matchError.isEmpty()) return; statusBar()->showMessage(FscText::tr("\"%1\" was not found").arg(what), 4000); };
  connect(nextBtn, &QPushButton::clicked, this, [this, notFound] { if (!findNext(FFindEdit->text(), FCase->isChecked())) notFound(FFindEdit->text()); });
  connect(prevBtn, &QPushButton::clicked, this, [this, notFound] { if (!findNext(FFindEdit->text(), FCase->isChecked(), true)) notFound(FFindEdit->text()); });
  connect(FFindEdit, &QLineEdit::returnPressed, this, [this, notFound] { if (!findNext(FFindEdit->text(), FCase->isChecked())) notFound(FFindEdit->text()); });
  connect(closeBtn, &QToolButton::clicked, this, [this] { FFindBar->hide(); FEdit->setFocus(); });
  connect(replBtn, &QPushButton::clicked, this, [this, notFound] {
    if (replaceMatches(FFindEdit->text(),FReplaceEdit->text(),FCase->isChecked(),true)<0) return;
    if (!findNext(FFindEdit->text(), FCase->isChecked())) notFound(FFindEdit->text());
  });
  connect(replAllBtn, &QPushButton::clicked, this, [this] {
    const int n = replaceMatches(FFindEdit->text(), FReplaceEdit->text(), FCase->isChecked(),false);
    if (n>=0) statusBar()->showMessage(FscText::tr("%1 occurrence(s) replaced").arg(n), 4000);
  });

  // --- toolbar, in the order of WinSCP's editor ---
  auto * tb = addToolBar("Editor"); tb->setMovable(false); tb->setIconSize(QSize(16, 16));
  tb->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
  auto add = [&](const QString & icon, const QString & text, const QKeySequence & key, const std::function<void()> & fn, bool showText = false) {
    QAction * a = tb->addAction(appIcon(icon), text);
    if (!key.isEmpty()) { a->setShortcut(key); a->setToolTip(text + " (" + key.toString(QKeySequence::NativeText) + ")"); }
    if (shortcuts::commands.value(icon).scope==shortcuts::Editor) shortcuts::attach(icon,a);
    if (!showText) a->setPriority(QAction::LowPriority);      // icon only
    connect(a, &QAction::triggered, this, fn);
    return a;
  };
  add("save", FscText::tr("Save"), QKeySequence::Save, [this] { save(); }, true);
  new EditorSyntax(FEdit,tb,title);
  auto *format = new QToolButton;
  format->setText(FscText::tr("Format"));
  format->setPopupMode(QToolButton::InstantPopup);
  auto *menu = new QMenu(format);
  format->setMenu(menu);
  tb->addWidget(format);
  auto *larger=menu->addAction(FscText::tr("Zoom in"),[zoom]{zoom(1);});
  larger->setShortcuts(QKeySequence::ZoomIn);
  larger->setObjectName("larger");
  auto *smaller=menu->addAction(FscText::tr("Zoom out"),[zoom]{zoom(-1);});
  smaller->setShortcuts(QKeySequence::ZoomOut);
  smaller->setObjectName("smaller");
  auto *reset=menu->addAction(FscText::tr("Reset zoom"),[zoom]{zoom(0);});
  reset->setShortcut(QKeySequence(Qt::CTRL|Qt::Key_0));
  reset->setObjectName("resetZoom");
  shortcuts::attach("larger",larger);
  shortcuts::attach("smaller",smaller);
  shortcuts::attach("resetZoom",reset);
  addActions({larger,smaller,reset});
  editorText->configure(menu);
  menu->addAction(FscText::tr("Check syntax"),[editorText]{structured::check(editorText,false);})->setObjectName("checkSyntax");
  menu->addAction(FscText::tr("Format structured text"),[editorText]{structured::check(editorText,true);})->setObjectName("structuredFormat");
  menu->addAction(FscText::tr("External formatter"),[this,title]{
    formatter::show(FEdit,QFileInfo(title.section("  —  ",0,0)).fileName());
  })->setObjectName("externalFormatter");
  auto *lineEndings = menu->addMenu(FscText::tr("Line endings"));
  for (auto eol : {Eol::Lf,Eol::CrLf}) {
    const QString name=eol==Eol::Lf ? "LF" : "CRLF";
    lineEndings->addAction(name,[this,eol] {
      if (!FKind.mixedEol && FKind.eol==eol) return;
      FKind.eol=eol;
      FFormatChanged=true;
      if (draftChanged) draftChanged();
      updateTitle();
      updateStatus();
    })->setObjectName("eol-"+name);
  }
  auto *read = menu->addMenu(FscText::tr("Reload with encoding"));
  auto *write = menu->addMenu(FscText::tr("Convert to encoding"));
  for (auto encoding : {Encoding::Utf8, Encoding::Utf8Bom, Encoding::Utf16LE, Encoding::Utf16BE, Encoding::Latin1}) {
    const auto name = QString::fromLatin1(editorlogic::encodingName(encoding));
    read->addAction(name,[this,encoding]{ reload(encoding); })->setObjectName("reload-"+name);
    write->addAction(name,[this,encoding] {
      if (FKind.encoding==encoding) return;
      FKind.encoding=encoding;
      FKind.bomSize=encoding==Encoding::Utf8Bom ? 3 :
          (encoding==Encoding::Utf16LE || encoding==Encoding::Utf16BE ? 2 : 0);
      FFormatChanged=true;
      if (draftChanged) draftChanged();
      updateTitle();
      updateStatus();
    })->setObjectName("convert-"+name);
  }
  add("refresh", FscText::tr("Reload"), QKeySequence(Qt::CTRL | Qt::Key_R), [this] { reload(); });
  tb->addSeparator();
  add("cut", FscText::tr("Cut"), QKeySequence::Cut, [this] { FEdit->cut(); });
  add("copy", FscText::tr("Copy"), QKeySequence::Copy, [this] { FEdit->copy(); });
  add("paste", FscText::tr("Paste"), QKeySequence::Paste, [this] { FEdit->paste(); });
  tb->addSeparator();
  QAction * undo = add("undo", FscText::tr("Undo"), QKeySequence::Undo, [this] { FEdit->undo(); });
  QAction * redo = add("redo", FscText::tr("Redo"), QKeySequence::Redo, [this] { FEdit->redo(); });
  undo->setEnabled(false); redo->setEnabled(false);
  connect(FEdit, &QPlainTextEdit::undoAvailable, undo, &QAction::setEnabled);
  connect(FEdit, &QPlainTextEdit::redoAvailable, redo, &QAction::setEnabled);
  tb->addSeparator();
  add("find", FscText::tr("Find"), QKeySequence::Find, [this] { showFindBar(false); }, true);
#ifdef Q_OS_MACOS
  const QKeySequence replaceKey(Qt::CTRL | Qt::ALT | Qt::Key_F);     // Cmd+H hides the application
#else
  const QKeySequence replaceKey(Qt::CTRL | Qt::Key_H);
#endif
  add("replace", FscText::tr("Replace"), replaceKey, [this] { showFindBar(true); });
  add("forward", FscText::tr("Find Next"), QKeySequence(Qt::Key_F3), [this, notFound] {
    if (FFindEdit->text().isEmpty()) showFindBar(false);
    else if (!findNext(FFindEdit->text(), FCase->isChecked())) notFound(FFindEdit->text());
  });
  add("goto", FscText::tr("Go to Line"), QKeySequence(Qt::CTRL | Qt::Key_G), [this] {
    bool ok = false;
    const int n = QInputDialog::getInt(this, "Go to line", "Line number:", FEdit->textCursor().blockNumber() + 1, 1, qMax(1, FEdit->blockCount()), 1, &ok);
    if (ok) goToLine(n);
  });
  tb->addSeparator();
  QAction * wrap = tb->addAction(appIcon("wrap"), FscText::tr("Word Wrap")); wrap->setCheckable(true);
  wrap->setToolTip(FscText::tr("Word wrap")); wrap->setPriority(QAction::LowPriority);     // no shortcut: Ctrl/Cmd+W closes windows
  connect(wrap, &QAction::toggled, this, [this](bool w) { FEdit->setLineWrapMode(w ? QPlainTextEdit::WidgetWidth : QPlainTextEdit::NoWrap); });
  auto * esc = new QAction(this); esc->setShortcut(Qt::Key_Escape);
  connect(esc, &QAction::triggered, this, [this] { if (FFindBar->isVisible()) { FFindBar->hide(); FEdit->setFocus(); } });
  addAction(esc);

  // --- status bar: position on the left, encoding and line endings on the right ---
  FPos = new QLabel; FEnc = new QLabel;
  statusBar()->addWidget(FPos, 1);
  statusBar()->addPermanentWidget(FEnc);
  connect(FEdit, &QPlainTextEdit::textChanged,this,[this]{if (draftChanged) draftChanged();});
  connect(FEdit, &QPlainTextEdit::cursorPositionChanged, this, [this] { updateStatus(); });
  connect(FEdit->document(), &QTextDocument::modificationChanged, this, [this](bool) { updateTitle(); });
  resize(820, 600);
}

static QString decodeBody(const QByteArray &bytes,const editorlogic::FileKind &k)
{
  const QByteArray body = bytes.mid(static_cast<qsizetype>(k.bomSize));
  QString text;
  switch (k.encoding)
  {
    case Encoding::Utf8: case Encoding::Utf8Bom: text = QString::fromUtf8(body); break;
    case Encoding::Latin1: text = QString::fromLatin1(body); break;
    case Encoding::Utf16LE: { QStringDecoder d(QStringConverter::Utf16LE); text = d(body); break; }
    case Encoding::Utf16BE: { QStringDecoder d(QStringConverter::Utf16BE); text = d(body); break; }
  }
  text.replace("\r\n", "\n"); text.replace('\r', '\n');
  return text;
}

std::optional<QString> EditorWindow::decodeText(const QByteArray &bytes) {
  auto k=editorlogic::detect(std::string(bytes.constData(),size_t(bytes.size())));
  if (k.binary) return {};
  return decodeBody(bytes,k);
}

bool EditorWindow::roundTrips(const QByteArray &original) {
  if (FKind.mixedEol) return false;
  bool cancelled=false;
  return encoded(&cancelled)==original && !cancelled;
}

bool EditorWindow::load(const QByteArray & bytes, QString * refusal, std::optional<Encoding> encoding)
{
  const std::string raw(bytes.constData(), static_cast<size_t>(bytes.size()));
  editorlogic::FileKind k = editorlogic::detect(raw);
  if (k.binary)
  {
    if (refusal) *refusal = "This does not look like a text file. The editor only opens text files, because saving would change a binary file.";
    return false;
  }
  if (encoding) {
    // UTF-16 requires a matching BOM. A byte-oriented encoding may be
    // reinterpreted, but must never silently introduce replacement characters.
    const bool wide = k.encoding==Encoding::Utf16LE || k.encoding==Encoding::Utf16BE;
    if ((wide && k.encoding!=*encoding) ||
        (!wide && (*encoding==Encoding::Utf16LE || *encoding==Encoding::Utf16BE)) ||
        (*encoding!=Encoding::Latin1 && k.encoding==Encoding::Latin1)) {
      if (refusal) *refusal=FscText::tr("The original bytes do not match the requested encoding or byte order.");
      return false;
    }
    k.encoding=*encoding;
  }
  auto text=decodeBody(bytes,k);
  FKind = k;
  FFormatChanged=false;
  FEdit->setPlainText(text);
  FEdit->document()->setModified(false);
  static_cast<EditorText*>(FEdit)->saved();
  updateTitle(); updateStatus();
  return true;
}

QString EditorWindow::text() const
{
  // toRawText(): toPlainText() turns no-break spaces into spaces, i.e. it would change the file.
  QString t = FEdit->document()->toRawText();
  t.replace(QChar::ParagraphSeparator, QChar('\n'));
  return t;
}

void EditorWindow::setText(const QString & text)
{
  QTextCursor c(FEdit->document());
  c.beginEditBlock(); c.select(QTextCursor::Document); c.insertText(text); c.endEditBlock();
}

void EditorWindow::recoverText(const QString &value,editorlogic::FileKind kind)
{
  FEdit->setPlainText(value);
  FKind=kind;
  FFormatChanged=true;
  FEdit->document()->setModified(true);
  updateTitle(); updateStatus();
}

bool EditorWindow::isModified() const { return FFormatChanged || FEdit->document()->isModified(); }

QByteArray EditorWindow::encoded(bool * cancelled)
{
  if (cancelled) *cancelled = false;
  QString t = text();
  if (FKind.encoding == Encoding::Latin1)
  {
    bool fits = true;
    for (const QChar ch : t) if (ch.unicode() > 0xFF) { fits = false; break; }
    if (!fits)
    {
      // typed or pasted text the file's encoding cannot hold
      const auto r = appMessage(this, FscText::tr("Save"), FscText::tr("The file is encoded in ISO-8859-1, but the text now contains characters that encoding "
                                              "does not have.\n\nSave it as UTF-8 instead?"), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
      if (r != QMessageBox::Yes) { if (cancelled) *cancelled = true; return QByteArray(); }
      FKind.encoding = Encoding::Utf8;
    }
  }
  if (FKind.mixedEol)
  {
    // the file had several kinds of line ending; the editor works with one
    const auto r = QMessageBox::question(this,FscText::tr("Save"),
        FscText::tr("This file mixes line endings. Convert all line endings to %1 and save?")
          .arg(editorlogic::eolName(FKind.eol)),QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel);
    if (r != QMessageBox::Yes) { if (cancelled) *cancelled = true; return QByteArray(); }
    FKind.mixedEol = false;
  }
  if (FKind.eol == Eol::CrLf) t.replace("\n", "\r\n");
  else if (FKind.eol == Eol::Cr) t.replace('\n', '\r');
  QByteArray out;
  switch (FKind.encoding)
  {
    case Encoding::Utf8: out = t.toUtf8(); break;
    case Encoding::Utf8Bom: out = QByteArray("\xEF\xBB\xBF") + t.toUtf8(); break;
    case Encoding::Latin1: out = t.toLatin1(); break;
    case Encoding::Utf16LE: { QStringEncoder e(QStringConverter::Utf16LE); out = QByteArray("\xFF\xFE", 2) + QByteArray(e(t)); break; }
    case Encoding::Utf16BE: { QStringEncoder e(QStringConverter::Utf16BE); out = QByteArray("\xFE\xFF", 2) + QByteArray(e(t)); break; }
  }
  return out;
}

bool EditorWindow::save()
{
  bool cancelled = false;
  const auto previous=FKind;
  const QByteArray bytes = encoded(&cancelled);
  if (cancelled || !onSave || !onSave(bytes)) {
    FKind=previous;
    if (FReloadConfirmed) { reload(); FReloadConfirmed=false; }
    return false;
  }
  if (onSaved) onSaved(bytes);
  if (draftFinished) draftFinished();
  FFormatChanged=false;
  FEdit->document()->setModified(false);
  static_cast<EditorText*>(FEdit)->saved();
  updateTitle(); updateStatus();
  return true;
}

bool EditorWindow::reload(std::optional<Encoding> encoding)
{
  if (!onReload) return false;
  if (!FReloadConfirmed && isModified() && appMessage(this, FscText::tr("Reload"), FscText::tr("Discard the changes and read the file again?"),
                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return false;
  QByteArray bytes; QString error;
  if (!onReload(bytes, &error)) { appMessage(this, FscText::tr("Reload"), FscText::tr("The file could not be read again:\n\n") + error); return false; }
  const int line = FEdit->textCursor().blockNumber() + 1;
  QString refusal;
  if (!load(bytes, &refusal, encoding)) { appMessage(this, FscText::tr("Reload"), refusal); return false; }
  if (draftFinished) draftFinished();
  if (onLoaded) onLoaded(bytes);
  goToLine(line);
  statusBar()->showMessage(FscText::tr("Reloaded"), 3000);
  return true;
}

bool EditorWindow::findNext(const QString & what, bool caseSensitive, bool backward)
{
  matchError.clear();
  if (what.isEmpty()) return false;
  const auto original=text();
  matchPlan::Pattern pattern(what,{},FPattern->isChecked(),caseSensitive);
  QProgressDialog progress(FscText::tr("Search"),FscText::tr("Cancel"),0,0,this);
  progress.setWindowModality(Qt::ApplicationModal);
  QTimer::singleShot(180,&progress,&QDialog::show);
  auto result=pattern.run(original,100000,progress);
  matchError=result.cancelled?FscText::tr("Cancelled"):result.error;
  if (!matchError.isEmpty()) {statusBar()->showMessage(matchError);return false;}
  if (original!=text() || result.hits.isEmpty()) return false;
  auto cursor=FEdit->textCursor();
  int pos=backward?cursor.selectionStart():cursor.selectionEnd();
  if (backward) std::reverse(result.hits.begin(),result.hits.end());
  auto choice=result.hits.first();
  for (auto hit:result.hits) {
    if (!hit.length && hit.start==pos && emptyPosition==pos) continue;
    if (backward?hit.start+hit.length<=pos:hit.start>=pos) {choice=hit;break;}
  }
  emptyPosition=choice.length?-1:choice.start;
  cursor.setPosition(choice.start);
  cursor.setPosition(choice.start+choice.length,QTextCursor::KeepAnchor);
  FEdit->setTextCursor(cursor);FEdit->ensureCursorVisible();
  return true;
}

int EditorWindow::replaceMatches(const QString &what,const QString &with,bool sensitive,bool single) {
  if (what.isEmpty() || FEdit->isReadOnly()) return 0;
  const auto original=text();
  matchPlan::Pattern pattern(what,with,FPattern->isChecked(),sensitive);
  QProgressDialog progress(FscText::tr("Search"),FscText::tr("Cancel"),0,0,this);
  progress.setWindowModality(Qt::ApplicationModal);
  QTimer::singleShot(180,&progress,&QDialog::show);
  auto result=pattern.run(original,100000,progress);
  if (!result.error.isEmpty() || result.cancelled || original!=text()) {
    statusBar()->showMessage(result.error.isEmpty()?FscText::tr("Cancelled"):result.error);return -1;
  }
  auto selection=FEdit->textCursor();
  QTextCursor cursor(FEdit->document());cursor.beginEditBlock();
  int n=0;
  for (auto i=result.hits.crbegin();i!=result.hits.crend();++i) {
    if (single && (selection.selectionStart()!=i->start || selection.selectionEnd()!=i->start+i->length ||
                   (!i->length && emptyPosition!=i->start))) continue;
    cursor.setPosition(i->start);
    cursor.setPosition(i->start+i->length,QTextCursor::KeepAnchor);
    cursor.insertText(i->value);++n;
    if (single) {FEdit->setTextCursor(cursor);break;}
  }
  cursor.endEditBlock();
  return n;
}

int EditorWindow::replaceAll(const QString &what,const QString &with,bool sensitive) {
  return qMax(0,replaceMatches(what,with,sensitive,false));
}

void EditorWindow::goToLine(int line)
{
  const QTextBlock b = FEdit->document()->findBlockByNumber(qBound(1, line, qMax(1, FEdit->blockCount())) - 1);
  if (!b.isValid()) return;
  QTextCursor c(b);
  FEdit->setTextCursor(c); FEdit->centerCursor(); FEdit->setFocus();
}

void EditorWindow::showFindBar(bool withReplace)
{
  FReplaceRow->setVisible(withReplace);
  FFindBar->show();
  const QString sel = FEdit->textCursor().selectedText();
  if (!sel.isEmpty() && !sel.contains(QChar::ParagraphSeparator)) FFindEdit->setText(sel);
  FFindEdit->setFocus(); FFindEdit->selectAll();
}

QString EditorWindow::info() const
{
  const QTextCursor c = FEdit->textCursor();
  return QString("encoding=%1 eol=%2%7 lines=%3 modified=%4 line=%5 column=%6")
    .arg(editorlogic::encodingName(FKind.encoding), editorlogic::eolName(FKind.eol)).arg(FEdit->blockCount())
    .arg(isModified() ? 1 : 0).arg(c.blockNumber() + 1).arg(c.positionInBlock() + 1).arg(FKind.mixedEol ? "(mixed)" : "");
}

void EditorWindow::updateTitle() { setWindowTitle((isModified() ? "* " : "") + FBase); }

void EditorWindow::updateStatus()
{
  const QTextCursor c = FEdit->textCursor();
  QString ch;
  const QString block = c.block().text();
  if (c.positionInBlock() < block.size())
  {
    const uint cp = block.at(c.positionInBlock()).unicode();
    ch = FscText::tr("   Character: %1 (0x%2)").arg(cp).arg(QString::number(cp, 16).toUpper().rightJustified(2, QChar('0')));
  }
  FPos->setText(FscText::tr("Line: %1/%2   Column: %3%4").arg(c.blockNumber() + 1).arg(FEdit->blockCount()).arg(c.positionInBlock() + 1).arg(ch));
  FEnc->setText(FscText::tr("Encoding: %1   %2%3").arg(editorlogic::encodingName(FKind.encoding), editorlogic::eolName(FKind.eol), FKind.mixedEol ? FscText::tr(" (mixed, normalize on save)") : QString())+(FFormatChanged?FscText::tr(" (format changed)"):QString()));
}

QVariantMap EditorWindow::viewportState() const {
  return {{"cursor",FEdit->textCursor().position()},{"top",FEdit->verticalScrollBar()->value()},
          {"left",FEdit->horizontalScrollBar()->value()},{"geometry",window()->saveGeometry()},{"logicalRect",window()->normalGeometry()},
          {"docked",!isWindow() && window()->findChild<QDockWidget*>("documentDock")!=nullptr}};
}

void EditorWindow::applyViewport(const QVariantMap &state) {
  if (!state["docked"].toBool() && (isWindow() || !window()->findChild<QDockWidget*>("documentDock"))) {
    window()->restoreGeometry(state["geometry"].toByteArray());
    displayLayout::restore(window(),state["logicalRect"].toRect());
  }
  auto cursor=FEdit->textCursor();
  cursor.setPosition(qBound(0,state["cursor"].toInt(),FEdit->document()->characterCount()-1));
  FEdit->setTextCursor(cursor);
  FEdit->verticalScrollBar()->setValue(state["top"].toInt());
  FEdit->horizontalScrollBar()->setValue(state["left"].toInt());
}

bool EditorWindow::closeForSession() {
  closingForSession=true;
  bool ok=close();
  closingForSession=false;
  return ok;
}

void EditorWindow::closeEvent(QCloseEvent * e)
{
  if (closingForSession && isModified()) {
    QMessageBox question(QMessageBox::Question,FscText::tr("Editor"),FBase,
                         QMessageBox::Save|QMessageBox::Discard|QMessageBox::Cancel,this);
    question.setObjectName("sessionClose");
    question.setTextFormat(Qt::PlainText);
    auto *keep=question.addButton(FscText::tr("Keep encrypted draft"),QMessageBox::ActionRole);
    question.setDefaultButton(QMessageBox::Cancel);
    question.exec();
    if (question.clickedButton()==keep) {
      if (draftFailed && draftFailed()) {if (acceptedClose) acceptedClose();e->accept();return;}
      e->ignore();return;
    }
    auto result=question.standardButton(question.clickedButton());
    if (result!=QMessageBox::Discard && (result!=QMessageBox::Save || !save())) {e->ignore();return;}
  } else if (isModified())
  {
    const auto r = appMessage(this, FscText::tr("Editor"), FscText::tr("The file \"%1\" was modified. Save the changes?").arg(FBase.section("  ", 0, 0)),
                              QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (r == QMessageBox::Cancel) { e->ignore(); return; }
    if (r == QMessageBox::Save && !save()) { e->ignore(); return; }
  }
  if (draftFinished) draftFinished();
  if (acceptedClose) acceptedClose();
  e->accept();
}

void EditorWindow::applyStyle() {
  editorfont::Style style("editor",editorfont::system());
  style.font.setPointSize(qBound(6,style.font.pointSize()+zoomOffset,96));
  style.apply(FEdit);
  static_cast<EditorText*>(FEdit)->metrics();
}
