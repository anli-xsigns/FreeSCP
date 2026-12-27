#pragma once
#include "translations.h"
#include <QCheckBox>
#include <QMessageBox>
#include <QDateTimeEdit>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLocale>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTimeZone>

namespace transfer {
struct RateWindow {
  QString name,site;
  int days=0,start=0,end=0,kb=0;
  bool enabled=true;
  bool valid() const {
    return !name.trimmed().isEmpty() && name.size()<=80 && days>0 && days<128 &&
        start>=0 && start<1440 && end>=0 && end<1440 && start!=end && kb>0 && kb<=10000000;
  }
  bool active(int day,int minute) const {
    if (!enabled) return false;
    if (start<end) {
      if (minute<start || minute>=end) return false;
    } else if (minute<end) day=day==1?7:day-1;
    else if (minute<start) return false;
    return days & (1<<(day-1));
  }
  QVariantMap data() const {
    return {{"name",name},{"site",site},{"days",days},{"start",start},{"end",end},{"kb",kb},{"enabled",enabled}};
  }
};
struct RateSchedule {
  QList<RateWindow> windows;
  QHash<QString,int> caps;
  QDateTime next,previous;
  QStringList names;
  static int tighter(int a,int b) {return a && b?qMin(a,b):qMax(a,b);}
  void load(QSettings &db) {
    windows.clear();
    for (const auto &value:db.value("prefs/rateWindows").toList()) {
      const auto m=value.toMap();
      RateWindow row{m.value("name").toString(),m.value("site").toString(),m.value("days").toInt(),
        m.value("start").toInt(),m.value("end").toInt(),m.value("kb").toInt(),m.value("enabled").toBool()};
      if (row.valid()) windows.append(row);
    }
    update(QDateTime::currentDateTime(),true);
  }
  bool save() const {
    QVariantList rows;
    for (const auto &row:windows) {
      if (!row.valid()) return false;
      rows.append(row.data());
    }
    QSettings db;
    db.setValue("prefs/rateWindows",rows);
    db.sync();
    return db.status()==QSettings::NoError;
  }
  bool update(const QDateTime &now,bool force=false) {
    if (!force && previous.isValid() && previous<=now && previous.offsetFromUtc()==now.offsetFromUtc() &&
        previous.secsTo(now)<90 && (!next.isValid() || now<next)) {
      previous=now;
      return false;
    }
    previous=now;
    caps.clear();
    names.clear();
    next={};
    if (windows.isEmpty()) return true;
    const auto minute=now.addMSecs(-now.time().msec()).addSecs(-now.time().second());
    auto active=[](const RateWindow &row,const QDateTime &at) {
      return row.active(at.date().dayOfWeek(),at.time().hour()*60+at.time().minute());
    };
    for (const auto &row:windows) {
      if (!row.enabled) continue;
      const bool on=active(row,minute);
      if (on) {
        caps[row.site]=tighter(caps.value(row.site),row.kb);
        names<<row.name+" · "+QString::number(row.kb)+" KB/s";
      }
      // Iterate elapsed minutes so a repeated or missing local hour follows
      // the same wall-clock rule as waking up partway through a window.
      for (int i=1;i<=8*1440;++i) {
        auto candidate=minute.addSecs(i*60);
        if (next.isValid() && candidate>=next) break;
        if (active(row,candidate)!=on) {next=candidate;break;}
      }
    }
    return true;
  }
  QString summary() const {
    QStringList parts=names;
    if (next.isValid()) parts<<FscText::tr("Next rate change: %1").arg(next.toString("ddd HH:mm t"));
    return parts.join("  ·  ");
  }
  bool edit(QWidget *parent,const QString &site) {
    auto draft=windows;
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("Bandwidth schedules"));
    auto *layout=new QVBoxLayout(&dialog);
    auto *list=new QListWidget;
    layout->addWidget(list);
    auto *tools=new QHBoxLayout;
    layout->addLayout(tools);
    auto refresh=[&] {
      list->clear();
      for (const auto &row:draft) {
        auto *item=new QListWidgetItem(row.name+" · "+(row.site.isEmpty()?FscText::tr("Global"):
                     row.site==site?FscText::tr("Current connection"):FscText::tr("Other connection"))+
                     " · "+QString::number(row.kb)+" KB/s",list);
        item->setCheckState(row.enabled?Qt::Checked:Qt::Unchecked);
      }
    };
    QObject::connect(list,&QListWidget::itemChanged,&dialog,[&](QListWidgetItem *item){
      draft[list->row(item)].enabled=item->checkState()==Qt::Checked;
    });
    refresh();
    auto change=[&](int index) {
      RateWindow row=index<0?RateWindow{"",{},127,540,1020,1024,true}:draft.at(index);
      QDialog editor(&dialog);
      editor.setWindowTitle(dialog.windowTitle());
      QFormLayout form(&editor);
      QLineEdit name(row.name);
      name.setMaxLength(80);
      form.addRow(FscText::tr("Name"),&name);
      QCheckBox current(row.site.isEmpty() || row.site==site?FscText::tr("Current connection"):FscText::tr("Other connection"));
      current.setChecked(!row.site.isEmpty());
      current.setEnabled(!site.isEmpty() && (row.site.isEmpty() || row.site==site));
      form.addRow(&current);
      auto *weekdays=new QHBoxLayout;
      QList<QCheckBox*> days;
      for (int day=0;day<7;++day) {
        auto *box=new QCheckBox(QLocale().dayName(day+1,QLocale::ShortFormat));
        box->setChecked(row.days&(1<<day));
        weekdays->addWidget(box);
        days<<box;
      }
      form.addRow(weekdays);
      QTimeEdit start(QTime(0,0).addSecs(row.start*60)),end(QTime(0,0).addSecs(row.end*60));
      for (auto *edit:{&start,&end}) edit->setDisplayFormat("HH:mm");
      form.addRow(FscText::tr("Start"),&start);
      form.addRow(FscText::tr("End"),&end);
      QSpinBox rate;
      rate.setRange(1,10000000);
      rate.setValue(row.kb);
      form.addRow("KB/s",&rate);
      QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
      form.addRow(&buttons);
      QObject::connect(&buttons,&QDialogButtonBox::rejected,&editor,&QDialog::reject);
      QObject::connect(&buttons,&QDialogButtonBox::accepted,&editor,[&] {
        row.name=name.text().trimmed();
        row.days=0;
        for (int i=0;i<7;++i) if (days[i]->isChecked()) row.days|=1<<i;
        row.start=start.time().msecsSinceStartOfDay()/60000;
        row.end=end.time().msecsSinceStartOfDay()/60000;
        row.kb=rate.value();
        if (current.isEnabled()) row.site=current.isChecked()?site:QString();
        if (row.valid()) editor.accept();
        else QMessageBox::warning(&editor,editor.windowTitle(),FscText::tr("Choose a name, weekdays and different start and end times."));
      });
      if (editor.exec()!=QDialog::Accepted) return;
      if (index<0) draft.append(row);
      else draft[index]=row;
      refresh();
    };
    auto *add=new QPushButton(FscText::tr("Add"));
    auto *edit=new QPushButton(FscText::tr("Edit"));
    auto *remove=new QPushButton(FscText::tr("Remove"));
    for (auto *button:{add,edit,remove}) tools->addWidget(button);
    QObject::connect(add,&QPushButton::clicked,&dialog,[&]{change(-1);});
    QObject::connect(edit,&QPushButton::clicked,&dialog,[&]{if(list->currentRow()>=0) change(list->currentRow());});
    QObject::connect(remove,&QPushButton::clicked,&dialog,[&]{
      if (list->currentRow()>=0) {draft.removeAt(list->currentRow());refresh();}
    });
    QDialogButtonBox done(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout->addWidget(&done);
    QObject::connect(&done,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    QObject::connect(&done,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
    if (dialog.exec()!=QDialog::Accepted) return false;
    windows=draft;
    return true;
  }
};
}
