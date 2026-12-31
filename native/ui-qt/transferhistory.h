#pragma once
#include "translations.h"
#include "transferjob.h"
#include "queuestore.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QTableWidget>
#include <QTimer>
#include <QUuid>
#include <QVBoxLayout>

namespace transfer {
class History {
  std::unique_ptr<QSettings> db;
  QTimer cleanup;
  enum Field { Start, End, Action, Connection, Source, Target, Bytes, Result, Attempts, Details, Count };
  static QString safe(const QString & value) {
    static const QRegularExpression secret(
      R"((://|[?&](?:key|sig|token)=|(?:password|passphrase|secret|authorization|token|private.key)\s*[:=]|[\r\n]))",
      QRegularExpression::CaseInsensitiveOption);
    return value.contains(secret) ? QStringLiteral("[redacted]") : value;
  }
  static QString reason(const QString & status) {
    // Never persist server-supplied messages, exception strings or session options.
    if (status.startsWith("partial")) return status.contains("filtered") ? "Filtered copy" : "Source retained";
    if (!status.startsWith("failed")) return {};
    if (status.contains("session")) return "Session unavailable";
    if (status.contains("retry limit")) return "Retry limit reached";
    if (status.contains("source missing")) return "Source missing or changed";
    if (status.contains("denied", Qt::CaseInsensitive)) return "Access denied";
    if (status.contains("destination")) return "Destination unavailable";
    return "Transfer failed";
  }

  static QJsonArray files(const Job &job,const QString &status) {
    QJsonArray result;
    if (!job.report) return result;
    for (auto it=job.report->entries.cbegin();it!=job.report->entries.cend();++it) {
      QString state=it->outcome,why;
      if (state=="Pending") {state="Not processed";why="No completion recorded";}
      else if (state=="Skipped") why="Filter or newer destination";
      else if (state=="Failed") {
        if (status=="cancelled") {state="Cancelled";why="Cancelled";}
        else {why=reason(status);if (why.isEmpty()) why="Transfer failed";}
      } else if (state=="Success" && job.move && status!="done") {
        state="Partial";
        why="Copied, source removal not confirmed";
      }
      QJsonArray detail{safe(it.key()),safe(it->target),safe(job.operation),it->bytes,it->attempts,state,why,
                        it->from.size,it->from.wall,it->from.changed};
      if (state=="Failed" && !job.editor && !job.relay.to && !job.promised && it->stamp && it->from.size>=0) {
        Job child;
        child.source=it.key();child.destination=it->target;
        child.size=it->from.size;
        child.modified=job.download?it->stamp+25569LL*86400LL:it->stamp;
        child.download=job.download;child.upload=job.upload;child.move=job.move;
        child.site=job.site;child.endpoint=job.endpoint;
        child.settings=job.settings;
        child.settings.targetName.clear();
        child.settings.fileNameCase=0;
        const auto leaf=QFileInfo(child.destination).fileName();
        if (leaf!=QFileInfo(child.source).fileName()) child.settings.targetName=leaf.toStdString();
        const auto spec=encode(child);
        bool clean=true;
        for (const auto &field:spec) if (field.isString() && safe(field.toString())!=field.toString()) clean=false;
        Job test;
        if (clean && decode(spec,test)) detail.append(spec);
      }
      result.append(detail);
    }
    if (job.report->incomplete)
      result.append(QJsonArray{safe(job.source),safe(job.destination),safe(job.operation),0,0,"Incomplete","Folder scan incomplete"});
    return result;
  }
  static QString display(const QString &text) {
    if (text=="Success") return FscText::tr("Success");
    if (text=="Skipped") return FscText::tr("Skipped");
    if (text=="Partial") return FscText::tr("Partial");
    if (text=="Failed") return FscText::tr("Failed");
    if (text=="Not processed") return FscText::tr("Not processed");
    if (text=="Cancelled") return FscText::tr("Cancelled");
    if (text=="Incomplete") return FscText::tr("Incomplete");
    if (text=="No completion recorded") return FscText::tr("No completion recorded");
    if (text=="Filter or newer destination") return FscText::tr("Filter or newer destination");
    if (text=="Copied, source removal not confirmed") return FscText::tr("Copied, source removal not confirmed");
    if (text=="Folder scan incomplete") return FscText::tr("Folder scan incomplete");
    if (text=="Transfer failed") return FscText::tr("Transfer failed");
    if (text=="Filtered copy") return FscText::tr("Filtered copy");
    if (text=="Source retained") return FscText::tr("Source retained");
    if (text=="Session unavailable") return FscText::tr("Session unavailable");
    if (text=="Retry limit reached") return FscText::tr("Retry limit reached");
    if (text=="Source missing or changed") return FscText::tr("Source missing or changed");
    if (text=="Access denied") return FscText::tr("Access denied");
    if (text=="Destination unavailable") return FscText::tr("Destination unavailable");
    return text;
  }
  void showReport(QWidget *parent,QString id) {
    const auto record=QJsonDocument::fromJson(db->value("completed/"+id).toByteArray()).array();
    if (record.size()<=Count) return;
    const auto rows=record.at(Count).toArray();
    if (rows.isEmpty()) return;
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("File report"));
    dialog.resize(1000,500);
    QVBoxLayout layout(&dialog);
    QComboBox filter;
    filter.setObjectName("fileResults");
    filter.addItem(FscText::tr("All results"));
    layout.addWidget(&filter);
    QTableWidget grid(0,7);
    grid.setObjectName("fileReport");
    grid.setHorizontalHeaderLabels({FscText::tr("Source"),FscText::tr("Destination"),FscText::tr("Action"),
      FscText::tr("Bytes"),FscText::tr("Attempts"),FscText::tr("Result"),FscText::tr("Details")});
    grid.setEditTriggers(QAbstractItemView::NoEditTriggers);
    grid.setSelectionBehavior(QAbstractItemView::SelectRows);
    grid.setAlternatingRowColors(true);
    for (auto value:rows) {
      const auto row=value.toArray();
      if (row.size()<7) continue;
      const auto state=display(row.at(5).toString());
      if (filter.findText(state)<0) filter.addItem(state);
      int r=grid.rowCount();
      grid.insertRow(r);
      for (int c=0;c<7;++c) {
        auto value=row.at(c).toVariant().toString();
        auto *cell=new QTableWidgetItem(c>=5?display(value):value);
        cell->setToolTip(Qt::convertFromPlainText(cell->text()));
        grid.setItem(r,c,cell);
      }
    }
    layout.addWidget(&grid);
    grid.resizeColumnsToContents();
    for (int i=0;i<7;++i) grid.setColumnWidth(i,qMin(280,grid.columnWidth(i)));
    QLabel totals;
    totals.setObjectName("fileTotals");
    layout.addWidget(&totals);
    auto update=[&] {
      int count=0;
      qint64 bytes=0;
      for (int r=0;r<grid.rowCount();++r) {
        bool visible=!filter.currentIndex() || filter.currentText()==grid.item(r,5)->text();
        grid.setRowHidden(r,!visible);
        if (visible) {++count;bytes+=grid.item(r,3)->text().toLongLong();}
      }
      totals.setText(FscText::tr("%1 entries · %2 bytes").arg(count).arg(bytes));
    };
    QObject::connect(&filter,&QComboBox::currentIndexChanged,&dialog,update);
    update();
    QDialogButtonBox buttons(QDialogButtonBox::Close);
    if (retryFiles) {
      auto *selected=buttons.addButton(FscText::tr("Retry selected failures"),QDialogButtonBox::ActionRole);
      auto *all=buttons.addButton(FscText::tr("Retry all failures"),QDialogButtonBox::ActionRole);
      selected->setObjectName("retrySelectedFiles");
      all->setObjectName("retryAllFiles");
      auto retry=[&,id](bool every) {
        QSet<int> selection;
        for (auto idx:grid.selectionModel()->selectedRows()) if (!grid.isRowHidden(idx.row())) selection.insert(idx.row());
        auto current=QJsonDocument::fromJson(db->value("completed/"+id).toByteArray()).array();
        if (current.size()<=Count) return;
        const auto entries=current.at(Count).toArray();
        QList<Job> pending;
        for (int i=0;i<entries.size();++i) {
          if (!every && !selection.contains(i)) continue;
          const auto entry=entries.at(i).toArray();
          if (entry.size()<11 || entry[5].toString()!="Failed") continue;
          Job job;
          if (!decode(entry.at(10).toArray(),job) || job.folder || job.deferred || job.startAt ||
              job.source!=entry.at(0).toString() || job.destination!=entry.at(1).toString() ||
              QDir::cleanPath(job.source)!=job.source || QDir::cleanPath(job.destination)!=job.destination) continue;
          job.reportOrigin=id;
          job.sourceChange=entry.at(9).toInteger();
          job.restored=false;
          job.confirm=true;
          job.manualRetry=true;
          pending<<job;
        }
        const int queued=pending.isEmpty()?0:retryFiles(pending);
        totals.setText(FscText::tr("%1 queued. Check selection, original connection and unchanged sources.").arg(queued));
      };
      QObject::connect(selected,&QPushButton::clicked,&dialog,[retry]{retry(false);});
      QObject::connect(all,&QPushButton::clicked,&dialog,[retry]{retry(true);});
    }
    layout.addWidget(&buttons);
    QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    dialog.exec();
  }
public:
  std::function<int(QList<Job>)> retryFiles;
  void open(const QString & dir) {
    if (dir.isEmpty() || !QDir().mkpath(dir)) return;
    db = std::make_unique<QSettings>(dir + "/transfer-history.ini", QSettings::IniFormat);
    db->setFallbacksEnabled(false);
    prune();
    QObject::connect(&cleanup, &QTimer::timeout, &cleanup, [this] { prune(); });
    cleanup.start(3600000);
  }
  int days() const { return db ? qBound(1, db->value("days", 30).toInt(), 3650) : 30; }
  bool enabled() const { return db && db->value("enabled", true).toBool(); }
  void prune() {
    if (!db) return;
    const auto cutoff = QDateTime::currentDateTimeUtc().addDays(-days()).toMSecsSinceEpoch();
    db->beginGroup("completed");
    for (const auto & id : db->childKeys())
      if (id.section('-',0,0).toLongLong() < cutoff) db->remove(id);
    db->endGroup();
    db->sync();
  }
  QString finish(const Job & job, const QString & connection, const QString & status) {
    if (!enabled()) return {};
    const auto now = QDateTime::currentMSecsSinceEpoch();
    const QString id = QString::number(now) + "-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString result = status.startsWith("failed") ? "Failed" : status.startsWith("partial") ? "Partial" :
      status == "done" ? "Success" : status == "skipped" ? "Skipped" : "Cancelled";
    QJsonArray row{job.started ? job.started : now, now,
      (job.manualRetry ? "Retry · " : "") + job.operation + (job.verification.isEmpty()?QString():" · "+job.verification), safe(connection), safe(job.source),
      safe(job.deliveryTarget.isEmpty() ? job.destination : job.deliveryTarget),
      job.historyBytes->load(), result, job.historyAttempts, reason(status)};
    if (job.report) row.append(files(job,status));
    if (!job.reportOrigin.isEmpty()) {
      row[Details]=reason(status)+" · "+job.reportOrigin;
      const auto key="completed/"+job.reportOrigin;
      auto parent=QJsonDocument::fromJson(db->value(key).toByteArray()).array();
      if (parent.size()>Count) {
        auto entries=parent.at(Count).toArray();
        for (int i=0;i<entries.size();++i) {
          auto entry=entries.at(i).toArray();
          if (entry.size()<11 || entry.at(0)!=job.source || entry.at(5)!="Failed") continue;
          entry[4]=entry.at(4).toInt()+job.historyAttempts;
          if (result=="Success" || result=="Partial") {
            entry[5]=result;
            entry[3]=job.historyBytes->load();
            entry[6]=result=="Partial"?"Source retained":"";
            entry.removeAt(10);
          }
          entries[i]=entry;
        }
        parent[Count]=entries;
        db->setValue(key,QJsonDocument(parent).toJson(QJsonDocument::Compact));
      }
    }
    db->setValue("completed/" + id, QJsonDocument(row).toJson(QJsonDocument::Compact));
    return id;
  }

  void show(QWidget * parent,QString only={}) {
    if (!db) return;
    prune();
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("Transfer history"));
    dialog.resize(1050, 520);
    auto * layout = new QVBoxLayout(&dialog);
    auto * filters = new QHBoxLayout;
    layout->addLayout(filters);
    auto * from = new QDateEdit(QDate::currentDate().addDays(-days()));
    auto * to = new QDateEdit(QDate::currentDate());
    for (auto * date : {from, to}) {
      filters->addWidget(new QLabel(date == from ? FscText::tr("From") : FscText::tr("To")));
      date->setCalendarPopup(true);
      filters->addWidget(date);
    }
    auto * site = new QComboBox;
    site->setObjectName("connections");
    site->addItem(FscText::tr("All connections"));
    auto * result = new QComboBox;
    result->setObjectName("results");
    result->addItems({FscText::tr("All results"), "Success", "Failed", "Cancelled", "Skipped", "Partial"});
    auto * search = new QLineEdit;
    search->setPlaceholderText(FscText::tr("Find file name"));
    search->setObjectName("historySearch");
    filters->addWidget(site);
    filters->addWidget(result);
    filters->addWidget(search, 1);
    auto * table = new QTableWidget(0, Count);
    layout->addWidget(table);
    table->setHorizontalHeaderLabels({FscText::tr("Started"), FscText::tr("Finished"), FscText::tr("Action"),
      FscText::tr("Connection"), FscText::tr("Source"), FscText::tr("Destination"), FscText::tr("Bytes"),
      FscText::tr("Result"), FscText::tr("Attempts"), FscText::tr("Details")});
    table->setSelectionBehavior(QAbstractItemView::SelectRows);
    table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    table->setAlternatingRowColors(true);
    table->verticalHeader()->hide();
    auto filter = [&] {
      for (int row = 0; row < table->rowCount(); ++row) {
        auto value = [&](int col) { return table->item(row, col)->text(); };
        const auto date = table->item(row, End)->data(Qt::UserRole).toDate();
        const auto name = [&](int col) { return QFileInfo(value(col)).fileName().contains(search->text(), Qt::CaseInsensitive); };
        table->setRowHidden(row, date < from->date() || date > to->date() ||
          (site->currentIndex() && value(Connection) != site->currentText()) ||
          (result->currentIndex() && value(Result) != result->currentText()) ||
          (!search->text().isEmpty() && !name(Source) && !name(Target)));
      }
    };
    auto load = [&] {
      table->setRowCount(0);
      db->beginGroup("completed");
      auto ids = db->childKeys();
      ids.sort();
      for (auto it = ids.crbegin(); it != ids.crend(); ++it) {
        if (!only.isEmpty() && only!=*it) continue;
        const auto data = QJsonDocument::fromJson(db->value(*it).toByteArray()).array();
        if (data.size() < Count) continue;
        const int row = table->rowCount();
        table->insertRow(row);
        for (int i = 0; i < Count; ++i) {
          auto * item = new QTableWidgetItem(data[i].toVariant().toString());
          if (i == Start || i == End) {
            auto when = QDateTime::fromMSecsSinceEpoch(data[i].toInteger());
            item->setText(when.toString("yyyy-MM-dd HH:mm:ss"));
            item->setData(Qt::UserRole, i == Start ? QVariant(*it) : QVariant(when.date()));
          }
          if (i==Details && data.size()>Count && !data.at(Count).toArray().isEmpty()) {
            item->setText(item->text().isEmpty()?FscText::tr("File report"):item->text()+" · "+FscText::tr("File report"));
            item->setData(Qt::UserRole,true);
          }
          if (i == Connection && site->findText(item->text()) < 0) site->addItem(item->text());
          item->setToolTip(Qt::convertFromPlainText(item->text()));
          table->setItem(row, i, item);
        }
      }
      db->endGroup();
      filter();
    };
    load();
    table->resizeColumnsToContents();
    for (int i = 0; i < Count; ++i) table->setColumnWidth(i, qMin(240, table->columnWidth(i)));
    for (auto * date : {from, to}) QObject::connect(date, &QDateEdit::dateChanged, &dialog, filter);
    for (auto * box : {site, result}) QObject::connect(box, &QComboBox::currentIndexChanged, &dialog, filter);
    QObject::connect(search, &QLineEdit::textChanged, &dialog, filter);
    auto * footer = new QHBoxLayout;
    layout->addLayout(footer);
    auto * save = new QCheckBox(FscText::tr("Save completed transfers"));
    save->setChecked(enabled());
    footer->addWidget(save);
    auto * keep = new QSpinBox;
    keep->setRange(1,3650);
    keep->setValue(days());
    keep->setSuffix(FscText::tr(" days"));
    footer->addWidget(new QLabel(FscText::tr("Keep for")));
    footer->addWidget(keep);
    footer->addStretch();
    auto *report=new QPushButton(FscText::tr("File report"));
    report->setObjectName("showReport");
    footer->addWidget(report);
    report->setEnabled(false);
    QObject::connect(table,&QTableWidget::itemSelectionChanged,&dialog,[&] {
      const auto selected=table->selectionModel()->selectedRows();
      report->setEnabled(selected.size()==1 && table->item(selected.first().row(),Details)->data(Qt::UserRole).toBool());
    });
    QObject::connect(report,&QPushButton::clicked,&dialog,[&] {
      const auto selected=table->selectionModel()->selectedRows();
      if (selected.size()==1) showReport(&dialog,selected.first().data(Qt::UserRole).toString());
    });
    QObject::connect(table,&QTableWidget::cellDoubleClicked,&dialog,[&](int r,int){
      showReport(&dialog,table->item(r,Start)->data(Qt::UserRole).toString());
    });
    auto * remove = new QPushButton(FscText::tr("Delete selected"));
    auto * clear = new QPushButton(FscText::tr("Clear history"));
    auto * close = new QPushButton(FscText::tr("Close"));
    for (auto * b : {remove, clear, close}) footer->addWidget(b);
    QObject::connect(save, &QCheckBox::toggled, &dialog, [&](bool on) { db->setValue("enabled",on); db->sync(); });
    QObject::connect(keep, &QSpinBox::editingFinished, &dialog, [&] {
      if (days() == keep->value()) return;
      db->setValue("days",keep->value());
      prune();
      load();
    });
    QObject::connect(remove, &QPushButton::clicked, &dialog, [&] {
      for (const auto & index : table->selectionModel()->selectedRows())
        if (!table->isRowHidden(index.row())) db->remove("completed/" + index.data(Qt::UserRole).toString());
      db->sync();
      load();
    });
    QObject::connect(clear, &QPushButton::clicked, &dialog, [&] {
      if (QMessageBox::question(&dialog, dialog.windowTitle(), FscText::tr("Delete all transfer history?"),
          QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
      db->remove("completed");
      db->sync();
      load();
    });
    QObject::connect(close, &QPushButton::clicked, &dialog, &QDialog::accept);
    dialog.exec();
  }
};
}
