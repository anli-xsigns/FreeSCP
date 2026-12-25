#pragma once
#include "contentreader.h"
#include "panellogic.h"
#include "translations.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QStringConverter>
#include <limits>
#include <memory>

struct SearchFilters {
  qint64 low=-1, high=-1, limit=-1;
  QDate first, last;
  int kind=0;
  QString needle;
  bool sensitive=false;

  bool accepts(const engine::FoundFile &f) const {
    if ((kind==1 && (f.isDir || f.link)) || (kind==2 && (!f.isDir || f.link)) || (kind==3 && !f.link)) return false;
    if ((low>=0 && f.size<low) || (high>=0 && f.size>high)) return false;
    if (first.isValid() || last.isValid()) {
      if (!f.modifiedSecs) return false;
      auto date = QDateTime::fromSecsSinceEpoch(panellogic::wallSecondsSince1970(f.modifiedSecs),Qt::UTC).date();
      if ((first.isValid() && date<first) || (last.isValid() && date>last)) return false;
    }
    return true;
  }
  enum Result { Missing, Match, Skipped };
  Result scan(const engine::FoundFile &file, bool remote, const content::Stop &stop) const {
    if (needle.isEmpty()) return Match;
    if (file.isDir || file.link || file.size<0 || (limit>=0 && file.size>limit)) return Skipped;
    QStringDecoder decoder(QStringDecoder::Utf8);
    QString tail;
    bool found=false;
    auto block = [&](const QByteArray &bytes) {
      if (bytes.contains('\0')) return false;
      QString chunk = decoder(bytes);
      if (decoder.hasError()) return false;
      if (!found) {
        tail += chunk;
        found = tail.contains(needle,sensitive ? Qt::CaseSensitive : Qt::CaseInsensitive);
        tail = tail.right(needle.size());
      }
      return true;
    };
    if (!content::read(QString::fromStdString(file.path),remote,file.size,stop,block)) return Skipped;
    // A final ASCII sentinel detects truncated multibyte sequences.
    const QString end = decoder(QByteArray(" "));
    Q_UNUSED(end);
    if (decoder.hasError()) return Skipped;
    return found ? Match : Missing;
  }
};

struct FilterForm {
  QWidget *box = new QWidget;
  QFormLayout *layout = new QFormLayout(box);
  QComboBox *units = new QComboBox, *kind = new QComboBox;
  QCheckBox *sensitive = new QCheckBox(FscText::tr("Case sensitive"));
  QLineEdit *low, *high, *first, *last, *text, *limit;
  FilterForm() {
    auto field = [](QString key,QString placeholder) {
      auto line = new QLineEdit;
      line->setObjectName(key);
      line->setPlaceholderText(placeholder);
      return line;
    };
    auto sizes = new QHBoxLayout;
    sizes->addWidget(low=field("minimum",FscText::tr("Minimum")));
    sizes->addWidget(high=field("maximum",FscText::tr("Maximum")));
    units->addItems({"B","KiB","MiB","GiB"});
    sizes->addWidget(units);
    layout->addRow(FscText::tr("Size"),sizes);
    auto dates = new QHBoxLayout;
    dates->addWidget(first=field("first","YYYY-MM-DD"));
    dates->addWidget(last=field("last","YYYY-MM-DD"));
    kind->setObjectName("kind");
    kind->addItems({FscText::tr("Any type"),FscText::tr("Files"),FscText::tr("Folders"),FscText::tr("Symbolic links")});
    dates->addWidget(kind);
    layout->addRow(FscText::tr("Modified from / to"),dates);
    auto words = new QHBoxLayout;
    words->addWidget(text=field("needle",FscText::tr("Optional literal UTF-8 text")));
    words->addWidget(sensitive);
    words->addWidget(limit=field("limit",FscText::tr("Maximum MiB per file")));
    limit->setText("16");
    layout->addRow(FscText::tr("Contents"),words);
  }
  bool parse(SearchFilters &f) const {
    auto size = [](QLineEdit *line,int shift,qint64 &out) {
      if (line->text().isEmpty()) return true;
      bool ok;
      const auto n=line->text().toLongLong(&ok);
      if (!ok || n<0 || n>(std::numeric_limits<qint64>::max()>>shift)) return false;
      out=n<<shift;
      return true;
    };
    f.kind=kind->currentIndex();
    f.needle=text->text();
    f.sensitive=sensitive->isChecked();
    f.first=QDate::fromString(first->text(),Qt::ISODate);
    f.last=QDate::fromString(last->text(),Qt::ISODate);
    return size(low,10*units->currentIndex(),f.low) && size(high,10*units->currentIndex(),f.high) &&
      (f.high<0 || f.low<=f.high) && (first->text().isEmpty() || f.first.isValid()) &&
      (last->text().isEmpty() || f.last.isValid()) && (!f.first.isValid() || !f.last.isValid() || f.first<=f.last) &&
      (f.needle.isEmpty() || (size(limit,20,f.limit) && f.limit>=0));
  }
};
