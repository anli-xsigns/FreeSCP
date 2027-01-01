#pragma once
#include "servercompare.h"
#include "logviewer.h"
#include <QComboBox>
#include <QCheckBox>
#include <QMessageBox>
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
  bool changing=false;
  bool unknown=false;
  QString operation;
  QLabel *outcome=new QLabel;
  QString uncertain() const {
    return FscText::tr("Outcome unknown. Refresh to check the state before any further action.");
  }
protected:
  bool owns(const Target &session) const {return session.id && session.id==owner.id && session.address==owner.address;}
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
  using Change=std::function<engine::ResourceProbe(int,engine::ServerItem,engine::ServerAction,const std::function<bool()> &)>;
  void buttonsFor(Change change,std::function<engine::ServerItem()> selected) {
    using Action=engine::ServerAction;
    for (auto op:{Action::Start,Action::Stop,Action::Restart}) {
      const auto label=op==Action::Start?FscText::tr("Start"):op==Action::Stop?FscText::tr("Stop"):FscText::tr("Restart");
      auto *button=new QPushButton(label);
      button->setObjectName(op==Action::Start?"serverStart":op==Action::Stop?"serverStop":"serverRestart");
      button->setAutoDefault(false);
      actions->insertWidget(actions->count()-3,button);
      auto update=[this,button,op,selected] {
        const auto item=selected();
        const bool running=item.state=="active" || item.state=="running";
        button->setEnabled(refresh->isEnabled() && !item.name.empty() &&
          (item.state=="mixed" || (running?op!=Action::Start:op==Action::Start)));
      };
      connect(table,&QTreeWidget::currentItemChanged,button,update);
      connect(refresh,&QPushButton::clicked,button,update);
      connect(&poll,&QTimer::timeout,button,update);
      update();
      connect(button,&QPushButton::clicked,this,[this,selected,change,label,op] {
        if (task || !owner.id || active().id!=owner.id || engine::activeSessionId()!=owner.id) return;
        const auto item=selected();
        if (item.name.empty()) return;
        const auto id=owner.id;
        if (!engine::sessionWriteAllowed() || engine::credentialsLocked) {
          outcome->show();
          outcome->setText(FscText::tr("Production: write access locked"));
          return;
        }
        const auto object=QString::fromStdString(item.name)+"\n"+QString::fromStdString(item.identity);
        const auto prompt=owner.profile()+" · "+owner.address+"\n"+object+"\n"+
          FscText::tr("Current state: %1\nAction: %2").arg(QString::fromStdString(item.state),label);
        QMessageBox confirm(QMessageBox::Warning,windowTitle(),prompt,QMessageBox::Ok|QMessageBox::Cancel,this);
        confirm.setTextFormat(Qt::PlainText);
        confirm.setDefaultButton(QMessageBox::Cancel);
        if (confirm.exec()!=QMessageBox::Ok) return;
        const auto now=selected();
        if (id!=active().id || id!=owner.id || !isVisible() || task || now.name!=item.name ||
            now.identity!=item.identity || now.state!=item.state) return;
        auto work=std::make_shared<Read>();
        auto probe=change(id,item,op,[stop=work->stop]{return stop->load();});
        outcome->show();
        if (!probe) {
          outcome->setText(FscText::tr("Action blocked. Check the session and write access."));
          return;
        }
        unknown=false;
        changing=true;
        task=work;
        refresh->setEnabled(false);
        table->setEnabled(false);
        operation=owner.address+" · "+label+" · "+QString::fromStdString(item.name);
        outcome->setText(operation);
        work->start(std::move(probe));
      });
    }
  }
  void reset() {
    if (changing) {
      unknown=true;
      outcome->setText(operation+" · "+uncertain());
      changing=false;
    } else if (!unknown) outcome->hide();
    table->setEnabled(true);
    task.reset();
    repeat.stop();
    live->setChecked(false);
    table->clear();
    target->clear();
    owner={};
  }
public:
#ifdef FREESCP_SYNC_TEST
  bool discardActionReply=false;
#endif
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
    layout->addWidget(outcome);
    outcome->setObjectName("serverOutcome");
    outcome->setTextFormat(Qt::PlainText);
    outcome->setWordWrap(true);
    outcome->hide();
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
    auto lines=task->take();
    task.reset();
    refresh->setEnabled(true);
    if (changing) {
      changing=false;
      table->setEnabled(true);
#ifdef FREESCP_SYNC_TEST
      if (discardActionReply) lines.clear();
#endif
      unknown=lines.empty();
      const auto result=lines.empty()?std::string():lines.front();
      outcome->setText(operation+" · "+(result=="verified"?FscText::tr("Action verified."):
        result=="partial"?FscText::tr("Only some containers changed. Check the refreshed states."):
        result=="blocked"?FscText::tr("Action blocked. Check the session and write access."):
        result=="changed"?FscText::tr("The target changed. No action was taken."):
        result=="failed"?FscText::tr("Action failed. Check permissions and state."):uncertain()));
      if (!unknown) read();
      else {table->clear();status->setText(uncertain());}
      return;
    }
    table->setSortingEnabled(false);
    table->clear();
    auto message=populate(lines);
    table->setSortingEnabled(true);
    filter();
    if (!table->topLevelItemCount()) live->setChecked(false);
    status->setText(QDateTime::currentDateTime().toString("HH:mm:ss")+" · "+message);
  }
  void cancelRead() {
    if (!task || changing) return;
    task.reset();
    refresh->setEnabled(owner.id!=0);
    status->setText(FscText::tr("Stopped"));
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
    buttonsFor(engine::changeService,[this] {
      const auto *row=table->currentItem();
      if (!row || row->isHidden()) return engine::ServerItem{};
      const auto unit=units.value(row->text(0));
      return engine::ServerItem{unit.name.toStdString(),unit.state.toStdString(),unit.sub.toStdString()};
    });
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

class Containers final:public Inspector {
public:
  QCheckBox *compose=new QCheckBox(FscText::tr("Apply to Compose service"));
  QCheckBox *stopped=new QCheckBox(FscText::tr("Show stopped containers"));
  QLineEdit *name;
  Containers(QWidget *parent,std::function<Target()> current)
    :Inspector(parent,current,engine::ResourceView::Containers,FscText::tr("Docker containers"),
        {FscText::tr("Name"),FscText::tr("Container ID"),FscText::tr("Image"),
         FscText::tr("State"),FscText::tr("Uptime / status"),FscText::tr("Ports"),FscText::tr("Compose project / service")}) {
    filters->addWidget(compose);
    connect(compose,&QCheckBox::toggled,this,[this](bool on) {
      table->sortItems(on?6:0,Qt::AscendingOrder);
      if (on) stopped->setChecked(true);
    });
    name=search(FscText::tr("Filter by name, ID or image"));
    filters->addWidget(stopped);
    connect(stopped,&QCheckBox::toggled,this,[this]{filter();});
    auto *logs=new QPushButton(FscText::tr("Container logs"));
    logs->setObjectName("containerLogs");
    logs->setAutoDefault(false);
    actions->insertWidget(0,logs);
    auto update=[this,logs]{
      auto *row=table->currentItem();
      logs->setEnabled(row && !row->isHidden() && refresh->isEnabled());
    };
    connect(table,&QTreeWidget::currentItemChanged,logs,update);
    connect(name,&QLineEdit::textChanged,logs,update);
    connect(stopped,&QCheckBox::toggled,logs,update);
    update();
    connect(logs,&QPushButton::clicked,this,[this,current] {
      auto *row=table->currentItem();
      const auto session=current();
      if (!row || row->isHidden() || !refresh->isEnabled() || !owns(session)) return;
      engine::ServerItem item{row->text(0).toStdString(),row->text(3).toStdString(),row->toolTip(1).toStdString()};
      liveLog::Viewer viewer(this,session.id,session.address,item);
      viewer.exec();
    });
    buttonsFor(engine::changeContainer,[this] {
      auto *row=table->currentItem();
      if (!row || row->isHidden()) return engine::ServerItem{};
      auto state=row->text(3);
      if (state!="running" && state!="created" && state!="exited") return engine::ServerItem{};
      if (!compose->isChecked())
        return engine::ServerItem{row->text(0).toStdString(),state.toStdString(),row->toolTip(1).toStdString()};
      const auto group=row->text(6);
      if (group.isEmpty()) return engine::ServerItem{};
      engine::ServerItem service{group.toStdString(),state.toStdString(),{}};
      service.project=group.section('/',0,0).toStdString();
      service.service=group.section('/',1,1).toStdString();
      bool running=false,off=false;
      for (int i=0;i<table->topLevelItemCount();++i) {
        auto *member=table->topLevelItem(i);
        if (member->text(6)!=group) continue;
        auto status=member->text(3);
        if (status=="running") running=true;
        else if (status=="exited" || status=="created") off=true;
        else return engine::ServerItem{};
        service.members.push_back({member->text(0).toStdString(),status.toStdString(),member->toolTip(1).toStdString()});
        service.identity+=(member->text(0)+" · "+status+" · "+member->toolTip(1)+"\n").toStdString();
      }
      if (running && off) service.state="mixed";
      return service;
    });
  }
  bool matches(QTreeWidgetItem *item) override {
    if (!stopped->isChecked() && (item->text(3)=="exited" || item->text(3)=="created" || item->text(3)=="dead")) return false;
    return (item->text(0)+" "+item->toolTip(1)+" "+item->text(2)+" "+item->text(6)).contains(name->text(),Qt::CaseInsensitive);
  }
  QString populate(const Lines &lines) override {
    if (lines.empty() || lines.back()!="FSC_END")
      return FscText::tr("Cannot list containers. Check Docker, socket permissions and SSH access on the server.");
    static const QRegularExpression id("^[a-f0-9]{64}$");
    for (const auto &line:lines) {
      if (line=="FSC_END") continue;
      auto fields=QString::fromStdString(line).split('|');
      if (fields.size()!=8 || !id.match(fields[0]).hasMatch()) {
        table->clear();
        return FscText::tr("Partial list. Check permissions and output limits.");
      }
      static const QRegularExpression label("^[a-zA-Z0-9_.-]{1,255}$");
      const auto group=label.match(fields[6]).hasMatch() && label.match(fields[7]).hasMatch()?
          fields[6]+"/"+fields[7]:QString();
      auto *row=new QTreeWidgetItem(table,{fields[1],fields[0].left(12),fields[2],fields[3],fields[4],fields[5],group});
      row->setToolTip(1,fields[0]);
    }
    return FscText::tr("Containers: %1").arg(table->topLevelItemCount());
  }
};
}
