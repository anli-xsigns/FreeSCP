#pragma once
#include "serverdashboard.h"
#include <QLineEdit>
#include <QSet>
#include <atomic>

namespace serverResources {
struct Source {
  int id;
  QString label,address;
  bool online;
  QString storageKey;
};
class NumericRow:public QTreeWidgetItem {
public:
  using QTreeWidgetItem::QTreeWidgetItem;
  bool operator<(const QTreeWidgetItem &other) const override {
    const int column=treeWidget()->sortColumn();
    if (data(column,Qt::UserRole+1).isValid())
      return data(column,Qt::UserRole+1).toDouble()<other.data(column,Qt::UserRole+1).toDouble();
    return QTreeWidgetItem::operator<(other);
  }
};
// The worker captures no widgets. Cancellation invalidates even a completed
// but uncollected reply, and is checked before login, command and each line.
struct Read {
  std::shared_ptr<std::atomic_bool> stop=std::make_shared<std::atomic_bool>(false);
  std::future<Lines> pending;
  QDateTime requested=QDateTime::currentDateTime();
  ~Read() {*stop=true;}
  bool done() const {
    return !pending.valid() || pending.wait_for(std::chrono::seconds(0))==std::future_status::ready;
  }
  Lines take() {
    if (*stop || !pending.valid()) return {};
    try {return pending.get();} catch (...) {return {};}
  }
  void start(engine::ResourceProbe probe) {
    if (!probe) return;
    auto work=std::make_shared<std::packaged_task<Lines()>>(std::move(probe));
    pending=work->get_future();
    QThreadPool::globalInstance()->start([work]{(*work)();});
  }
};
class Comparison final:public QDialog {
  QTimer timer;
  QSet<int> failed;
  std::function<QList<Source>()> sources;
  QHash<int,QTreeWidgetItem*> items;
public:
  QTreeWidget *tree=new QTreeWidget;
  QLineEdit *filter=new QLineEdit;
  QPushButton *selected=new QPushButton(FscText::tr("Refresh checked"));
  QPushButton *one=new QPushButton(FscText::tr("Refresh row"));
  QPushButton *open=new QPushButton(FscText::tr("Server dashboard"));
  QHash<int,std::shared_ptr<Read>> jobs;
  std::function<engine::ResourceProbe(int,const std::function<bool()> &)> factory=
    [](int id,const std::function<bool()> &cancel){return engine::readServer(id,engine::ResourceView::Comparison,cancel);};
  int current() const {return tree->currentItem()?tree->currentItem()->data(0,Qt::UserRole).toInt():0;}
  Comparison(QWidget *parent,std::function<QList<Source>()> list,std::function<void(int)> visit)
    :QDialog(parent),sources(list) {
    setWindowTitle(FscText::tr("Compare servers"));
    resize(960,360);
    auto *layout=new QVBoxLayout(this);
    filter->setPlaceholderText(FscText::tr("Filter by session or target"));
    filter->setAccessibleName(filter->placeholderText());
    layout->addWidget(filter);
    tree->setRootIsDecorated(false);
    tree->setAlternatingRowColors(true);
    tree->setHeaderLabels({FscText::tr("Session"),FscText::tr("Target"),FscText::tr("Status"),
                            "CPU","RAM",FscText::tr("Free space"),FscText::tr("Time")});
    tree->setSortingEnabled(true);
    tree->sortByColumn(0,Qt::AscendingOrder);
    tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    layout->addWidget(tree);
    auto *actions=new QHBoxLayout;
    actions->addWidget(selected);
    actions->addWidget(one);
    actions->addStretch();
    actions->addWidget(open);
    layout->addLayout(actions);
    connect(selected,&QPushButton::clicked,this,[this]{refresh(0);});
    connect(one,&QPushButton::clicked,this,[this]{if (current()) refresh(current());});
    connect(open,&QPushButton::clicked,this,[this,visit]{if (current()) visit(current());});
    connect(tree,&QTreeWidget::itemActivated,this,[visit](QTreeWidgetItem *item){visit(item->data(0,Qt::UserRole).toInt());});
    connect(filter,&QLineEdit::textChanged,this,[this]{sync();});
    connect(&timer,&QTimer::timeout,this,[this]{sync();});
    timer.setInterval(300);
  }
  void refresh(int only) {
    if (!isVisible() || engine::credentialsLocked) return;
    for (const auto &s:sources()) {
      if (!s.online || !items.contains(s.id) || jobs.contains(s.id) ||
          (only?s.id!=only:items[s.id]->checkState(0)!=Qt::Checked)) continue;
      auto job=std::make_shared<Read>();
      jobs.insert(s.id,job);
      job->start(factory(s.id,[flag=job->stop]{return flag->load();}));
    }
    sync();
  }
  void sync() {
    if (!isVisible()) return;
    const auto now=QDateTime::currentDateTime();
    const bool locked=engine::credentialsLocked;
    QSet<int> present;
    bool checked=false,available=false;
    for (const auto &s:sources()) {
      present.insert(s.id);
      auto *&row=items[s.id];
      if (!row) {
        row=new NumericRow(tree);
        row->setData(0,Qt::UserRole,s.id);
        row->setCheckState(0,Qt::Unchecked);
      }
      if (!s.online || locked) jobs.remove(s.id);
      if (auto task=jobs.value(s.id);task && task->done()) {
        jobs.remove(s.id);
        const auto lines=task->take();
        if (lines.empty()) failed.insert(s.id);
        else {
          failed.remove(s.id);
          auto &data=remember(s.id);
          if (data.measured<=task->requested || !data.measured.isValid()) {
            data.lines=lines;
            data.measured=task->requested;
          }
          if (data.sampled<=task->requested || !data.sampled.isValid()) {
            Sample prior;
            for (const auto &line:lines)
              if (line.rfind("TICKS ",0)==0) {prior=parse({line},{});break;}
            data.latest=parse(lines,prior);
            data.sampled=task->requested;
          }
        }
      }
      const auto data=locked?Snapshot{}:cache.value(s.id);
      const auto fields=values(data.lines);
      row->setText(0,s.label+" · #"+QString::number(s.id));
      row->setText(1,s.address);
      row->setText(2,locked?FscText::tr("Locked"):!s.online?FscText::tr("Disconnected"):
        jobs.contains(s.id)?FscText::tr("Refreshing…"):failed.contains(s.id)?FscText::tr("Read failed"):FscText::tr("Connected"));
      row->setHidden(!(row->text(0)+" "+s.address).contains(filter->text().trimmed(),Qt::CaseInsensitive));
      auto value=[&](int col,double n,QString text){
        row->setText(col,n<0?QString("—"):text);
        row->setData(col,Qt::UserRole+1,n);
      };
      value(3,data.latest.cpu,QString::number(data.latest.cpu,'f',1)+" %");
      value(4,data.latest.memory,QString::number(data.latest.memory,'f',1)+" %");
      value(5,fields.free,fields.free>=0 && fields.free<=std::numeric_limits<qint64>::max()/1024?
            QLocale().formattedDataSize(fields.free*1024,1):QString("—"));
      row->setText(6,stamp(data.measured,now)+(data.sampled==data.measured?"":" / "+stamp(data.sampled,now)));
      if (s.online && !locked) {
        if (row->checkState(0)==Qt::Checked && !jobs.contains(s.id)) checked=true;
        if (s.id==current() && !row->isHidden()) available=true;
      }
    }
    for (int id:items.keys()) if (!present.contains(id)) {
      jobs.remove(id);
      failed.remove(id);
      delete items.take(id);
    }
    selected->setEnabled(checked);
    one->setEnabled(available && !jobs.contains(current()));
    open->setEnabled(available);
  }
protected:
  void showEvent(QShowEvent *e) override {QDialog::showEvent(e);sync();timer.start();}
  void hideEvent(QHideEvent *e) override {timer.stop();jobs.clear();QDialog::hideEvent(e);}
};
}
