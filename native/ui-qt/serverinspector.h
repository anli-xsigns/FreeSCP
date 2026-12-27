#pragma once
#include "servercompare.h"
#include <QComboBox>
#include <QRegularExpression>

namespace serverResources {
// One visible read at a time. Changing session or closing invalidates the
// worker before the next poll can publish its rows.
class Inspector:public QDialog {
  QTimer poll,repeat;
  std::function<Target()> active;
  Target owner;
  std::shared_ptr<Read> task;
  engine::ResourceView kind;
protected:
  QVBoxLayout *layout=new QVBoxLayout(this);
  QHBoxLayout *filters=new QHBoxLayout;
  QHBoxLayout *actions=new QHBoxLayout;
  QLabel *target=new QLabel;
  virtual QString populate(const Lines &lines)=0;
  virtual bool matches(QTreeWidgetItem *item)=0;
  void filter() {
    for (int i=0;i<table->topLevelItemCount();++i) {
      auto *item=table->topLevelItem(i);
      item->setHidden(!matches(item));
    }
  }
  QLineEdit *search(QString label) {
    auto *field=new QLineEdit;
    field->setPlaceholderText(label);
    field->setAccessibleName(label);
    field->setClearButtonEnabled(true);
    filters->addWidget(field);
    connect(field,&QLineEdit::textChanged,this,[this]{filter();});
    return field;
  }
  void reset() {
    task.reset();
    repeat.stop();
    live->setChecked(false);
    table->clear();
    target->clear();
    owner={};
  }
public:
  QLabel *status=new QLabel;
  QTreeWidget *table=new QTreeWidget;
  QPushButton *refresh=new QPushButton(FscText::tr("Refresh"));
  QPushButton *live=new QPushButton(FscText::tr("Start live"));
  Inspector(QWidget *parent,std::function<Target()> current,engine::ResourceView view,QString title,QStringList columns)
    :QDialog(parent),active(current),kind(view) {
    resize(780,440);
    setWindowTitle(title);
    for (auto *label:{target,status}) {
      label->setTextFormat(Qt::PlainText);
      label->setWordWrap(true);
    }
    auto font=target->font();
    font.setBold(true);
    target->setFont(font);
    layout->addWidget(target);
    layout->addLayout(filters);
    table->setHeaderLabels(columns);
    table->setAccessibleName(title);
    table->setRootIsDecorated(false);
    table->setUniformRowHeights(true);
    table->setAlternatingRowColors(true);
    table->setSortingEnabled(true);
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    layout->addWidget(table,1);
    layout->addWidget(status);
    layout->addLayout(actions);
    actions->addStretch();
    actions->addWidget(refresh);
    actions->addWidget(live);
    live->setCheckable(true);
    live->setVisible(view==engine::ResourceView::Processes);
    connect(live,&QPushButton::toggled,this,[this](bool on) {
      live->setText(on?FscText::tr("Stop"):FscText::tr("Start live"));
      if (on) {repeat.start(5000);read();}
      else {repeat.stop();task.reset();refresh->setEnabled(owner.id!=0);status->setText(FscText::tr("Stopped"));}
    });
    connect(refresh,&QPushButton::clicked,this,[this]{read();});
    connect(&repeat,&QTimer::timeout,this,[this]{read();});
    connect(&poll,&QTimer::timeout,this,[this]{sync();});
  }
  void sync() {
    if (!isVisible()) return;
    const auto session=active();
    if (owner.id!=session.id || owner.address!=session.address || !owner.id) {
      reset();
      owner=session;
      target->setText(owner.id?owner.profile()+" · "+owner.address:FscText::tr("Connect a remote session first."));
      refresh->setEnabled(owner.id!=0);
      live->setEnabled(owner.id!=0);
      status->setText(FscText::tr("No measurement yet"));
      return;
    }
    if (!task || !task->done()) return;
    const auto lines=task->take();
    task.reset();
    refresh->setEnabled(true);
    table->setSortingEnabled(false);
    table->clear();
    auto message=populate(lines);
    table->setSortingEnabled(true);
    filter();
    if (!table->topLevelItemCount()) live->setChecked(false);
    status->setText(QDateTime::currentDateTime().toString("HH:mm:ss")+" · "+message);
  }
  void read() {
    if (task || !isVisible()) return;
    sync();
    if (!owner.id || engine::credentialsLocked) return;
    auto work=std::make_shared<Read>();
    task=work;
    refresh->setEnabled(false);
    status->setText(FscText::tr("Refreshing…"));
    work->start(engine::readServer(owner.id,kind,[flag=work->stop]{return flag->load();}));
  }
protected:
  void showEvent(QShowEvent *event) override {QDialog::showEvent(event);poll.start(180);read();}
  void hideEvent(QHideEvent *event) override {poll.stop();reset();QDialog::hideEvent(event);}
};

class Processes final:public Inspector {
public:
  QLineEdit *user,*program;
  Processes(QWidget *parent,std::function<Target()> current)
    :Inspector(parent,current,engine::ResourceView::Processes,FscText::tr("Server processes"),
        {"PID",FscText::tr("User"),FscText::tr("Program"),FscText::tr("State"),"CPU %","RSS (KiB)"}) {
    user=search(FscText::tr("Filter by user"));
    program=search(FscText::tr("Filter by program"));
    table->header()->setSectionResizeMode(2,QHeaderView::Stretch);
    table->sortByColumn(4,Qt::DescendingOrder);
  }
  bool matches(QTreeWidgetItem *item) override {
    return item->text(1).contains(user->text().trimmed(),Qt::CaseInsensitive) &&
           item->text(2).contains(program->text().trimmed(),Qt::CaseInsensitive);
  }
  QString populate(const Lines &lines) override {
    static const QRegularExpression re(R"(^\s*(\d+)\s+(\S+)\s+(\S+)\s+(\d+(?:\.\d+)?)\s+(\d+)\s+(.+)$)");
    bool complete=false;
    for (const auto &raw:lines) {
      if (raw=="FSC_OK") {complete=true;continue;}
      const auto m=re.match(QString::fromStdString(raw));
      if (!m.hasMatch()) continue;
      auto *row=new NumericRow(table,{m.captured(1),m.captured(2),m.captured(6),m.captured(3),m.captured(4),m.captured(5)});
      for (int column:{0,4,5}) {
        row->setData(column,Qt::UserRole+1,row->text(column).toDouble());
        row->setTextAlignment(column,Qt::AlignRight|Qt::AlignVCenter);
      }
      row->setToolTip(2,Qt::convertFromPlainText(row->text(2)));
    }
    if (!table->topLevelItemCount()) return FscText::tr("No process data. Check SSH shell access, permissions and Linux ps support.");
    return complete?FscText::tr("Only visible processes. CPU is the lifetime average. Live refresh every 5 seconds."):
                    FscText::tr("Partial list. Check permissions and output limits.");
  }
};
}

namespace serverResources {
struct Unit {
  QString name,description,state,sub,autostart,entered;
};
inline QMap<QString,Unit> serviceList(const Lines &lines) {
  QMap<QString,Unit> result;
  bool files=false;
  static const QRegularExpression service(R"(^(\S+\.service)\s+\S+\s+(\S+)\s+(\S+)(?:\s+(.*))?$)");
  for (const auto &raw:lines) {
    auto line=QString::fromStdString(raw).trimmed();
    if (line=="FSC_END") break;
    if (line=="FSC_UNITS") {files=true;continue;}
    if (files) {
      const auto parts=line.simplified().split(' ');
      if (parts.size()<2 || !parts.first().endsWith(".service")) continue;
      auto &row=result[parts.first()];
      if (row.name.isEmpty()) {
        row.name=parts.first();
        row.state="unloaded";
      }
      row.autostart=parts.at(1);
    } else {
      const auto m=service.match(line);
      if (m.hasMatch()) result.insert(m.captured(1),{m.captured(1),m.captured(4),m.captured(2),m.captured(3),{},{}});
    }
  }
  return result;
}
class Services final:public Inspector {
public:
  QLineEdit *name;
  QComboBox *state=new QComboBox;
  QMap<QString,Unit> units;
  Services(QWidget *parent,std::function<Target()> current)
    :Inspector(parent,current,engine::ResourceView::Services,FscText::tr("System services"),
        {FscText::tr("Service"),FscText::tr("Description"),FscText::tr("State"),FscText::tr("Autostart")}) {
    name=search(FscText::tr("Filter by service name"));
    state->setAccessibleName(FscText::tr("State"));
    state->addItems({FscText::tr("All"),FscText::tr("Running"),FscText::tr("Inactive"),FscText::tr("Failed")});
    filters->addWidget(state);
    connect(state,&QComboBox::currentIndexChanged,this,[this]{filter();});
    table->header()->setSectionResizeMode(0,QHeaderView::Interactive);
    table->setColumnWidth(0,245);
    table->header()->setSectionResizeMode(1,QHeaderView::Stretch);
    table->sortByColumn(0,Qt::AscendingOrder);
  }
  bool matches(QTreeWidgetItem *item) override {
    const auto unit=units.value(item->text(0));
    if (!unit.name.contains(name->text().trimmed(),Qt::CaseInsensitive)) return false;
    switch (state->currentIndex()) {
      case 1:return unit.state=="active" && unit.sub=="running";
      case 2:return unit.state=="inactive" || unit.state=="unloaded";
      case 3:return unit.state=="failed";
      default:return true;
    }
  }
  QString populate(const Lines &lines) override {
    units=serviceList(lines);
    const auto na=FscText::tr("Not available");
    for (const auto &unit:units) {
      auto *row=new QTreeWidgetItem(table,{unit.name,unit.description.isEmpty()?na:unit.description,
        unit.state+(unit.sub.isEmpty() || unit.sub==unit.state?"":" · "+unit.sub),
        unit.autostart.isEmpty()?na:unit.autostart});
      for (int col:{0,1}) row->setToolTip(col,Qt::convertFromPlainText(row->text(col)));
    }
    if (units.isEmpty()) return FscText::tr("No services available. Check systemd, permissions and SSH shell access.");
    return lines.back()=="FSC_END"?FscText::tr("Services: %1").arg(units.size()):
      FscText::tr("Partial list. Check permissions and output limits.");
  }
};
}
