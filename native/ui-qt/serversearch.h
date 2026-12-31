#pragma once
#include "searchfilters.h"
#include <QDialog>
#include <QLabel>
#include <QTreeWidget>
#include <QPushButton>
#include <QTimer>
#include <atomic>
#include <mutex>
#include <future>

namespace serverSearch {
struct Target { int id; QString title,root; };
struct Hit {
  QString path;
  qint64 line=0;
  QString excerpt;
};

// Search incrementally, keeping only a short overlap. Do not publish matches
// until the whole file has been validated as UTF-8 and transferred in full.
inline QList<Hit> textHits(const engine::FoundFile &file,const SearchFilters &query,
                           const engine::SearchRead &read,const std::atomic<bool> &stop,int room) {
  const auto path=QString::fromStdString(file.path);
  auto skipped=[&](QString reason){return QList<Hit>{{path,0,reason}};};
  if (file.size>query.limit) return skipped(FscText::tr("Too large"));
  if (file.size==0) return {};
  if (file.size<0) return skipped(FscText::tr("Unreadable"));
  QStringDecoder decoder(QStringDecoder::Utf8);
  QString tail;
  QList<Hit> found;
  bool binary=false;
  qint64 line=1;
  const auto sensitivity=query.sensitive?Qt::CaseSensitive:Qt::CaseInsensitive;
  auto consume=[&](const char *data,std::size_t n) {
    if (binary || stop) return;
    const auto bytes=QByteArray::fromRawData(data,qsizetype(n));
    QString chunk=decoder(bytes);
    if (bytes.contains('\0') || decoder.hasError()) {binary=true;return;}
    qsizetype start=0;
    while (start<chunk.size() && !stop && found.size()<=room) {
      const auto end=chunk.indexOf('\n',start);
      auto segment=tail+chunk.mid(start,end<0?-1:end-start);
      qsizetype offset=0;
      while (!stop && found.size()<=room) {
        auto pos=segment.indexOf(query.needle,offset,sensitivity);
        if (pos<0) break;
        found.append({path,line,segment.mid(qMax<qsizetype>(0,pos-48),160).simplified()});
        offset=pos+query.needle.size();
      }
      if (end<0) {
        tail=segment.mid(qMax(offset,segment.size()-query.needle.size()+1));
        break;
      }
      tail.clear();
      start=end+1;
      ++line;
    }
  };
  if (!read(file.path,file.size,consume)) return stop?QList<Hit>{}:skipped(FscText::tr("Unreadable"));
  const QString end=decoder(QByteArray(" "));
  Q_UNUSED(end);
  if (binary || decoder.hasError()) return skipped(FscText::tr("Binary or invalid UTF-8"));
  return found;
}
struct Job {
  Target target;
  engine::SearchProbe probe;
  std::atomic<bool> stop{false};
  std::atomic<int> directories{0},errors{0},matches{0},skipped{0};
  std::mutex mutex;
  QList<Hit> pending;
  QString failedPath;
  bool started=false,finished=false;
  std::future<void> task;
  void cancel() { if (!finished) engine::interruptStorage(stop); }
  void run(const SearchFilters &spec,const std::string &mask,bool recurse) {
    auto visit=[&](const engine::StorageList &list,const engine::SearchRead &read) {
      QStringList todo{target.root};
      while (!todo.isEmpty() && !stop && !engine::credentialsLocked) {
        const auto dir=todo.takeLast();
        std::string reason;
        const auto rows=list(dir.toStdString(),&reason);
        ++directories;
        if (!reason.empty()) {
          if (!stop) {
            ++errors;
            std::lock_guard<std::mutex> lock(mutex);
            failedPath=dir;
          }
          continue;
        }
        std::vector<bool> include;
        const bool directoryMask=mask.find('/')!=std::string::npos;
        // A plain name pattern must match folder names too. Explicit folder
        // masks retain the engine semantics for exclusions and traversal.
        auto candidates=rows;
        if (!directoryMask) for (auto &entry:candidates) if (entry.isDir) {
          entry.isDir=false;
          entry.size=0;
        }
        if (!engine::matchFileMask(mask,candidates,include,&reason)) {++errors;break;}
        for (size_t i=0;i<rows.size() && !stop;++i) {
          const auto &e=rows[i];
          auto name=QString::fromStdString(e.name);
          if (e.isParent || name.isEmpty() || name=="." || name==".." ||
              name.contains('/') || name.contains(QChar::Null)) continue;
          const auto path=QDir(dir).filePath(name);
          if (e.isDir && !e.isLink && recurse && (!directoryMask || include[i])) todo.append(path);
          if (!include[i]) continue;
          engine::FoundFile file{path.toStdString(),dir.toStdString(),e.name,e.isDir?0:e.size,
                                 e.isDir,e.isLink,e.mtimeSecs,e.modified};
          if (!spec.accepts(file)) continue;
          if (!spec.needle.isEmpty() && (file.isDir || file.link)) continue;
          if (matches+skipped>50000 && !spec.needle.isEmpty()) return;
          auto hits=spec.needle.isEmpty()?QList<Hit>{{path,0,{}}}:textHits(file,spec,read,stop,50000-matches.load()-skipped.load());
          if (hits.isEmpty()) continue;
          std::lock_guard<std::mutex> lock(mutex);
          for (const auto &hit:hits) {
            if (!hit.line && !hit.excerpt.isEmpty()) ++skipped;
            else ++matches;
            if (matches+skipped<=50000) pending.append(hit);
          }
        }
      }
    };
    try {
      if (!probe || !probe(target.root.toStdString(),false,stop,{},visit) || engine::credentialsLocked) ++errors;
    } catch (...) {++errors;}
  }
};

class Dialog final : public QDialog {
  QTimer timer;
  QList<Target> targets;
  std::function<bool(int,QString,int)> jump;
  QList<std::shared_ptr<Job>> jobs;
  QHash<int,QTreeWidgetItem*> rows;
  QHash<int,QPushButton*> cancel;
  QPushButton *start=new QPushButton(FscText::tr("Start"));
  QPushButton *stop=new QPushButton(FscText::tr("Stop"));
  QPushButton *go=new QPushButton(FscText::tr("Show in file list"));
  QLabel *summary=new QLabel;
  void enabled(bool idle) {
    start->setEnabled(idle);
    stop->setEnabled(!idle);
    filters.box->setEnabled(idle);
    recursive->setEnabled(idle);
    mask->setEnabled(idle);
    for (auto *row:rows) {
      row->setFlags(row->flags().setFlag(Qt::ItemIsUserCheckable,idle));
      servers->itemWidget(row,1)->setEnabled(idle);
      if (idle) servers->itemWidget(row,3)->setEnabled(false);
    }
  }
  SearchFilters spec;
  std::string pattern;
  void tick() {
    int omitted=0,count=0,done=0,active=0,errors=0,cancelled=0,dirs=0;
    for (const auto &job:jobs) {
      auto *row=rows.value(job->target.id);
      if (!job->started && !job->stop && active<2) {
        job->started=true;
        auto *worker=job.get();
        job->task=std::async(std::launch::async,[worker,query=spec,m=pattern,r=recursive->isChecked()]{
          worker->run(query,m,r);
        });
      }
      if (!job->finished && ((!job->started && job->stop) ||
          (job->started && job->task.wait_for(std::chrono::seconds(0))==std::future_status::ready))) {
        if (job->started) job->task.get();
        job->probe={};
        job->finished=true;
        cancel[job->target.id]->setEnabled(false);
      }
      if (job->finished) ++done;
      else if (job->started) ++active;
      QList<Hit> batch;
      QString failure;
      {
        std::lock_guard<std::mutex> lock(job->mutex);
        batch.swap(job->pending);
        failure=job->failedPath;
      }
      if (job->errors && !job->stop) row->setToolTip(2,failure.isEmpty()?
          FscText::tr("Background connection unavailable."):Qt::convertFromPlainText(FscText::tr("Cannot list folder: %1").arg(failure)));
      for (auto &hit:batch) {
        if (results->topLevelItemCount()>=50000) break;
        auto *item=new QTreeWidgetItem(results,{job->target.title,hit.path,
            hit.line?QString::number(hit.line):QString(),hit.excerpt});
        item->setData(0,Qt::UserRole,job->target.id);
      }
      auto state=job->stop ? FscText::tr("Cancelled") : job->finished ?
          (job->errors?FscText::tr("Incomplete"):FscText::tr("Completed")) :
          job->started?FscText::tr("Searching…"):FscText::tr("Waiting");
      row->setText(2,state+" · "+FscText::tr("%1 folders, %2 matches, %3 errors")
          .arg(job->directories.load()).arg(job->matches.load()).arg(job->errors.load())+
          (job->skipped?FscText::tr(" · Skipped: %1").arg(job->skipped.load()):QString()));
      omitted+=job->skipped;
      count+=job->matches;
      dirs+=job->directories;
      errors+=job->errors;
      cancelled+=job->stop;
    }
    auto total=FscText::tr("%1 of %2 servers").arg(done).arg(jobs.size())+" · "+
        FscText::tr("%1 folders, %2 matches, %3 errors").arg(dirs).arg(count).arg(errors);
    if (omitted) total+=FscText::tr(" · Skipped: %1").arg(omitted);
    if (cancelled || errors || omitted || count>50000) total+=" · "+FscText::tr("Partial results");
    if (count+omitted>50000) total+=" · "+FscText::tr("Showing the first 50,000 rows");
    summary->setText(total);
    if (done==jobs.size()) {timer.stop();enabled(true);}
  }
public:
  FilterForm filters;
  QLineEdit *mask=new QLineEdit("*");
  QCheckBox *recursive=new QCheckBox(FscText::tr("Include subfolders"));
  QTreeWidget *servers=new QTreeWidget,*results=new QTreeWidget;
  QHash<int,QLineEdit*> paths;
  const auto &workers() const {return jobs;}
  bool running() const {return timer.isActive();}
  void stopAll() {for (auto &job:jobs) job->cancel();}
  bool focusHit(QTreeWidgetItem *item) {
    if (item && jump(item->data(0,Qt::UserRole).toInt(),item->text(1),item->text(2).toInt())) return true;
    summary->setText(FscText::tr("Session or search result no longer available."));
    return false;
  }
  void begin() {
    if (running()) return;
    spec={};
    pattern=mask->text().trimmed().toStdString();
    if (pattern.empty()) pattern="*";
    std::string why;
    if (!filters.parse(spec) || !engine::validateFileMask(pattern,&why)) {
      summary->setText(FscText::tr("Check the file mask, size limits and dates."));
      return;
    }
    QList<std::shared_ptr<Job>> selected;
    for (auto target:targets) {
      if (!rows[target.id]->checkState(0)) continue;
      target.root=paths[target.id]->text();
      if (!target.root.startsWith('/') || QDir::cleanPath(target.root)!=target.root) {
        summary->setText(FscText::tr("Enter an absolute start folder."));return;
      }
      auto job=std::make_shared<Job>();
      job->target=target;
      job->probe=engine::searchProbe(target.id);
      selected.append(job);
    }
    if (selected.isEmpty()) {summary->setText(FscText::tr("Select at least one server."));return;}
    if (!spec.needle.isEmpty()) {
      if (QMessageBox::question(this,FscText::tr("Search contents"),
          FscText::tr("Download every matching file up to %1 MiB each? Total transfer depends on the number of matches.").arg(spec.limit>>20),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    }
    results->clear();
    results->setColumnHidden(2,spec.needle.isEmpty());
    results->setColumnHidden(3,spec.needle.isEmpty());
    jobs=selected;
    enabled(false);
    for (auto *row:rows) {row->setText(2,{});row->setToolTip(2,{});}
    for (auto job:jobs) cancel[job->target.id]->setEnabled(true);
    timer.start(90);
    tick();
  }
  Dialog(QWidget *parent,QList<Target> sources,std::function<bool(int,QString,int)> focus)
      :QDialog(parent),targets(sources),jump(focus) {
    setWindowTitle(FscText::tr("Search across servers"));
    resize(1030,710);
    auto *layout=new QVBoxLayout(this);
    servers->setHeaderLabels({FscText::tr("Connection"),FscText::tr("Start folder"),FscText::tr("Progress"),{}});
    servers->setRootIsDecorated(false);
    servers->setColumnWidth(0,260);
    servers->setColumnWidth(1,230);
    servers->setColumnWidth(2,390);
    for (auto target:targets) {
      auto *row=new QTreeWidgetItem(servers,{target.title});
      rows[target.id]=row;
      row->setCheckState(0,Qt::Unchecked);
      servers->setItemWidget(row,1,paths[target.id]=new QLineEdit(target.root));
      auto *button=cancel[target.id]=new QPushButton(FscText::tr("Stop"));
      servers->setItemWidget(row,3,button);
      connect(button,&QPushButton::clicked,this,[this,id=target.id]{
        for (auto &job:jobs) if (id==job->target.id) job->cancel();
      });
    }
    layout->addWidget(servers,1);
    filters.limit->setAccessibleName(FscText::tr("Maximum MiB per file"));
    auto *unit=new QLabel(FscText::tr("MiB per file · SFTP"));
    static_cast<QHBoxLayout*>(filters.layout->itemAt(2,QFormLayout::FieldRole)->layout())->addWidget(unit);
    filters.layout->insertRow(0,FscText::tr("File mask"),mask);
    layout->addWidget(filters.box);
    recursive->setChecked(true);
    layout->addWidget(recursive);
    results->setRootIsDecorated(false);
    results->setHeaderLabels({FscText::tr("Connection"),FscText::tr("Path"),FscText::tr("Line"),FscText::tr("Excerpt or reason")});
    results->setColumnWidth(0,280);
    results->setColumnWidth(1,310);
    results->setColumnWidth(2,65);
    layout->addWidget(results,2);
    layout->addWidget(summary);
    auto buttons=new QHBoxLayout;
    layout->addLayout(buttons);
    buttons->addWidget(start);
    buttons->addWidget(stop);
    buttons->addStretch();
    buttons->addWidget(go);
    auto close=new QPushButton(FscText::tr("Close"));
    buttons->addWidget(close);
    connect(close,&QPushButton::clicked,this,&QDialog::reject);
    connect(start,&QPushButton::clicked,this,&Dialog::begin);
    connect(stop,&QPushButton::clicked,this,&Dialog::stopAll);
    connect(go,&QPushButton::clicked,this,[this]{focusHit(results->currentItem());});
    connect(results,&QTreeWidget::itemActivated,this,[this](QTreeWidgetItem *i){focusHit(i);});
    connect(&timer,&QTimer::timeout,this,&Dialog::tick);
    connect(this,&QDialog::finished,this,[this]{stopAll();});
    enabled(true);
  }
  ~Dialog() override {
    stopAll();
    for (auto &job:jobs) if (job->task.valid()) job->task.wait();
  }
};
}
