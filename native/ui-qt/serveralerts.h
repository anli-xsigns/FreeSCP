#pragma once
#include "mounts.h"
#include "syncalerts.h"
#include <QSpinBox>
#include <QComboBox>
#include <QFormLayout>
#include <QListWidget>
#include <QPlainTextEdit>

namespace serverAlerts {
using View=engine::ResourceView;
enum Kind {Cpu,Memory,Free,Service};
struct Rule {
  int kind=Cpu,threshold=90,seconds=60;
  QString service;
  bool desktop=false,recover=true,enabled=false;
  View view() const {
    return kind==Service?View::Services:kind==Free?View::Mounts:View::Load;
  }
  QString label() const {
    if (kind==Service) return service;
    return (kind==Cpu?QStringLiteral("CPU ≥ "):kind==Memory?QStringLiteral("RAM ≥ "):
        FscText::tr("Free space on / ≤ "))+QString::number(threshold)+" %";
  }
  bool valid() const {
    return kind>=Cpu && kind<=Service && threshold>=0 && threshold<=100 && seconds>=0 && seconds<=86400 &&
      (kind!=Service || QRegularExpression(R"(^[a-zA-Z0-9_@.:-]{1,200}\.service$)").match(service).hasMatch());
  }
  QVariantMap encode() const {
    return {{"kind",kind},{"threshold",threshold},{"seconds",seconds},{"service",service},
            {"desktop",desktop},{"recover",recover},{"enabled",enabled}};
  }
};
struct State {
  QDateTime since,last;
  bool warned=false;
  QString value;
  // Lost samples interrupt a pending duration, never an active incident.
  QString observe(const Rule &r,QString server,double sample,QDateTime when,QDateTime now) {
    if (!r.enabled) {*this={};return {};}
    if (!when.isValid() || when>now || when.secsTo(now)>30 || !std::isfinite(sample) || sample<0 || sample>100) {
      since={};value=FscText::tr("Unknown");return {};
    }
    if (last.isValid() && when<=last) return {};
    if (last.isValid() && last.secsTo(when)>30) since={};
    last=when;
    bool bad=r.kind==Free?sample<=r.threshold:r.kind==Service?sample==0:sample>=r.threshold;
    value=r.kind==Service?(bad?FscText::tr("Inactive"):FscText::tr("Active")):QString::number(sample,'f',1)+" %";
    if (bad) {
      if (!since.isValid()) since=when;
      if (warned || since.secsTo(when)<r.seconds) return {};
      warned=true;
    } else {
      since={};
      if (!warned) return {};
      warned=false;
      if (!r.recover) return {};
    }
    return (bad?FscText::tr("Server warning"):FscText::tr("Recovered"))+" · "+server+" · "+r.label()+
        " · "+value+" · "+when.toLocalTime().toString(Qt::ISODate);
  }
};

using Done=std::function<void(bool)>;
inline void notify(QString text,Done done) {
  if (portable::active()) {done(false);return;}
#ifdef Q_OS_MACOS
  notices::permission(false,[text,done](notices::Permission state){
    if (state!=notices::Permission::Allowed && state!=notices::Permission::Quiet) {done(false);return;}
    notices::postServer("FreeSCP",text,done);
  });
#elif defined(Q_OS_LINUX)
  QString name="org.freedesktop.Notifications";
  auto msg=QDBusMessage::createMethodCall(name,"/org/freedesktop/Notifications",name,"Notify");
  msg<<QString("FreeSCP")<<uint(0)<<QString()<<QString("FreeSCP")<<text.toHtmlEscaped()<<QStringList{}<<QVariantMap()<<int(-1);
  auto *watch=new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg),qApp);
  QObject::connect(watch,&QDBusPendingCallWatcher::finished,watch,[watch,done]{
    done(!watch->isError());
    watch->deleteLater();
  });
#else
  done(false);
#endif
}

class Monitor final : public QDialog {
  int session;
  QString key,server;
  std::function<bool()> online;
  QTimer timer;
  QDateTime next;
  QMap<View,std::shared_ptr<serverResources::Read>> pending;
  serverResources::Sample prior;
  QComboBox *kind=new QComboBox,*channel=new QComboBox;
  QLineEdit *name=new QLineEdit;
  QSpinBox *threshold=new QSpinBox,*seconds=new QSpinBox;
  QCheckBox *recover=new QCheckBox(FscText::tr("Notify on recovery"));
  QCheckBox *enabled=new QCheckBox(FscText::tr("Enabled"));
  QLabel *status=new QLabel;
  QListWidget *list=new QListWidget;
  QPushButton *start=new QPushButton(FscText::tr("Start monitoring"));
  void render() {
    for (int i=0;i<rules.size();++i) {
      auto r=rules[i];
      if (!list->item(i)) list->addItem(QString());
      list->item(i)->setText((r.enabled?FscText::tr("Enabled"):FscText::tr("Disabled"))+" · "+r.label()+
          " · "+QString::number(r.seconds)+" s · "+channel->itemText(r.desktop)+" · "+states[i].value);
    }
  }
  void tick() {
    if (!online() || !isVisible()) {halt();return;}
    auto now=QDateTime::currentDateTime();
    for (auto view:pending.keys()) {
      auto work=pending[view];
      if (!work->done() && work->requested.secsTo(now)<20) continue;
      pending.remove(view);
      auto data=work->done()?work->take():serverResources::Lines{};
      *work->stop=true;
      acceptSample(view,data,work->requested,now);
    }
    if (now<next) return;
    next=now.addSecs(10);
    for (const auto &r:rules) if (r.enabled && !pending.contains(r.view())) {
      auto job=std::make_shared<serverResources::Read>();
      job->start(engine::readServer(session,r.view(),[stop=job->stop]{return stop->load();}));
      pending.insert(r.view(),job);
    }
    status->setText(FscText::tr("Monitoring every 10 seconds")+" · "+now.toString(Qt::ISODate));
  }
public:
  QList<Rule> rules;
  QList<State> states;
  QPlainTextEdit *log=new QPlainTextEdit;
  std::function<void(QString,Done)> deliver=notify;
  void acceptSample(View view,const serverResources::Lines &data,QDateTime at,QDateTime now) {
    if (view==View::Load) {
      if (!at.isValid() || at>now || at.secsTo(now)>30) prior={};
      else prior=serverResources::parse(data,prior);
    }
    for (int i=0;i<rules.size();++i) {
      auto r=rules[i];
      if (!r.enabled || r.view()!=view) continue;
      double sample=-1;
      if (view==View::Load) sample=r.kind==Cpu?prior.cpu:prior.memory;
      if (view==View::Mounts) for (const auto &m:serverResources::mounts(data))
        if (m.path=="/" && m.size>0 && m.available>=0) sample=100.*m.available/m.size;
      if (view==View::Services && !data.empty() && data.back()=="FSC_END") {
        auto state=serverResources::serviceList(data).value(r.service).state;
        if (state=="active") sample=1;
        if (state=="failed" || state=="inactive") sample=0;
      }
      auto message=states[i].observe(r,server,sample,at,now);
      if (message.isEmpty()) continue;
      log->appendPlainText(message);
      if (r.desktop) deliver(message,[out=QPointer<QPlainTextEdit>(log)](bool ok){
        if (out && !ok) out->appendPlainText(FscText::tr("Desktop notification failed."));
      });
    }
    render();
  }
  void halt() {
    timer.stop();
    for (auto job:pending) *job->stop=true;
    pending.clear();
    prior={};
    states.clear();
    states.resize(rules.size());
    start->setText(FscText::tr("Start monitoring"));
    status->setText(FscText::tr("Monitoring stopped"));
    render();
  }
  void change(int i,Rule r,bool remove=false) {
    if (!r.valid()) {log->appendPlainText(FscText::tr("Enter a service name ending in .service"));return;}
    if (!remove) for (int n=0;n<rules.size();++n) {
      if (n!=i && r.encode()==rules[n].encode()) {
        log->appendPlainText(FscText::tr("This rule already exists."));
        return;
      }
    }
    halt();
    if (i<0 && !remove) rules.append(r);
    else if (i>=0 && remove) rules.removeAt(i);
    else if (i>=0) rules[i]=r;
    QVariantList values;
    for (auto rule:rules) values.append(rule.encode());
    QSettings().setValue(key,values);
    list->clear();
    halt();
  }
  void begin() {
    if (std::none_of(rules.begin(),rules.end(),[](auto &r){return r.enabled;})) {
      status->setText(FscText::tr("Enable a rule first."));return;
    }
    next={};
    start->setText(FscText::tr("Stop"));
    timer.start(300);
    tick();
  }
  Monitor(QWidget *parent,int id,QString source,QString host,std::function<bool()> valid)
    :QDialog(parent),session(id),online(valid) {
    const auto hash=QCryptographicHash::hash(source.toUtf8(),QCryptographicHash::Sha256).toHex();
    key="criticalAlerts/"+hash;
    server=host+" #"+hash.left(8);
    setWindowTitle(FscText::tr("Server alerts")+" · "+server);
    resize(680,550);
    for (auto entry:QSettings().value(key).toList()) {
      const auto v=entry.toMap();
      Rule r{v["kind"].toInt(),v["threshold"].toInt(),v["seconds"].toInt(),v["service"].toString(),
             v["desktop"].toBool(),v["recover"].toBool(),v["enabled"].toBool()};
      if (r.valid()) rules.append(r);
    }
    auto box=new QVBoxLayout(this);
    box->addWidget(list);
    auto form=new QFormLayout;
    box->addLayout(form);
    kind->addItems({"CPU","RAM",FscText::tr("Free space on /"),FscText::tr("System service")});
    channel->addItems({FscText::tr("In this window"),FscText::tr("Desktop notification")});
    name->setPlaceholderText("example.service");
    threshold->setRange(0,100);
    threshold->setSuffix(" %");
    threshold->setValue(90);
    seconds->setRange(0,86400);
    seconds->setSuffix(" s");
    seconds->setValue(60);
    form->addRow(FscText::tr("Condition"),kind);
    form->addRow(new QLabel(FscText::tr("High CPU or RAM, low free space, inactive or failed service. Editing or closing stops monitoring.")));
    form->addRow(FscText::tr("Threshold"),threshold);
    form->addRow(FscText::tr("Service"),name);
    form->addRow(FscText::tr("Minimum duration"),seconds);
    form->addRow(FscText::tr("Channel"),channel);
    form->addRow(enabled,recover);
    auto buttons=new QHBoxLayout;
    box->addLayout(buttons);
    auto add=new QPushButton(FscText::tr("Add"));
    auto update=new QPushButton(FscText::tr("Update"));
    auto erase=new QPushButton(FscText::tr("Delete"));
    for (auto *b:{add,update,erase,start}) buttons->addWidget(b);
    box->addWidget(status);
    log->setReadOnly(true);
    log->setMaximumBlockCount(200);
    box->addWidget(log);
    auto fields=[this](int k){name->setEnabled(k==Service);threshold->setEnabled(k!=Service);};
    fields(0);
    connect(kind,&QComboBox::currentIndexChanged,this,[this,fields](int k) {
      fields(k);
      threshold->setValue(k==Free?10:90);
    });
    connect(list,&QListWidget::currentRowChanged,this,[=](int i){
      update->setEnabled(i>=0);erase->setEnabled(i>=0);
      if (i<0 || i>=rules.size()) return;
      auto r=rules[i];
      kind->setCurrentIndex(r.kind);name->setText(r.service);threshold->setValue(r.threshold);
      seconds->setValue(r.seconds);enabled->setChecked(r.enabled);recover->setChecked(r.recover);
      channel->setCurrentIndex(r.desktop);
    });
    update->setEnabled(false);erase->setEnabled(false);
    auto save=[this](int i) {
      Rule r{kind->currentIndex(),threshold->value(),seconds->value(),kind->currentIndex()==Service?name->text().trimmed():QString(),
             channel->currentIndex()==1,recover->isChecked(),enabled->isChecked()};
      change(i,r);
#ifdef Q_OS_MACOS
      if (r.valid() && r.enabled && r.desktop && !portable::active())
        notices::permission(true,[](notices::Permission){});
#endif
    };
    connect(add,&QPushButton::clicked,this,[=]{save(-1);});
    connect(update,&QPushButton::clicked,this,[=]{save(list->currentRow());});
    connect(erase,&QPushButton::clicked,this,[this]{change(list->currentRow(),{},true);});
    connect(start,&QPushButton::clicked,this,[this]{if (timer.isActive()) halt();else begin();});
    connect(&timer,&QTimer::timeout,this,&Monitor::tick);
    halt();
  }
  void hideEvent(QHideEvent *e) override {halt();QDialog::hideEvent(e);}
};
}
