#pragma once
#include "previewsource.h"
#include "filepanel.h"
#include <QDockWidget>
#include <QMainWindow>
#include <QTabBar>
#include <QVBoxLayout>
#include <QSettings>

class PreviewDock final : public QDockWidget {
  std::function<FilePanel*()> active;
  std::function<int()> session;
  QTabBar *tabs;
  QTimer delay;
  QVBoxLayout *layout;
  QLabel *hint;
  QPushButton *stop;
  PreviewDialog *content=nullptr;
  quint64 generation=0;
  bool loading=false, restoring=true;
  int preferred;

  void clear(const QString &message) {
    delete content;
    content=nullptr;
    hint->setText(message);
    hint->show();
    stop->hide();
  }
  void fetch() {
    if (!isVisible()) return;
    if (loading || gTransferRunning.load() || engine::insideEngine() || QApplication::activeModalWidget()) {
      delay.start(350);
      return;
    }
    auto *pane=active();
    const auto files=pane->selectedItems();
    const auto *entry=files.size()==1 ? pane->entryNamed(files.first()) : nullptr;
    if (!entry || entry->isDir || entry->isLink || entry->isParent)
      return clear(FscText::tr("Select one file to preview"));
    if (entry->size>64*1024*1024) return clear(FscText::tr("Preview size limit is 64 MiB."));
    const bool remote=pane->isRemote();
    const int tab=tabs->currentIndex(), id=session();
    const auto dir=pane->path();
    const auto version=generation;
    auto current=[&] {
      return version==generation && isVisible() && tabs->currentIndex()==tab && session()==id &&
             pane==active() && pane->path()==dir && pane->isRemote()==remote &&
             (!remote || (!engine::credentialsLocked && id && id==engine::activeSessionId())) &&
             pane->selectedItems()==files;
    };
    if (!current()) return clear(FscText::tr("Preview unavailable"));
    loading=true;
    auto done=qScopeGuard([&]{loading=false;});
    PreviewSource source;
    QString error;
    if (remote) {
      hint->setText(FscText::tr("Loading preview…"));
      stop->show();
      gTransferRunning=true;
    }
    auto release=qScopeGuard([&]{if (remote) gTransferRunning=false;});
    const bool ok=source.load(this,QDir(dir).filePath(files.first()),remote,current,error,true,true);
    if (!current()) return;
    stop->hide();
    if (!ok) return clear(error.isEmpty()?FscText::tr("Preview unavailable"):error);
    content=new PreviewDialog(widget());
    content->setWindowFlags(Qt::Widget);
    content->findChild<QPushButton*>("close")->hide();
    if (!content->load(source.path)) return clear(FscText::tr("Unsupported, damaged or oversized file."));
    hint->hide();
    layout->addWidget(content);
    content->show();
  }
protected:
  void closeEvent(QCloseEvent *event) override {
    QDockWidget::closeEvent(event);
    if (event->isAccepted()) QSettings().setValue("previewDock/visible",false);
  }
  bool eventFilter(QObject *obj,QEvent *event) override {
    if (obj==parentWidget() && event->type()==QEvent::Resize && isVisible()) {
      restoring=true;
      restoreWidth();
    }
    return QDockWidget::eventFilter(obj,event);
  }
  void restoreWidth() {
    QTimer::singleShot(0,this,[this]{
      if (!isVisible() || !restoring) return;
      auto *window=static_cast<QMainWindow*>(parentWidget());
      window->resizeDocks({this},{qMax(120,preferred)},Qt::Horizontal);
      window->layout()->activate();
      restoring=false;
    });
  }
  void resizeEvent(QResizeEvent *event) override {
    QDockWidget::resizeEvent(event);
    if (!restoring && isVisible() && width()>0 && width()!=preferred) {
      // A small screen can temporarily squeeze the dock to leave the
      // central widget at its minimum. Keep the requested width then.
      auto *main=static_cast<QMainWindow*>(parentWidget());
      if (width()<preferred && main->centralWidget()->width()<=main->centralWidget()->minimumSizeHint().width()+1) return;
      preferred=width();
      QSettings().setValue("previewDock/width",preferred);
    }
  }
public:
  PreviewDock(QMainWindow *window,std::function<FilePanel*()> pane,std::function<int()> visible,QTabBar *bar)
    : QDockWidget(FscText::tr("Preview sidebar"),window),active(pane),session(visible),tabs(bar),
      preferred(QSettings().value("previewDock/width",340).toInt()) {
    setObjectName("previewDock");
    setFeatures(QDockWidget::DockWidgetClosable);
    auto *body=new QWidget(this);
    layout=new QVBoxLayout(body);
    hint=new QLabel;
    hint->setTextFormat(Qt::PlainText);
    hint->setWordWrap(true);
    hint->setAlignment(Qt::AlignCenter);
    layout->addWidget(hint,1);
    stop=new QPushButton(FscText::tr("Stop"));
    layout->addWidget(stop);
    setWidget(body);
    delay.setSingleShot(true);
    connect(&delay,&QTimer::timeout,this,[this]{fetch();});
    connect(stop,&QPushButton::clicked,this,[this]{
      ++generation;
      delay.stop();
      clear(FscText::tr("Preview cancelled"));
    });
    connect(tabs,&QTabBar::currentChanged,this,[this]{schedule();});
    connect(this,&QDockWidget::visibilityChanged,this,[this](bool shown){
      if (shown) {
        QSettings().setValue("previewDock/visible",true);
        restoring=true;
        restoreWidth();
      } else restoring=true;
      schedule();
    });
    window->installEventFilter(this);
    window->addDockWidget(Qt::RightDockWidgetArea,this);
    setVisible(QSettings().value("previewDock/visible",false).toBool());
  }
  void schedule() {
    ++generation;
    delay.stop();
    if (!isVisible() && !content && !loading) return;
    clear(FscText::tr("Select one file to preview"));
    if (isVisible()) delay.start(active()->isRemote()?350:60);
  }
};
