#pragma once
#include "logindialog.h"
#include "translations.h"
#include <QDialogButtonBox>
#include <QDir>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QThread>
#include <QStyle>
#include <QVBoxLayout>
#include <atomic>

namespace remoteFolder {
class Picker final : public QDialog {
  bool loading=false;
  std::atomic<bool> cancelled{false};
  void reject() override {
    if (!loading) QDialog::reject();
    else cancelled=true;
  }
public:
  explicit Picker(QWidget *parent):QDialog(parent) {}
  QString choose(engine::ConnectOptions options,QString start) {
    setObjectName("remoteFolderPicker");
    setWindowTitle(FscText::tr("Select server folder"));
    resize(490,400);
    QVBoxLayout layout(this);
    QHBoxLayout nav;
    QPushButton root(FscText::tr("Root directory")),up(FscText::tr("Parent directory"));
    root.setObjectName("folderRoot");
    up.setObjectName("folderUp");
    root.setAutoDefault(false);
    up.setAutoDefault(false);
    nav.addWidget(&root);
    nav.addWidget(&up);
    nav.addStretch();
    layout.addLayout(&nav);
    QLabel path,status;
    path.setObjectName("folderPath");
    status.setObjectName("folderStatus");
    for (auto *label:{&path,&status}) {
      label->setTextFormat(Qt::PlainText);
      label->setWordWrap(true);
    }
    path.setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout.addWidget(&path);
    QListWidget list;
    list.setObjectName("serverFolders");
    list.setAccessibleName(windowTitle());
    layout.addWidget(&list,1);
    layout.addWidget(&status);
    QDialogButtonBox buttons(QDialogButtonBox::Cancel);
    auto *select=buttons.addButton(FscText::tr("Select folder"),QDialogButtonBox::AcceptRole);
    select->setObjectName("chooseServerFolder");
    select->setAutoDefault(false);
    layout.addWidget(&buttons);
    connect(&buttons,&QDialogButtonBox::rejected,this,&Picker::reject);

    // Keep authentication, listings and destruction on one worker. The dialog
    // stays alive when cancelled until the last request has returned.
    QThread io;
    auto *worker=new QObject;
    worker->moveToThread(&io);
    connect(&io,&QThread::finished,worker,&QObject::deleteLater);
    io.start();
    std::shared_ptr<engine::FolderSource> source;
    QString current;
    auto read=[&](QString requested,bool finish) {
      if (loading) return;
      loading=true;
      select->setEnabled(false);
      list.setEnabled(false);
      up.setEnabled(false);
      root.setEnabled(false);
      status.setText(FscText::tr("Loading folders…"));
      QMetaObject::invokeMethod(worker,[&,requested,finish] {
        QString folder=requested;
        if (!source && !cancelled) {
          engine::LoginCallbacks callbacks;
          callbacks.cancelled=[&]{return cancelled.load() || engine::credentialsLocked;};
          callbacks.query=[&](const engine::ServerQuery &query) {
            int answer=query.cancelIndex;
            QMetaObject::invokeMethod(this,[&] {
              if (!cancelled) answer=askServerQuery(this,query);
            },Qt::BlockingQueuedConnection);
            return answer;
          };
          callbacks.prompt=[&](const engine::PromptRequest &request,std::vector<std::string> &answers) {
            bool ok=false;
            QMetaObject::invokeMethod(this,[&] {
              if (!cancelled) ok=showAuthPrompt(this,request,answers);
            },Qt::BlockingQueuedConnection);
            return ok;
          };
          engine::ConnectResult result;
          source=engine::openFolderSource(options,callbacks,result);
          if (folder.isEmpty()) folder=QString::fromStdString(result.currentDir);
          else if (!folder.startsWith('/')) folder=QDir(QString::fromStdString(result.currentDir)).filePath(folder);
        }
        folder=QDir::cleanPath(folder);
        std::vector<std::string> folders;
        const bool ok=!cancelled && engine::readFolders(source,folder.toStdString(),folders);
        QMetaObject::invokeMethod(this,[&,folder,finish,ok,folders=std::move(folders)] {
          loading=false;
          if (cancelled || engine::credentialsLocked) { reject(); return; }
          current=folder;
          path.setText(QString::fromStdString(options.host)+":"+QString::number(options.port)+"  ·  "+folder);
          list.clear();
          root.setEnabled(source && folder!="/");
          up.setEnabled(root.isEnabled());
          list.setEnabled(ok);
          select->setEnabled(ok);
          if (!ok) {
            status.setText(source ? FscText::tr("Cannot read this server folder. Check the path and permissions.") :
                                    FscText::tr("Connection failed"));
            return;
          }
          if (finish) { accept(); return; }
          const auto icon=style()->standardIcon(QStyle::SP_DirIcon);
          for (const auto &name:folders) new QListWidgetItem(icon,QString::fromStdString(name),&list);
          list.sortItems();
          status.setText(FscText::tr("Open a folder or select the current folder."));
          list.setFocus();
          list.clearSelection();
        });
      });
    };
    connect(&root,&QPushButton::clicked,this,[&]{read("/",false);});
    connect(&up,&QPushButton::clicked,this,[&]{read(QDir::cleanPath(current+"/.."),false);});
    connect(&list,&QListWidget::itemActivated,this,[&](QListWidgetItem *item) {
      read(QDir(current).filePath(item->text()),false);
    });
    connect(select,&QPushButton::clicked,this,[&] {
      if (list.selectedItems().isEmpty()) accept();
      else read(QDir(current).filePath(list.selectedItems().first()->text()),true);
    });
    read(start,false);
    const bool accepted=exec()==QDialog::Accepted;
    QMetaObject::invokeMethod(worker,[&]{source.reset();},Qt::BlockingQueuedConnection);
    io.quit();
    io.wait();
    return accepted ? current : QString();
  }
};
}
