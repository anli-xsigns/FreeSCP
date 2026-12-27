#pragma once
#include "servercompare.h"
#include <QCryptographicHash>
#include <QMessageBox>
#include <QRegularExpression>

namespace serverResources {
struct CronLine {
  QString time,command;
  bool disabled=false;
  static QString marker() {return "# FreeSCP disabled: ";}
  static bool valid(QString time) {
    if (QStringList{"@reboot","@yearly","@annually","@monthly","@weekly","@daily","@midnight","@hourly"}.contains(time)) return true;
    const auto fields=time.split(' ',Qt::SkipEmptyParts);
    if (fields.size()!=5) return false;
    const int low[]={0,0,1,1,0}, high[]={59,23,31,12,7};
    static const QRegularExpression pattern("^([*]|[0-9]{1,2})(?:-([0-9]{1,2}))?(?:/([0-9]{1,2}))?$");
    for (int i=0;i<5;++i) {
      for (const auto &part:fields[i].split(',')) {
        auto m=pattern.match(part);
        if (!m.hasMatch()) return false;
        const bool star=m.captured(1)=="*",range=!m.captured(2).isEmpty();
        int a=m.captured(1).toInt(),b=m.captured(2).toInt(),step=m.captured(3).toInt();
        if (star && range) return false;
        if (!star && (a<low[i] || a>high[i] || (range && (b<a || b>high[i])))) return false;
        if (!m.captured(3).isEmpty() && ((!star && !range) || step<1 || step>high[i]-low[i]+1)) return false;
      }
    }
    return true;
  }
  static CronLine parse(QString line) {
    const bool disabled=line.startsWith(marker());
    if (disabled) line.remove(0,marker().size());
    static const QRegularExpression pattern(R"(^[ \t]*(@\w+|\S+(?:[ \t]+\S+){4})[ \t]+(\S.*)$)");
    auto match=pattern.match(line);
    auto time=match.captured(1).simplified();
    if (!valid(time)) return {};
    return {time,match.captured(2),disabled};
  }
};

class Cron final:public QDialog {
  Target owner;
  std::shared_ptr<Read> task;
  QTimer timer;
  std::string version;
  QStringList lines;
  bool writing=false;
  void enable() {
    const bool ok=!task && !version.empty();
    auto *row=table->currentItem();
    const bool selected=ok && row && !row->text(0).isEmpty();
    add->setEnabled(ok);
    edit->setEnabled(selected);
    toggle->setEnabled(selected);
    remove->setEnabled(selected);
    refresh->setEnabled(!task);
    toggle->setText(selected && row->data(0,Qt::UserRole).toBool()?FscText::tr("Enable"):FscText::tr("Disable"));
  }
  void receive() {
    if (!task || !task->done()) return;
    auto data=task->take();
    timer.stop();
    task.reset();
    version.clear();
    table->clear();
    lines.clear();
    if (engine::credentialsLocked || engine::activeSessionId()!=owner.id) data.clear();
    auto tag=data.empty()?std::string():data.front();
    if (tag.size()==64 && data.back()=="end") {
      QByteArray encoded;
      for (size_t i=1;i+1<data.size();++i) encoded+=QByteArray::fromStdString(data[i]);
      auto raw=QByteArray::fromBase64(encoded,QByteArray::AbortOnBase64DecodingErrors);
      auto text=QString::fromUtf8(raw);
      if (QCryptographicHash::hash(raw,QCryptographicHash::Sha256).toHex().toStdString()==tag &&
          text.toUtf8()==raw && !raw.contains('\0') && (raw.isEmpty() || raw.endsWith('\n'))) {
        version=tag;
        lines=text.split('\n');
        lines.removeLast();
        for (const auto &line:lines) {
          auto entry=CronLine::parse(line);
          auto *row=new QTreeWidgetItem(table,{entry.time,entry.time.isEmpty()?line:entry.command,
              entry.time.isEmpty()?QString():entry.disabled?FscText::tr("Disabled"):FscText::tr("Enabled")});
          row->setData(0,Qt::UserRole,entry.disabled);
        }
      }
    }
    status->setText(!version.empty()?(writing?FscText::tr("Saved and verified."):lines.empty()?FscText::tr("Empty crontab"):FscText::tr("My crontab")):
      tag=="unsupported"?FscText::tr("Requires crontab and Python 3 on the server."):
      tag=="changed"?FscText::tr("The crontab changed. Refresh and review it again."):
      tag=="blocked"?FscText::tr("Action blocked. Check the session and write access."):
      tag=="rejected"?FscText::tr("The server rejected this crontab."):
      writing?FscText::tr("Outcome unknown. Refresh to check the state before any further action."):
      FscText::tr("Cannot read crontab. Check access, UTF-8 and the 24 KiB limit."));
    enable();
  }
  void request(bool save,QString text={}) {
    if (task) return;
    auto encoded=text.toUtf8().toBase64();
    if (encoded.size()>32768) {status->setText(FscText::tr("Crontab exceeds 24 KiB."));return;}
    auto read=std::make_shared<Read>();
    auto probe=engine::userCron(owner.id,save?version:"",encoded.toStdString(),[flag=read->stop]{return flag->load();});
    if (!probe) {status->setText(FscText::tr("Action blocked. Check the session and write access."));return;}
    task=read;
    writing=save;
    task->start(std::move(probe));
    status->setText(FscText::tr("Refreshing…"));
    enable();
    timer.start(120);
  }
public:
  QTreeWidget *table=new QTreeWidget;
  QLabel *status=new QLabel;
  QLineEdit *schedule=new QLineEdit,*command=new QLineEdit;
  QPushButton *refresh=new QPushButton(FscText::tr("Refresh")),*add=new QPushButton(FscText::tr("Add")),
      *edit=new QPushButton(FscText::tr("Edit")),*toggle=new QPushButton,*remove=new QPushButton(FscText::tr("Remove"));
  Cron(QWidget *parent,Target target):QDialog(parent),owner(target) {
    setWindowTitle(FscText::tr("My crontab"));
    resize(800,440);
    auto *layout=new QVBoxLayout(this);
    auto *source=new QLabel(owner.id?owner.address:FscText::tr("Connect a remote session first."));
    source->setTextFormat(Qt::PlainText);
    layout->addWidget(source);
    table->setRootIsDecorated(false);
    table->setHeaderLabels({FscText::tr("Schedule"),FscText::tr("Command"),FscText::tr("State")});
    table->header()->setStretchLastSection(false);
    table->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table->header()->setSectionResizeMode(1,QHeaderView::Stretch);
    layout->addWidget(table);
    schedule->setPlaceholderText(FscText::tr("Schedule")+" · 0 8 * * 1-5");
    command->setPlaceholderText(FscText::tr("Command"));
    auto *inputs=new QHBoxLayout;
    for (auto *field:{schedule,command}) {
      field->setAccessibleName(field->placeholderText());
      inputs->addWidget(field,field==command?3:1);
    }
    layout->addLayout(inputs);
    status->setWordWrap(true);
    layout->addWidget(status);
    auto *actions=new QHBoxLayout;
    layout->addLayout(actions);
    for (auto *b:{add,edit,toggle,remove,refresh}) {
      b->setAutoDefault(false);
      actions->addWidget(b);
      connect(b,&QPushButton::clicked,this,[this,b]{apply(b);});
    }
    connect(table,&QTreeWidget::currentItemChanged,this,[this](QTreeWidgetItem *row){
      schedule->setText(row?row->text(0):QString());
      command->setText(row && !row->text(0).isEmpty()?row->text(1):QString());
      enable();
    });
    connect(&timer,&QTimer::timeout,this,[this]{receive();});
    enable();
    if (owner.id) request(false);
  }
  void apply(QPushButton *button) {
    if (button==refresh) {request(false);return;}
    if (task || version.empty() || !button->isEnabled()) return;
    if (engine::activeSessionId()!=owner.id || !engine::sessionWriteAllowed() || engine::credentialsLocked) {
      status->setText(FscText::tr("Action blocked. Check the session and write access."));return;
    }
    auto next=lines;
    int index=button==add?lines.size():table->indexOfTopLevelItem(table->currentItem());
    if (index<0) return;
    QString old=lines.value(index),replacement;
    auto parsed=CronLine::parse(old);
    if (button==remove) next.removeAt(index);
    else {
      if (button==toggle) replacement=parsed.disabled?old.mid(CronLine::marker().size()):CronLine::marker()+old;
      else {
        auto time=schedule->text().simplified(),cmd=command->text();
        if (!CronLine::valid(time) || cmd.trimmed().isEmpty() || cmd.contains('\n') || cmd.contains('\r') || cmd.contains(QChar(0))) {
          status->setText(FscText::tr("Check the schedule and single-line command."));return;
        }
        replacement=(parsed.disabled?CronLine::marker():QString())+time+" "+cmd;
      }
      if (button==add) next.append(replacement);
      else next[index]=replacement;
    }
    if (next==lines) return;
    QString preview=owner.address+"\n"+button->text()+" · "+QString::number(index+1)+"\n";
    if (!old.isEmpty()) preview+="- "+old+"\n";
    if (!replacement.isEmpty()) preview+="+ "+replacement;
    const bool longText=preview.size()>400;
    QMessageBox box(QMessageBox::Warning,windowTitle(),longText?owner.address+" · "+button->text():preview,QMessageBox::Ok|QMessageBox::Cancel,this);
    if (longText) {
      box.setDetailedText(preview);
      if (auto *details=box.findChild<QTextEdit*>()) details->show();
    }
    box.setTextFormat(Qt::PlainText);
    box.setDefaultButton(QMessageBox::Cancel);
    if (box.exec()==QMessageBox::Ok) request(true,next.isEmpty()?QString():next.join('\n')+"\n");
  }
};
}
