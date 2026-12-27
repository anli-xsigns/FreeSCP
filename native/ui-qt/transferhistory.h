#pragma once
#include "translations.h"
#include "transferjob.h"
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

public:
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
    const QJsonArray row{job.started ? job.started : now, now,
      (job.manualRetry ? "Retry · " : "") + job.operation + (job.verification.isEmpty()?QString():" · "+job.verification), safe(connection), safe(job.source),
      safe(job.deliveryTarget.isEmpty() ? job.destination : job.deliveryTarget),
      job.historyBytes->load(), result, job.historyAttempts, reason(status)};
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
        if (data.size() != Count) continue;
        const int row = table->rowCount();
        table->insertRow(row);
        for (int i = 0; i < Count; ++i) {
          auto * item = new QTableWidgetItem(data[i].toVariant().toString());
          if (i == Start || i == End) {
            auto when = QDateTime::fromMSecsSinceEpoch(data[i].toInteger());
            item->setText(when.toString("yyyy-MM-dd HH:mm:ss"));
            item->setData(Qt::UserRole, i == Start ? QVariant(*it) : QVariant(when.date()));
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
