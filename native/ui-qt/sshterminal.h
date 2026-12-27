#pragma once
#include "jumproute.h"
#include "enginebridge.h"
#include "terminalprofiles.h"
#include "terminallogic.h"
#include "translations.h"
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QKeyEvent>
#include <QLabel>
#include <QPainter>
#include <QMap>
#include <QRegularExpression>
#include <cerrno>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QSocketNotifier>
#include <QStringDecoder>
#include <QTemporaryDir>
#include "terminalproxy.h"
#include <QTimer>
#include <QVBoxLayout>
#include <QTextBlock>
#include <QPointer>
#include <QTabWidget>
#include <QCheckBox>
#include <QUuid>
#include <QPushButton>
#include <QCloseEvent>
#include <QTabBar>
#include <fcntl.h>
#include <signal.h>
#include <thread>
#include <sys/ioctl.h>
#include <sys/wait.h>
#include <unistd.h>
pid_t terminalFork(int *fd,struct winsize *size);

namespace sshTerminal {
class Screen final: public QPlainTextEdit {
  QStringDecoder decoder{QStringDecoder::Utf8};
  QString sequence;
  bool osc=false,escaped=false,csi=false;
  int column=0;
  QTextCursor cursor;
  void control(QChar code) {
    const auto args=sequence.split(';');
    const int count=qBound(1,args.first().toInt(),4096);
    if (code=='D') column=qMax(0,column-count);
    if (code=='C') column=qMin(4096,column+count);
    if (code=='G') column=count-1;
    if (code=='K') {
      if (args.first()=="2") column=0;
      cursor.setPosition(cursor.block().position()+qMin(column,cursor.block().length()-1));
      cursor.movePosition(QTextCursor::EndOfBlock,QTextCursor::KeepAnchor);
      cursor.removeSelectedText();
    }
    if (code=='J' && args.first()=="2") {clear();cursor=QTextCursor(document());column=0;}
    if (code=='A' || code=='B') {
      const auto block=cursor.block().blockNumber()+(code=='A'?-count:count);
      cursor.setPosition(document()->findBlockByNumber(qBound(0,block,document()->blockCount()-1)).position());
    }
    if (code=='H' || code=='f') {
      const int line=qMin(document()->blockCount(),count)-1;
      cursor.setPosition(document()->findBlockByNumber(line).position());
      column=qBound(1,args.value(1).toInt(),4096)-1;
    }
  }
public:
  std::function<void(const QByteArray &)> send;
  std::function<void()> resized;
  Screen():cursor(document()) {
    setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    setReadOnly(true);
    setUndoRedoEnabled(false);
    setMaximumBlockCount(2000);
    setLineWrapMode(QPlainTextEdit::NoWrap);
    setContextMenuPolicy(Qt::NoContextMenu);
    setAcceptDrops(false);
    setTabChangesFocus(false);
    setStyleSheet("QPlainTextEdit {background:#101921;color:#e1edf0;selection-background-color:#385975;}");
  }
  void display(const QByteArray &raw) {
    const QString chunk=decoder(raw);
    const bool follow=verticalScrollBar()->value()>=verticalScrollBar()->maximum();
    const auto selection=textCursor();
    cursor.beginEditBlock();
    for (const auto ch:chunk) {
      if (osc) {
        if (ch.unicode()==7 || (escaped && ch=='\\')) {osc=false;escaped=false;}
        else escaped=ch.unicode()==27;
        continue;
      }
      if (escaped) {
        escaped=false; osc=ch==']'; csi=ch=='['; sequence.clear();
        continue;
      }
      if (ch.unicode()==27) {escaped=true;csi=false;continue;}
      if (csi) {
        if (ch.unicode()>=64 && ch.unicode()<=126) {control(ch);csi=false;}
        else if (sequence.size()<64) sequence+=ch;
        continue;
      }
      if (ch=='\r') {column=0;continue;}
      if (ch=='\n') {
        if (!cursor.movePosition(QTextCursor::NextBlock)) {
          cursor.movePosition(QTextCursor::EndOfBlock);
          cursor.insertBlock();
        }
        column=0;
        continue;
      }
      if (ch=='\b') {column=qMax(0,column-1);continue;}
      if (ch=='\t') {column=(column/8+1)*8;continue;}
      if (ch.unicode()<32 || ch.unicode()==127) continue;
      if (column>=4096) {cursor.movePosition(QTextCursor::EndOfBlock);cursor.insertBlock();column=0;}
      const int length=cursor.block().length()-1;
      cursor.setPosition(cursor.block().position()+qMin(length,column));
      if (length<column) cursor.insertText(QString(column-length,' '));
      if (column<length) cursor.movePosition(QTextCursor::Right,QTextCursor::KeepAnchor);
      cursor.insertText(QString(ch));
      ++column;
    }
    cursor.endEditBlock();
    if (follow && !selection.hasSelection()) {setTextCursor(cursor);ensureCursorVisible();}
  }
protected:
  void paintEvent(QPaintEvent *event) override {
    QPlainTextEdit::paintEvent(event);
    if (hasFocus() && !textCursor().hasSelection()) {
      QPainter painter(viewport());
      auto shape=cursorRect(cursor);
      shape.setWidth(cursorWidth());
      QColor color=palette().text().color();
      color.setAlpha(165);
      painter.fillRect(shape,color);
    }
  }
  void resizeEvent(QResizeEvent *event) override {
    QPlainTextEdit::resizeEvent(event);
    if (resized) resized();
  }
  void keyPressEvent(QKeyEvent *event) override {
    if (!send || engine::credentialsLocked) return;
    static const QMap<int,QByteArray> keys={{Qt::Key_Return,"\r"},{Qt::Key_Enter,"\r"},
      {Qt::Key_Backspace,"\x7f"},{Qt::Key_Tab,"\t"},{Qt::Key_Escape,"\x1b"},
      {Qt::Key_Up,"\x1b[A"},{Qt::Key_Down,"\x1b[B"},{Qt::Key_Left,"\x1b[D"},{Qt::Key_Right,"\x1b[C"},
      {Qt::Key_Home,"\x1b[H"},{Qt::Key_End,"\x1b[F"},{Qt::Key_Delete,"\x1b[3~"}};
    auto bytes=keys.value(event->key(),event->text().toUtf8());
#ifdef Q_OS_MACOS
    constexpr auto controlKey=Qt::MetaModifier;
#else
    constexpr auto controlKey=Qt::ControlModifier;
#endif
    if (event->modifiers().testFlag(controlKey) && event->key()>=Qt::Key_A && event->key()<=Qt::Key_Z)
      bytes=QByteArray(1,char(event->key()-Qt::Key_A+1));
    if (!bytes.isEmpty()) send(bytes);
  }
};

class Session final: public QWidget {
  jumpRoute::Files jumps;
  QTemporaryDir dir;
  std::unique_ptr<Route> route;
  int fd=-1;
  pid_t child=-1;
  QSocketNotifier *reader=nullptr;
  QTimer poll;
  QStringList cleanup;
  winsize sizeForShell() const {
    winsize size{};
    const auto font=screen->fontMetrics();
    size.ws_col=qBound(10,screen->viewport()->width()/qMax(1,font.horizontalAdvance('W')),500);
    size.ws_row=qBound(2,screen->viewport()->height()/qMax(1,font.lineSpacing()),250);
    return size;
  }
  QByteArray marker,buffer;
  bool typed=false;
  void observe(const QByteArray &data) {
    if (marker.isEmpty()) return;
    buffer+=data;
    while (true) {
      const auto pos=buffer.indexOf(marker);
      if (pos<0) {buffer=buffer.right(marker.size()-1);return;}
      const auto end=buffer.indexOf('\a',pos+marker.size());
      if (end<0) {if (buffer.size()>65536) buffer.clear();return;}
      const auto raw=buffer.mid(pos+marker.size(),end-pos-marker.size());
      buffer.remove(0,end+1);
      const auto path=QByteArray::fromHex(raw);
      const auto decoded=QString::fromUtf8(path);
      if (raw!=path.toHex() || decoded.toUtf8()!=path || !safePath(decoded)) continue;
      workingDirectory=decoded;
      prompt=!typed;
      updateControls();
    }
  }
  void updateControls() {
    follow->setEnabled(!detached && !workingDirectory.isEmpty() && running());
    reveal->setEnabled(!detached && prompt && running());
  }
  static bool safePath(const QString &path) {
    return path.startsWith('/') && path.toUtf8().size()<=3000 &&
      !path.contains(QRegularExpression("[\\p{Cc}\\p{Cf}]")) && QDir::cleanPath(path)==path;
  }
  static QByteArray quoted(const QString &path) {
    return QByteArray::fromStdString(terminallogic::shellQuote(path.toStdString()));
  }
  void receive() {
    char buf[8192];
    for (int i=0;i<4 && fd>=0;++i) {
      const auto n=::read(fd,buf,sizeof buf);
      if (n>0) {const QByteArray data(buf,n);observe(data);screen->display(data);}
      else {
        if (!n || (errno!=EINTR && errno!=EAGAIN)) reader->setEnabled(false);
        break;
      }
    }
  }
  void release() {
    route.reset();
    poll.stop();
    prompt=false;
    updateControls();
    if (reader) {reader->setEnabled(false);reader->deleteLater();reader=nullptr;}
    if (fd>=0) {::close(fd);fd=-1;}
    for (const auto &path:cleanup) QFile::remove(path);
    cleanup.clear();
  }
public:
  int source=0;
  QString label,reference;
  bool detached=false,prompt=false;
  QString workingDirectory;
  QCheckBox *follow=new QCheckBox(FscText::tr("Follow file tab"));
  QPushButton *reveal=new QPushButton(FscText::tr("Open terminal directory in file tab"));
  std::function<void()> navigate;
  bool followPath(int id,const QString &path) {
    if (detached || !isVisible() || !running() || id!=source || !follow->isChecked() || !prompt ||
        typed || engine::credentialsLocked || !safePath(path) || path==workingDirectory) return false;
    const auto command="builtin cd -- "+quoted(path)+"\r";
    if (command.size()>3500) return false;
    screen->send(command);
    return true;
  }
  void detach() {
    detached=true;
    follow->setChecked(false);
    updateControls();
  }
  Screen *screen=new Screen;
  QLabel *status=new QLabel;
  bool running() const {return child>0;}
  std::function<void(bool)> ended;
  Session() {
    auto *layout=new QVBoxLayout(this);
    layout->addWidget(status);
    layout->addWidget(screen);
    auto *actions=new QHBoxLayout;
    actions->addWidget(follow);
    actions->addWidget(reveal);
    layout->addLayout(actions);
    follow->hide();
    reveal->hide();
    updateControls();
    QObject::connect(reveal,&QPushButton::clicked,this,[this] {
      if (navigate && prompt && running() && !detached && !engine::credentialsLocked) navigate();
    });
    status->setTextFormat(Qt::PlainText);
    screen->send=[this](const QByteArray &bytes) {
      if (!engine::credentialsLocked && fd>=0 && child>0 && isVisible()) {
        prompt=false;
        typed=!bytes.endsWith('\r') && !bytes.endsWith('\n') && !bytes.endsWith('\x03');
        updateControls();
        if (::write(fd,bytes.constData(),bytes.size())!=bytes.size()) status->setText(FscText::tr("Input interrupted"));
      }
    };
    screen->resized=[this] {
      if (fd>=0) {auto size=sizeForShell(); ::ioctl(fd,TIOCSWINSZ,&size);}
    };
    QObject::connect(&poll,&QTimer::timeout,this,[this] {
      if (engine::credentialsLocked) {stop();return;}
      int code=0;
      if (child>0 && ::waitpid(child,&code,WNOHANG)==child) {
        child=-1;
        receive();
        release();
        const bool ok=WIFEXITED(code) && WEXITSTATUS(code)==0;
        status->setText(ok?FscText::tr("Shell closed"):FscText::tr("Connection lost, cancelled or shell unavailable"));
        if (ended) ended(ok);
      }
    });
  }
  ~Session() override {ended={};stop();}
  void stop() {
    const auto pid=child;
    child=-1;
    if (pid>0 && ::getpgid(pid)==pid) ::kill(-pid,SIGHUP);
    release();
    if (pid>0) {
      // Closing the PTY first unblocks a jump client draining its terminal.
      // Never make the UI wait for ssh or its forwarding child.
      std::thread([pid] {
        for (int i=0;i<25;++i) {
          const auto done=::waitpid(pid,nullptr,WNOHANG);
          if (done==pid || (done<0 && errno==ECHILD)) return;
          ::usleep(10000);
        }
        if (::getpgid(pid)==pid) ::kill(-pid,SIGKILL);
        else ::kill(pid,SIGKILL);
        while (::waitpid(pid,nullptr,0)<0 && errno==EINTR) {}
      }).detach();
    }
    status->setText(FscText::tr("Shell closed"));
    if (ended && pid>0) ended(true);
  }
  bool start(const terminallogic::SshTarget &t,const QStringList &temps,bool agent,const QString &root={},const engine::ConnectOptions *options=nullptr) {
    cleanup=temps;
    if (engine::credentialsLocked || !QFileInfo("/usr/bin/ssh").isExecutable() || !dir.isValid() || terminallogic::sshCommand(t).empty()) return false;
    auto host=[](const std::string &h,const std::string &u,int port,const std::string &key) {
      const auto file=QString::fromStdString(key);
      if (port<1 || port>65535 || file.contains(QRegularExpression("[\"\\\\%\\r\\n\\$]"))) return QString();
      auto text=" HostName "+QString::fromStdString(h)+"\n Port "+QString::number(port)+"\n";
      if (!u.empty()) text+=" User "+QString::fromStdString(u)+"\n";
      if (!file.isEmpty()) text+=" IdentityFile \""+file+"\"\n IdentitiesOnly yes\n";
      else text+=" IdentityFile none\n";
      return text;
    };
    const auto target=host(t.host,t.user,t.port,t.key);
    if (target.isEmpty() || (t.tunnel && t.tunnelHost.empty())) return false;
    QString config="Host freescp-destination\n"+target;
    if (options && !options->jumps.empty()) {
      if (t.host!=options->host || t.port!=options->port || !jumps.prepare(*options).empty()) return false;
      config+=" ProxyCommand "+QString::fromStdString(jumps.program())+"\n";
    }
    if (t.tunnel) {
      const auto jump=host(t.tunnelHost,t.tunnelUser,t.tunnelPort,t.tunnelKey);
      if (jump.isEmpty()) return false;
      config+=" ProxyJump freescp-jump\nHost freescp-jump\n"+jump;
    }
    if (options && Route::needed(*options)) {
      route=std::make_unique<Route>();
      const auto line=route->start(*options);
      if (line.isEmpty()) return false;
      config+=line;
    }
    config+="Host *\n StrictHostKeyChecking ask\n ForwardAgent no\n ConnectTimeout 15\n ServerAliveInterval 15\n ServerAliveCountMax 2\n";
    if (!agent) config+=" IdentityAgent none\n";
#ifdef FREESCP_SYNC_TEST
    config+=" UserKnownHostsFile \""+qEnvironmentVariable("SYNC_ROOT")+"/known_hosts\"\n GlobalKnownHostsFile /dev/null\n";
#endif
    QFile settings(dir.filePath("ssh.conf"));
    const auto data=config.toUtf8();
    if (!settings.open(QIODevice::WriteOnly) || settings.write(data)!=data.size() || !settings.flush()) return false;
    settings.close();
    auto file=QFile::encodeName(settings.fileName());
    QByteArray socket="SSH_AUTH_SOCK="+qgetenv("SSH_AUTH_SOCK");
    char program[]="/usr/bin/ssh",terminal[]="-tt",flag[]="-F",alias[]="freescp-destination";
    char path[]="PATH=/usr/bin:/bin",term[]="TERM=xterm",lang[]="LANG=en_US.UTF-8";
    QByteArray command;
    if (!root.isEmpty()) {
      if (!safePath(root)) return false;
      follow->show();
      reveal->show();
      const auto token=QUuid::createUuid().toString(QUuid::Id128).toLatin1();
      marker="\033]777;"+token+";";
      // Only this opt-in shell reports its directory. Never infer idle state from visible prompt text.
      const auto hook=QByteArray("printf '\\033]777;")+token+
        ";%s\\007' \"$(printf '%s' \"$PWD\" | od -An -v -tx1 | tr -d ' \\n')\"";
      command="cd "+quoted(root)+" || exit 1; if command -v bash >/dev/null 2>&1; then export PROMPT_COMMAND="+
        QByteArray::fromStdString(terminallogic::shellQuote(hook.toStdString()))+
        "; exec bash --noprofile --norc -i; else exec \"$SHELL\" -i; fi";
    }
    char *args[]={program,terminal,flag,file.data(),alias,command.isEmpty()?nullptr:command.data(),nullptr};
    char *env[]={path,term,lang,agent && socket.size()>14?socket.data():nullptr,nullptr};
    auto size=sizeForShell();
    child=terminalFork(&fd,&size);
    if (child==0) {
      ::execve(program,args,env);
      ::_exit(127);
    }
    if (child<0) {fd=-1;return false;}
    ::fcntl(fd,F_SETFD,FD_CLOEXEC);
    ::fcntl(fd,F_SETFL,O_NONBLOCK);
    reader=new QSocketNotifier(fd,QSocketNotifier::Read,this);
    QObject::connect(reader,&QSocketNotifier::activated,this,[this]{receive();});
    status->setText(FscText::tr("SSH terminal")+" · "+QString::fromStdString(t.user+"@"+t.host)+":"+QString::number(t.port));
    poll.start(100);
    return true;
  }
};

class Tabs final: public QWidget {
  QMap<Session*,QString> states;
  void mark(Session *page,const QString &state) {
    const int i=pages->indexOf(page);
    if (i<0) return;
    states[page]=state;
    auto text=page->label+(page->detached?" · "+FscText::tr("File tab closed"):QString())+
        (state.isEmpty()?QString():" · "+state);
    pages->setTabText(i,text.replace("&","&&"));
    pages->setTabToolTip(i,text);
    reconnect->setEnabled(current() && !current()->running() && !current()->detached);
  }
public:
  QTabWidget *pages=new QTabWidget;
  QPushButton *reconnect=new QPushButton(FscText::tr("Reconnect"));
  std::function<void(Session*)> restart;
  Session *current() const {return static_cast<Session*>(pages->currentWidget());}
  explicit Tabs(QWidget *parent):QWidget(parent,Qt::Window) {
    setWindowTitle(FscText::tr("SSH terminals"));
    setAttribute(Qt::WA_DeleteOnClose);
    resize(900,560);
    auto *layout=new QVBoxLayout(this);
    pages->setMovable(true);
    pages->setTabsClosable(true);
    layout->addWidget(pages);
    auto *actions=new QHBoxLayout;
    actions->addWidget(reconnect);
    auto *profiles=new QPushButton(FscText::tr("Terminal profiles…"));
    actions->addWidget(profiles);
    layout->addLayout(actions);
    QObject::connect(profiles,&QPushButton::clicked,this,[this] {
      QPointer<Session> page=current();
      if (page && terminalProfiles::edit(this,page->reference) && page) {
        terminalProfiles::assigned(page->reference).apply(page->screen);
        page->screen->resized();
      }
    });
    QObject::connect(pages,&QTabWidget::tabCloseRequested,this,[this](int index){remove(index);});
    QObject::connect(pages,&QTabWidget::currentChanged,this,[this]{
      auto *page=current();
      if (page) page->screen->setFocus();
      reconnect->setEnabled(page && !page->running() && !page->detached);
    });
    QObject::connect(reconnect,&QPushButton::clicked,this,[this]{
      auto *page=current();
      if (page && !page->running() && !page->detached && restart) restart(page);
    });
  }
  void add(Session *page,int source,const terminallogic::SshTarget &target,const QString &site) {
    page->source=source;
    page->label="SSH · "+QString::fromStdString(target.user+"@"+target.host)+":"+QString::number(target.port);
    page->reference=terminalProfiles::ref(site,page->label);
    terminalProfiles::assigned(page->reference).apply(page->screen);
    pages->addTab(page,page->label);
    pages->setCurrentWidget(page);
    page->ended=[this,page](bool clean){mark(page,clean?FscText::tr("Shell closed"):FscText::tr("Disconnected"));};
    mark(page,{});
    show();
    page->screen->setFocus();
  }
  void remove(int index) {
    auto *page=static_cast<Session*>(pages->widget(index));
    if (!page) return;
    page->ended={};
    states.remove(page);
    pages->removeTab(index);
    delete page;
    if (!pages->count()) close();
  }
  void detach(int source) {
    for (int i=0;i<pages->count();++i) {
      auto *page=static_cast<Session*>(pages->widget(i));
      if (page->source==source) {page->detach();mark(page,states.value(page));}
    }
  }
protected:
  void closeEvent(QCloseEvent *event) override {
    for (int i=0;i<pages->count();++i) static_cast<Session*>(pages->widget(i))->stop();
    QWidget::closeEvent(event);
  }
};
}
