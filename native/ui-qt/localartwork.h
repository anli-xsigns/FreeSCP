#pragma once
#include <atomic>
#include <QFileSystemWatcher>
#include <QThreadPool>
#include <QTableView>
#include <QScrollBar>
#include <QTimer>
#include <QImage>
#include <QIcon>
#include <QSet>
#include <QSettings>
#include <QDir>

namespace localArtwork {
QImage image(const QString &path,bool thumbnail);

// Only keep icons for visible rows. A single worker per panel avoids decoding
// entire directories or multiplying requests during rapid scrolls.
class Loader : public QObject {
  QTableView *table=nullptr;
  QFileSystemWatcher watcher;
  QThreadPool worker;
  QTimer timer;
  QString folder;
  QHash<QString,QIcon> ready;
  std::atomic<quint64> generation{0};
  bool icons=false, thumbnails=false, loading=false;
  void schedule() {
    if (!folder.isEmpty() && (icons || thumbnails)) timer.start(60);
  }
  void refresh() {
    if (loading || !table->isVisible() || folder.isEmpty() || !(icons || thumbnails)) return;
    QSet<QString> visible;
    QStringList missing;
    int first=table->rowAt(0);
    if (first<0) return;
    for (int i=first;i<table->model()->rowCount();++i) {
      if (table->rowViewportPosition(i)>=table->viewport()->height()) break;
      const auto index=table->model()->index(i,0);
      const auto name=index.data(PathRole).toString();
      if (name.isEmpty()) continue;
      const auto path=QDir(folder).filePath(name);
      visible.insert(path);
      if (!ready.contains(path) && missing.size()<8) missing.append(path);
    }
    for (auto it=ready.begin();it!=ready.end();) {
      if (visible.contains(it.key())) { ++it; continue; }
      watcher.removePath(it.key());
      it=ready.erase(it);
    }
    if (missing.isEmpty()) return;
    loading=true;
    const auto token=generation.load();
    worker.start([this,token,missing,thumb=thumbnails]{
      QHash<QString,QImage> results;
      for (const auto &path:missing) {
        if (generation.load()!=token) break;
        results.insert(path,image(path,thumb));
      }
      QMetaObject::invokeMethod(this,[this,token,results]{
        loading=false;
        if (generation.load()==token) {
          for (auto it=results.cbegin();it!=results.cend();++it) {
            ready.insert(it.key(),it.value().isNull()?QIcon():QIcon(QPixmap::fromImage(it.value())));
            if (!it.value().isNull()) watcher.addPath(it.key());
          }
          table->viewport()->update();
        }
        schedule();
      },Qt::QueuedConnection);
    });
  }
public:
  static constexpr int PathRole=Qt::UserRole+120;
  Loader() {
    worker.setMaxThreadCount(1);
    timer.setSingleShot(true);
    connect(&timer,&QTimer::timeout,this,[this]{refresh();});
    connect(&watcher,&QFileSystemWatcher::fileChanged,this,[this](const QString &path) {
      ++generation;
      ready.remove(path);
      if (watcher.files().contains(path)) watcher.removePath(path);
      table->viewport()->update();
      schedule();
    });
  }
  ~Loader() { ++generation; worker.waitForDone(); }
  void attach(QTableView *view) {
    table=view;
    connect(table->verticalScrollBar(),&QScrollBar::valueChanged,this,[this]{schedule();});
    configure();
  }
  void configure() {
    icons=QSettings().value("panel/finderIcons",false).toBool();
    thumbnails=QSettings().value("panel/thumbnails",false).toBool();
    reset(folder);
  }
  void reset(QString path) {
    ++generation;
    timer.stop();
    if (!watcher.files().isEmpty()) watcher.removePaths(watcher.files());
    ready.clear();
    folder=path;
    if (table) table->viewport()->update();
    schedule();
  }
  QIcon icon(const QModelIndex &index) {
    if (folder.isEmpty() || !(icons || thumbnails)) return {};
    const auto name=index.data(PathRole).toString();
    if (name.isEmpty()) return {};
    const auto path=QDir(folder).filePath(name);
    if (!ready.contains(path) && !loading && !timer.isActive()) schedule();
    return ready.value(path);
  }
};
}
