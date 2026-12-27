#include "deletionreview.h"
#include "synclog.h"
//---------------------------------------------------------------------------
// keepuptodate.cpp — see keepuptodate.h.
//
// The local tree is polled (path, size, time of every entry): portable, and it also sees a file
// rewritten in place, which directory-change notifications do not report on every platform. Each
// difference is synchronized through the engine's own Synchronize (local -> remote), restricted to
// the directories that changed (keeplogic.h), on a worker thread so Stop stays responsive.
//---------------------------------------------------------------------------
#include "translations.h"
#include "synclabels.h"
#include "keepuptodate.h"

#include <QCheckBox>
#include <QCloseEvent>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QThread>
#include <QPointer>
#include <QApplication>
#include <QMessageBox>
#include <QVBoxLayout>
#include <algorithm>
#include <memory>
#include <thread>

#include "enginebridge.h"
#include "keeplogic.h"
#include "syncsettings.h"
#include "syncexclusions.h"
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <atomic>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include "uicommon.h"

namespace {

keeplogic::Snapshot takeSnapshot(const QString & root, bool subdirs, int * entries, bool existing=false)
{
  keeplogic::Snapshot snap;
  const QDir base(root);
  QDirIterator it(root, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                  subdirs ? QDirIterator::Subdirectories : QDirIterator::NoIteratorFlags);
  while (it.hasNext())
  {
    it.next();
    const QFileInfo fi = it.fileInfo();
    keeplogic::Stamp st;
    if (existing) {
      struct stat info{};
      if (::lstat(QFile::encodeName(fi.filePath()).constData(),&info)==0) st.inode=info.st_ino;
    }
    st.isDir = fi.isDir() && !fi.isSymLink();
    st.size = st.isDir ? 0 : fi.size();
    st.mtimeMs = fi.lastModified().toMSecsSinceEpoch();
    snap[s8(base.relativeFilePath(fi.filePath()))] = st;
  }
  if (entries) *entries = static_cast<int>(snap.size());
  return snap;
}

class KeepDialog : public QDialog
{
public:
  KeepDialog(QWidget * parent, const KeepUpToDateContext & ctx) : QDialog(parent), FCtx(ctx)
  {
    setWindowTitle(FscText::tr("Keep remote directory up to date"));
    resize(620, 460);
    auto * lay = new QVBoxLayout(this);

    auto * watchLabel = new QLabel(FscText::tr("&Watch for changes in the local directory:"));
    lay->addWidget(watchLabel);
    auto * localRow = new QHBoxLayout;
    FLocal = new QLineEdit(ctx.localDir); FLocal->setObjectName("local"); watchLabel->setBuddy(FLocal);
    auto * browse = new QPushButton(FscText::tr("B&rowse\xE2\x80\xA6"));
    localRow->addWidget(FLocal, 1); localRow->addWidget(browse);
    lay->addLayout(localRow);
    if (auto * l = qobject_cast<QLabel *>(lay->itemAt(0)->widget())) l->setBuddy(FLocal);
    auto * remoteLabel = new QLabel(FscText::tr("…and automatically reflect them on the &remote directory:"));
    FRemote = new QLineEdit(ctx.remoteDir); FRemote->setObjectName("remote");
    remoteLabel->setBuddy(FRemote);
    lay->addWidget(remoteLabel); lay->addWidget(FRemote);

    auto * opts = new QGroupBox(FscText::tr("Synchronize options"));
    auto * ol = new QVBoxLayout(opts);
    QSettings s;
    FDelete = new QCheckBox(FscText::tr("&Delete files (a file removed locally is removed on the server)")); FDelete->setObjectName("delete");
    FDelete->setChecked(s.value("keepuptodate/delete", false).toBool());
    FSubdirs = new QCheckBox(FscText::tr("Update &subdirectories")); FSubdirs->setObjectName("subdirs");
    FSubdirs->setChecked(s.value("keepuptodate/subdirs", true).toBool());
    FInitial = new QCheckBox(FscText::tr("Synchronize the whole directory when &starting")); FInitial->setObjectName("initial");
    FInitial->setChecked(s.value("keepuptodate/initial", false).toBool());
    FExisting=new QCheckBox(FscText::tr("Only update existing files"));
    FExisting->setObjectName("existingOnly");
    FExisting->setEnabled(engine::editorSftp());
    FMasks=new QLineEdit;
    FMasks->setObjectName("existingMasks");
    FMasks->setPlaceholderText(FscText::tr("No exclusions"));
    auto *info=new QLabel;
    info->setWordWrap(true);
    auto update=[this,info] {
      const bool enabled=FExisting->isChecked();
      FDelete->setEnabled(!enabled && !FWatching);
      FMasks->setVisible(enabled);
      info->setVisible(enabled || !FExisting->isEnabled());
      info->setText(enabled ? FscText::tr("SFTP in-place updates only. Deletions are off. An interruption can leave a partial file. Exclude rules:")
                            : FscText::tr("Updating only existing files requires SFTP."));
    };
    connect(FExisting,&QCheckBox::toggled,this,update);
    auto restore=[this] {
      QSettings s;
      const auto key=pairKey();
      FExisting->setChecked(FExisting->isEnabled() && s.value(key+"/enabled",false).toBool());
      FMasks->setText(s.value(key+"/exclude",directorySync::loadOptions(FCtx.profileKey).exclusions.join("; ")).toString());
    };
    connect(FLocal,&QLineEdit::textChanged,this,restore);
    connect(FRemote,&QLineEdit::textChanged,this,restore);
    restore();
    update();
    ol->addWidget(FExisting);
    ol->addWidget(info);
    ol->addWidget(FMasks);
    ol->addWidget(FDelete); ol->addWidget(FSubdirs); ol->addWidget(FInitial);
    lay->addWidget(opts);

    FLog = new QListWidget; FLog->setObjectName("log");
    FLog->setAlternatingRowColors(true);
    lay->addWidget(FLog, 1);
    FStatus = new QLabel(FscText::tr("Not watching.")); FStatus->setStyleSheet("color: gray;");
    lay->addWidget(FStatus);

    auto * btns = new QHBoxLayout;
    FStart = new QPushButton(FscText::tr("&Start")); FStart->setDefault(true);
    FStop = new QPushButton(FscText::tr("S&top")); FStop->setEnabled(false);
    FClose = new QPushButton(FscText::tr("&Close"));
    btns->addStretch(1); btns->addWidget(FStart); btns->addWidget(FStop); btns->addWidget(FClose);
    lay->addLayout(btns);

    FHide=new QPushButton(FscText::tr("Keep running"));
    FHide->setObjectName("watchHide");
    FPause=new QPushButton(FscText::tr("Pause"));
    FPause->setObjectName("watchPause");
    for (auto *button:{FPause,FHide}) {
      btns->insertWidget(1,button);
      button->setEnabled(false);
    }
    connect(FHide,&QPushButton::clicked,this,[this]{ done(2); });
    connect(FPause,&QPushButton::clicked,this,[this]{
      FPaused=!FPaused;
      FPause->setText(FPaused?FscText::tr("Resume"):FscText::tr("Pause"));
      setStatus();
    });
    FStart->setObjectName("watchStart");
    FStop->setObjectName("watchStop");
    FTimer = new QTimer(this);
    connect(FTimer, &QTimer::timeout, this, [this] { poll(); });
    connect(FStart, &QPushButton::clicked, this, [this] { start(); });
    connect(FStop, &QPushButton::clicked, this, [this] { stop(); });
    connect(FClose, &QPushButton::clicked, this, [this] { close(); });
    connect(browse, &QPushButton::clicked, this, [this] {
      const QString d = QFileDialog::getExistingDirectory(this, "Local directory to watch", FLocal->text());
      if (!d.isEmpty()) FLocal->setText(d);
    });
  }

  void start()
  {
    if (FWatching) return;
    FRoot = QDir::cleanPath(FLocal->text().trimmed());
    FRemoteRoot = FRemote->text().trimmed();
    while (FRemoteRoot.size() > 1 && FRemoteRoot.endsWith('/')) FRemoteRoot.chop(1);
    if (FRoot.isEmpty() || !QFileInfo(FRoot).isDir())
    { appMessage(this, windowTitle(), FscText::tr("The local directory \"%1\" does not exist.").arg(FLocal->text())); return; }
    if (FRemoteRoot.isEmpty()) { appMessage(this, windowTitle(), "Enter the remote directory."); return; }
    if (FExisting->isChecked() && (!engine::editorSftp() || !FRemoteRoot.startsWith('/') ||
        !FOptions.setExclusions(FMasks->text()))) {
      appMessage(this,windowTitle(),FscText::tr("Check the SFTP connection, absolute target path and exclusion rules."));
      return;
    }
    // the remote directory must exist and be readable before anything is deleted or uploaded on its account
    if (!FCtx.acquire || !FCtx.acquire()) { appMessage(this, windowTitle(), "Another operation is running. Try again when it has finished."); return; }
    std::string err;
    engine::listRemoteDir(s8(FRemoteRoot), &err);
    if (FCtx.release) FCtx.release();
    if (!err.empty()) { appMessage(this, windowTitle(), FscText::tr("The remote directory \"%1\" cannot be opened:\n\n%2").arg(FRemoteRoot, u8(err))); return; }

    QSettings s;
    s.setValue("keepuptodate/delete", FDelete->isChecked()); s.setValue("keepuptodate/subdirs", FSubdirs->isChecked());
    s.setValue("keepuptodate/initial", FInitial->isChecked());
    s.setValue(pairKey()+"/enabled",FExisting->isChecked());
    if (FExisting->isChecked()) s.setValue(pairKey()+"/exclude",FMasks->text());
    FSession=engine::activeSessionId();
    FWaiting=false;
    FCancel=false;
    FPending.clear();
    FRetry.clear();
    FWatching = true; FStopping = false;
    for (QWidget * w : std::initializer_list<QWidget *>{ FLocal, FRemote, FDelete, FSubdirs, FInitial, FStart, FExisting, FMasks }) w->setEnabled(false);
    FPause->setEnabled(true);
    FHide->setEnabled(true);
    FStop->setEnabled(true);
    int n = 0;
    FSnapshot = takeSnapshot(FRoot, FSubdirs->isChecked(), &n, FExisting->isChecked());
    line(QString("Watching %1 (%2 entries) -> %3").arg(FRoot).arg(n).arg(FRemoteRoot));
    setStatus();
    FTimer->start(1000);
    if (FInitial->isChecked()) {
      if (FExisting->isChecked()) updateFiles(FSnapshot);
      else synchronize(std::vector<std::string>{ std::string() });
    }
  }

  void stop()
  {
    if (!FWatching) return;
    FPaused=false;
    FPause->setEnabled(false);
    FPause->setText(FscText::tr("Pause"));
    FHide->setEnabled(false);
    FTimer->stop();
    FCancel=true;
    if (FBusy) { FStopping = true; FStatus->setText(FscText::tr("Stopping after the current synchronization\xE2\x80\xA6")); FStop->setEnabled(false); return; }
    FWatching = false; FStopping = false;
    for (QWidget * w : std::initializer_list<QWidget *>{ FLocal, FRemote, FDelete, FSubdirs, FInitial, FStart, FExisting, FMasks }) w->setEnabled(true);
    FStop->setEnabled(false);
    FDelete->setEnabled(!FExisting->isChecked());
    FExisting->setEnabled(engine::editorSftp());
    line("Stopped.");
    setStatus();
    if (FCloseWhenStopped) accept();
  }

  bool watching() const {return FWatching;}
  int session() const {return FSession;}
  QString description() const {
    return FscText::tr("%1 → %2 · %3 errors").arg(FRoot,FRemoteRoot).arg(FErrors)
      +(FPaused?FscText::tr(" (paused)"):FWaiting?FscText::tr(" (waiting for original session)"):QString());
  }

  // scripted runs
  void startSoonAndStopAfter(int ms)
  {
    QTimer::singleShot(50, this, [this] { start(); if (!FWatching) { reject(); } });
    QTimer::singleShot(ms, this, [this] { FCloseWhenStopped = true; if (FWatching) stop(); else accept(); });
  }
  QStringList logLines() const { QStringList out; for (int i = 0; i < FLog->count(); ++i) out << FLog->item(i)->text(); return out; }

protected:
  void closeEvent(QCloseEvent * e) override
  {
    if (FWatching) { FCloseWhenStopped = true; stop(); if (FWatching) { e->ignore(); return; } }
    e->accept();
  }
  void reject() override { close(); }      // Escape: stop first

private:
  void line(const QString & text)
  {
    const QString l = QDateTime::currentDateTime().toString("HH:mm:ss") + "  " + text;
    FLog->addItem(l); FLog->scrollToBottom();
    while (FLog->count() > 2000) delete FLog->takeItem(0);
    if (FCtx.log) FCtx.log("[keep up to date] " + text);
  }
  void setStatus()
  {
    if (FPaused) {FStatus->setText(description());return;}
    FStatus->setText(!FWatching ? QString("Not watching.")
                     : QString("Watching for changes\xE2\x80\xA6  %1 change(s) synchronized, %2 error(s).").arg(FDone).arg(FErrors));
  }

  void poll()
  {
    if (!FWatching || FBusy || FStopping || FPaused || engine::credentialsLocked) return;
    if (QApplication::activeModalWidget() && QApplication::activeModalWidget()!=this) return;
    if (engine::insideEngine() || (FCtx.networkWaiting && FCtx.networkWaiting())) return;
    FWaiting=engine::activeSessionId()!=FSession;
    if (FWaiting || !engine::remoteConnected()) {
      if (!FWaiting || engine::sessionIndex(FSession)<0) { ++FErrors; line(FscText::tr("Watch session disconnected")); stop(); }
      return;
    }
    if (!QFileInfo(FRoot).isDir()) { line("The local directory is gone."); ++FErrors; stop(); return; }
    QElapsedTimer t; t.start();
    keeplogic::Snapshot now = takeSnapshot(FRoot, FSubdirs->isChecked(), nullptr, FExisting->isChecked());
    FTimer->setInterval(qBound(1000, int(t.elapsed()) * 20, 30000));     // a big tree is scanned less often
    if (FExisting->isChecked()) {
      if (now==FSnapshot) { FPending.clear(); return; }
      if (now!=FPending) { FPending=now; return; }
      keeplogic::Snapshot changed;
      for (const auto &[name,stamp] : now) {
        auto old=FSnapshot.find(name);
        if (old==FSnapshot.end() || !(old->second==stamp)) changed.emplace(name,stamp);
      }
      if (changed.empty() || updateFiles(changed)) {
        FSnapshot=std::move(now);
        FPending.clear();
      }
      return;
    }
    std::vector<std::string> roots = keeplogic::changedRoots(FSnapshot, now);
    if (!roots.empty())
    {
      // A file still being written changes again at the next poll: wait until two polls agree.
      if (!(now == FPending)) { FPending = now; return; }
      FPending.clear();
      FSnapshot = now;
    }
    // Directories whose synchronization failed are tried again - those only, never "everything"
    // (with "Delete files" that would remove remote files in directories that never changed) -
    // and not more often than every ten seconds.
    if (!FRetry.empty() && (!roots.empty() || FRetryTimer.elapsed() >= 10000))
    {
      for (const std::string & r : FRetry)
      {
        std::string d = r;      // a directory that is gone meanwhile: its nearest ancestor that exists
        while (!d.empty() && !QFileInfo(FRoot + "/" + u8(d)).isDir()) d = keeplogic::parentOf(d);
        roots.push_back(d);
      }
      FRetry.clear();
      std::sort(roots.begin(), roots.end());
      roots.erase(std::unique(roots.begin(), roots.end()), roots.end());
      std::vector<std::string> minimal;
      for (const std::string & d : roots)
      {
        bool covered = false;
        for (const std::string & o : roots) if (o != d && keeplogic::covers(o, d)) { covered = true; break; }
        if (!covered) minimal.push_back(d);
      }
      roots = minimal;
    }
    if (roots.empty()) return;
    synchronize(roots);
  }

  QString pairKey() const {
    const QJsonArray parts{FCtx.profileKey,FCtx.endpoint,QDir::cleanPath(FLocal->text().trimmed()),
                           QDir::cleanPath(FRemote->text().trimmed())};
    return "keepuptodate/existing/"+QString::fromLatin1(QCryptographicHash::hash(
      QJsonDocument(parts).toJson(QJsonDocument::Compact),QCryptographicHash::Sha256).toHex());
  }

  bool updateFiles(const keeplogic::Snapshot &files) {
    if (!FCtx.acquire || !FCtx.acquire()) return false;
    FBusy=true;
    FStatus->setText(FscText::tr("Updating existing SFTP files…"));
    const directorySync::Exclusions exclude(FOptions.exclusions);
    std::thread([this,files,exclude] {
      syncLog::Run record(syncLog::Watch,FRoot,FRemoteRoot);
      QStringList lines;
      int done=0,errors=0;
      for (const auto &[name,stamp] : files) {
        if (FCancel) { record.add(u8(name),1,syncLog::Cancelled); continue; }
        if (stamp.isDir) continue;
        const auto path=u8(name);
        const auto parts=path.split('/');
        bool skip=false;
        QString prefix;
        for (int i=0;i<parts.size();++i) {
          prefix+=(i?"/":"")+parts[i];
          if (!exclude.rule(prefix,i+1<parts.size()).isEmpty()) { skip=true; break; }
        }
        if (skip) { record.add(path,1,syncLog::Excluded); continue; }
        const auto source=QDir(FRoot).filePath(path);
        const auto target=QDir(FRemoteRoot).filePath(path);
        int fd=::open(QFile::encodeName(FRoot).constData(),O_DIRECTORY|O_NOFOLLOW|O_RDONLY|O_CLOEXEC);
        for (int i=0;i<parts.size() && fd>=0;++i) {
          const int next=::openat(fd,QFile::encodeName(parts[i]).constData(),O_NOFOLLOW|O_RDONLY|O_NONBLOCK|O_CLOEXEC|
                                  (i+1<parts.size()?O_DIRECTORY:0));
          ::close(fd);
          fd=next;
        }
        struct stat info{};
        bool changed=false;
        std::string error;
        if (fd<0 || ::fstat(fd,&info)!=0 || !S_ISREG(info.st_mode) || info.st_ino!=stamp.inode ||
            info.st_size!=stamp.size || QFileInfo(source).lastModified().toMSecsSinceEpoch()!=stamp.mtimeMs)
          error="Local file changed or is not a regular file";
        else if (!FCancel && !engine::updateExisting(FSession,s8(target),fd,stamp.size,changed,error) && error.empty())
          error="Target unavailable";
        if (fd>=0) ::close(fd);
        record.add(path,1,!error.empty()?syncLog::Failed:changed?syncLog::Done:
                   FCancel?syncLog::Cancelled:syncLog::Skipped);
        if (!error.empty()) {
          ++errors;
          lines<<FscText::tr("Skipped or failed: %1 — %2").arg(path,u8(error).section('\n',0,0));
        } else if (changed) {
          ++done;
          lines<<FscText::tr("Updated %1").arg(path);
        }
      }
      record.save();
      QMetaObject::invokeMethod(this,[this,lines,done,errors] {
        if (FCtx.release) FCtx.release();
        for (const auto &item : lines) line(item);
        FDone+=done;
        FErrors+=errors;
        FBusy=false;
        setStatus();
        if (FStopping) stop();
      },Qt::QueuedConnection);
    }).detach();
    return true;
  }

  void synchronize(const std::vector<std::string> & roots)
  {
    if (!FCtx.acquire || !FCtx.acquire()) { line("Another operation is running: will retry."); FRetry = roots; FRetryTimer.start(); return; }
    FBusy = true;
    FStatus->setText(FscText::tr("Synchronizing\xE2\x80\xA6"));
    const std::string local = s8(FRoot), remote = s8(FRemoteRoot);
    const bool del = FDelete->isChecked(), subdirs = FSubdirs->isChecked();
    struct Result { QStringList lines; int done = 0, errors = 0; std::vector<std::string> failed; };
    auto result = std::make_shared<Result>();
    std::thread([this, roots, local, remote, del, subdirs, result] {
      syncLog::Run record(syncLog::Watch,u8(local),u8(remote));
      for (const std::string & rel : roots)
      {
        const std::string l = rel.empty() ? local : local + "/" + rel;
        const std::string r = rel.empty() ? remote : (remote == "/" ? "/" + rel : remote + "/" + rel);
        const QString where = rel.empty() ? QString() : u8(rel) + "/";
        std::string err;
        // A local directory that is not on the server yet (it was there before watching started, or
        // its upload failed): there is nothing to compare with - upload it, from the highest
        // directory that is missing. Never fall back to synchronizing a parent: with "Delete
        // files" that would remove remote files in directories nothing changed in.
        if (!rel.empty())
        {
          std::string probe;
          engine::listRemoteDir(r, &probe);
          if (!probe.empty())
          {
            std::string child = rel, anc = keeplogic::parentOf(rel), ancRemote;
            bool found = false;
            for (;;)
            {
              ancRemote = anc.empty() ? remote : (remote == "/" ? "/" + anc : remote + "/" + anc);
              std::string e2; engine::listRemoteDir(ancRemote, &e2);
              if (e2.empty()) { found = true; break; }
              if (anc.empty()) break;
              child = anc; anc = keeplogic::parentOf(anc);
            }
            std::string upErr;
            if (found && engine::uploadToRemote(local + "/" + child, ancRemote, &upErr)) { record.add(u8(child),1,syncLog::Done); result->lines << "Upload  " + u8(child) + "/"; ++result->done; }
            else { record.add(u8(child),1,syncLog::Failed); result->lines << "Error in " + where + ": " + u8(found ? upErr : probe).section('\n', 0, 0); ++result->errors; result->failed.push_back(rel); }
            continue;
          }
        }
        const std::vector<engine::SyncItem> items = engine::synchronizeCollect(l, r, 0, del, &err, subdirs);
        if (!err.empty()) { record.add(where,0,syncLog::Listing); result->lines << "Error in " + (where.isEmpty() ? QString("the directory") : where) + ": " + u8(err).section('\n', 0, 0); ++result->errors; result->failed.push_back(rel); engine::synchronizeRelease(); continue; }
        if (!items.empty())
        {
          std::string applyErr;
          const bool permitted=deletionReview::unattended(deletionReview::changes(items,u8(l),u8(r),true));
          if (!permitted) applyErr=deletionReview::reason().toStdString();
          const bool ok = permitted && engine::synchronizeApply(&applyErr);
          record.batch(items,ok,where);
          for (const engine::SyncItem & it : items)
            result->lines << QString("%1  %2%3%4").arg(QString::fromUtf8(actionLabel(it.action, false)), where, u8(it.name), it.isDir ? "/" : "");
          if (ok) result->done += static_cast<int>(items.size());
          else { result->lines << "Error: " + u8(applyErr).section('\n', 0, 0); ++result->errors; result->failed.push_back(rel); }
        }
        engine::synchronizeRelease();
      }
      record.save(!result->failed.empty());
      QMetaObject::invokeMethod(this, [this, result] {
        if (FCtx.release) FCtx.release();
        for (const QString & l : result->lines) line(l);
        FDone += result->done; FErrors += result->errors;
        FBusy = false;
        if (!result->failed.empty()) { FRetry = result->failed; FRetryTimer.start(); }
        setStatus();
        if (FStopping) stop();
      }, Qt::QueuedConnection);
    }).detach();
  }

  KeepUpToDateContext FCtx;
  QLineEdit * FLocal, * FRemote, *FMasks;
  QCheckBox *FExisting;
  std::atomic<bool> FCancel{false};
  int FSession=0;
  directorySync::Options FOptions;
  QCheckBox * FDelete, * FSubdirs, * FInitial;
  QListWidget * FLog;
  QLabel * FStatus;
  QPushButton * FStart, * FStop, * FClose, *FHide, *FPause;
  bool FPaused=false,FWaiting=false;
  QTimer * FTimer;
  QString FRoot, FRemoteRoot;
  keeplogic::Snapshot FSnapshot, FPending;
  std::vector<std::string> FRetry;      // directories to synchronize again after an error
  QElapsedTimer FRetryTimer;
  bool FWatching = false, FBusy = false, FStopping = false, FCloseWhenStopped = false;
  int FDone = 0, FErrors = 0;
};

QList<QPointer<KeepDialog>> watchers;
void present(KeepDialog *d) {
  d->exec();
  if (!d->watching()) {
    watchers.removeAll(d);
    d->deleteLater();
  }
}
} // namespace

QStringList activeWatches() {
  QStringList info;
  for (const auto &d:watchers) if (d && d->watching()) info<<d->description();
  return info;
}
bool reopenWatch(int session) {
  for (auto d:watchers) if (d && d->watching() && d->session()==session) {
    present(d);
    return true;
  }
  return false;
}
void stopWatches() {
  const auto current=watchers;
  for (auto d:current) if (d && d->watching()) d->stop();
  while (!activeWatches().isEmpty()) {
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents,30);
    QThread::msleep(10);
  }
}
bool reviewWatches(QWidget *parent) {
  auto info=activeWatches();
  if (info.isEmpty()) return true;
  QMessageBox box(QMessageBox::Question,FscText::tr("Stop active watches before quitting?"),QString(),
                  QMessageBox::Yes|QMessageBox::Cancel,parent);
  box.setTextFormat(Qt::PlainText);
  box.setText(info.join('\n'));
  box.setDefaultButton(QMessageBox::Cancel);
  if (box.exec()!=QMessageBox::Yes) return false;
  stopWatches();
  return true;
}

void showKeepUpToDateDialog(QWidget * parent, const KeepUpToDateContext & context)
{
  if (reopenWatch(engine::activeSessionId())) return;
  watchers.removeIf([](auto d){if (d && !d->watching()) d->deleteLater(); return !d || !d->watching();});
  auto &d=*new KeepDialog(parent,context);
  watchers.append(&d);
  const QString dir = qEnvironmentVariable("WINSCP_DIALOG_SHOTS");
  bool okMs = false; const int ms = qEnvironmentVariable("WINSCP_KEEP_MS").toInt(&okMs);
  if (okMs && ms > 0)
  {
    QTimer::singleShot(30, &d, [&d] { applyDialogPresets(d, "keepuptodate"); });
    d.startSoonAndStopAfter(ms);
    if (!dir.isEmpty()) QTimer::singleShot(qMax(300, ms - 300), &d, [&d, dir] { d.grab().save(dir + "/keepuptodate.png"); });
    present(&d);
    for (const QString & l : d.logLines()) fprintf(stdout, "[keep] %s\n", l.toUtf8().constData());
    fflush(stdout);
    return;
  }
  if (!dir.isEmpty() || uiScripted())      // a scripted run without WINSCP_KEEP_MS: render and close
  {
    QTimer::singleShot(250, &d, [&d, dir] { if (!d.isVisible()) return; if (!dir.isEmpty()) d.grab().save(dir + "/keepuptodate.png"); d.close(); });
  }
  present(&d);
}
