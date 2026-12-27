#pragma once
#include "editorfont.h"
#include "translations.h"
#include <QComboBox>
#include <QFileInfo>
#include <QPlainTextEdit>
#include <QRegularExpression>
#include <QSyntaxHighlighter>
#include <QToolBar>

class EditorSyntax : public QSyntaxHighlighter {
  QPlainTextEdit *edit;
  QString mode;
  QRegularExpression tokens;
public:
  EditorSyntax(QPlainTextEdit *view, QToolBar *toolbar, QString title)
      : QSyntaxHighlighter(view->document()),edit(view) {
    auto list=new QComboBox;
    list->setObjectName("syntax");
    list->addItem(FscText::tr("Plain text"),"");
    const auto ext=QFileInfo(title.section("  —  ",0,0)).suffix().toLower();
    auto add=[&](QString label,QString extensions) {
      list->addItem(label,label);
      if (extensions.split(' ').contains(ext)) list->setCurrentIndex(list->count()-1);
    };
    add("PHP","php phtml"); add("HTML","html htm"); add("CSS","css");
    add("JavaScript","js mjs cjs"); add("JSON","json"); add("YAML","yaml yml"); add("XML","xml svg"); add("Shell","sh bash zsh");
    toolbar->addWidget(list);
    auto select=[this,list] {
      mode=list->currentData().toString();
      edit->setProperty("syntaxMode",mode);
      const auto strings=QStringLiteral(R"rx("(?:\\.|[^"\\])*+"|'(?:\\.|[^'\\])*+')rx");
      const auto code=QStringLiteral(R"rx(\b(?:class|public|private|static|function|return|if|else|foreach|for|while|new|echo|namespace|use|const|let|var|import|export|async|await|true|false|null)\b|\$\w+|\b\d+)rx");
      QString pattern;
      if (mode=="HTML" || mode=="XML") pattern="<!--|"+strings+R"rx(|</?[\w:-]+|[\w:-]+(?=\s*=))rx";
      else if (mode=="Shell") pattern=R"rx(#.*|)rx"+strings+R"rx(|\b(?:if|then|else|fi|for|do|done|case|esac|while|in|echo|export|function)\b|\$\w+)rx";
      else if (mode=="CSS") pattern=R"rx(/\*|)rx"+strings+R"rx(|\b[\w-]+(?=\s*:)|#[\da-fA-F]+|\b\d+)rx";
      else if (mode=="YAML") pattern=strings+R"rx(|#.*|\b(?:true|false|null)\b|[\w-]+(?=:))rx";
      else if (mode=="JSON") pattern=strings+R"rx(|\b(?:true|false|null|\d+)\b)rx";
      else pattern=QStringLiteral(R"rx(/\*|//.*|)rx")+(mode=="PHP" ? "#.*|" : "\\x60|")+strings+"|"+code;
      tokens=QRegularExpression(pattern);
      rehighlight();
    };
    connect(list,&QComboBox::currentIndexChanged,this,select);
    select();
    edit->installEventFilter(this);
  }
protected:
  bool eventFilter(QObject *object,QEvent *event) override {
    if (object==edit && event->type()==QEvent::PaletteChange) rehighlight();
    return false;
  }
  void highlightBlock(const QString &s) override {
    setCurrentBlockState(0);
    if (mode.isEmpty()) return;
    const auto bg=editorfont::Style::luminance(edit->palette().color(QPalette::Base));
    const bool dark=bg<.18;
    auto readable=[bg,dark](QColor c) {
      for (int i=0;i<9;++i) {
        double y=editorfont::Style::luminance(c);
        if (qMax(y,bg)+.05 >= 4.5*(qMin(y,bg)+.05)) return c;
        c=dark ? c.lighter(115) : c.darker(115);
      }
      return QColor(dark ? Qt::white : Qt::black);
    };
    const auto keyword=readable(QColor(dark?"#93bcff":"#174da6"));
    const auto literal=readable(QColor(dark?"#fbcaa0":"#914009"));
    const auto comment=readable(QColor(dark?"#92d7a3":"#29633e"));
    const auto number=readable(QColor(dark?"#eab4ff":"#802395"));
    int state=qMax(0,previousBlockState()), pos=0;
    while (pos<s.size() || state) {
      int start=pos;
      if (!state) {
        auto match=tokens.match(s,pos);
        if (!match.hasMatch()) return;
        const auto word=match.captured();
        start=int(match.capturedStart());
        pos=int(match.capturedEnd());
        if (word=="/*") state=1;
        else if (word=="<!--") state=2;
        else if (word==QChar(96)) state=3;
        else {
          const bool line=word.startsWith("//") || (word.startsWith('#') && mode!="CSS");
          const bool quoted=word.startsWith('"') || word.startsWith('\'');
          setFormat(start,pos-start,line ? comment : quoted ? literal :
              word.front().isDigit() || word.front()=='#' || word.front()=='$' ? number : keyword);
          continue;
        }
      }
      const QString closing=state==1 ? "*/" : state==2 ? "-->" : QString(QChar(96));
      auto end=s.indexOf(closing,pos);
      pos=end<0 ? int(s.size()) : int(end+closing.size());
      setFormat(start,pos-start,state==3 ? literal : comment);
      if (end<0) { setCurrentBlockState(state); return; }
      state=0;
    }
  }
};
