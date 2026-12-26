#pragma once
#include "storagehistory.h"
#include <QFileDialog>
#include <QLineEdit>
#include <QFormLayout>
#include <QRegularExpression>

namespace storage {
struct Export {
  QStringList headers;
  QList<QStringList> rows;
};
inline Export report(const QJsonObject &a,const QJsonObject &b,const QString &filter) {
  Export result;
  result.headers={FscText::tr("Path"),FscText::tr("Measurement"),FscText::tr("Time"),
                  FscText::tr("Bytes"),FscText::tr("Status")};
  if (!b.isEmpty()) result.headers<<FscText::tr("Second time")<<FscText::tr("Second size (B)")<<FscText::tr("Change (B)");
  const auto label=unit(a["blocks"].toBool())+" (B)";
  const auto time=a["time"].toString();
  auto size=[](const QJsonObject &v) {
    return v["complete"].toBool()?QString::number(v["total"].toInteger()):QString();
  };
  const bool partial=!a["complete"].toBool() || (!b.isEmpty() && !b["complete"].toBool());
  QMap<QString,QString> first,second;
  for (const auto &v:a["entries"].toArray()) {
    const auto obj=v.toObject();
    const auto path=obj["path"].toString();
    if (!path.contains(filter,Qt::CaseInsensitive)) continue;
    if (!b.isEmpty()) first[path]=size(obj);
    else result.rows.append({path,label,time,size(obj),partial || !obj["complete"].toBool()?
        FscText::tr("Incomplete"):FscText::tr("Measured")});
  }
  if (!b.isEmpty()) {
    for (const auto &v:b["entries"].toArray()) second[v.toObject()["path"].toString()]=size(v.toObject());
    for (const auto &row:changes(a,b,true)) {
      if (!row.path.contains(filter,Qt::CaseInsensitive)) continue;
      result.rows.append({row.path,label,time,first.value(row.path),row.state+(partial?" · "+FscText::tr("Incomplete"):QString()),
        b["time"].toString(),second.value(row.path),row.known?QString::number(row.delta):QString()});
    }
  }
  return result;
}
inline QByteArray serialize(const Export &data,bool html) {
  QString out;
  if (html) out="<!doctype html><meta charset=\"utf-8\"><meta http-equiv=\"Content-Security-Policy\" content=\"default-src 'none'\"><table>";
  auto append=[&](const QStringList &fields,bool title) {
    QStringList columns;
    int index=0;
    for (auto value:fields) {
      if (html) {
        const auto tag=title?QString("th"):QString("td");
        columns<<"<"+tag+"><pre>"+value.toHtmlEscaped()+"</pre></"+tag+">";
      } else {
        if (index==0 && value.contains(QRegularExpression("^[\\s\\p{Cf}]*[=+@\\-＝＋＠－]"))) value.prepend('\'');
        columns<<"\""+value.replace("\"","\"\"")+"\"";
      }
      ++index;
    }
    out+=html?"<tr>"+columns.join("")+"</tr>":columns.join(",")+"\r\n";
  };
  append(data.headers,true);
  for (const auto &row:data.rows) append(row,false);
  if (html) out+="</table>";
  return out.toUtf8();
}
inline bool saveReport(const Export &data,bool html,const QString &path) {
  QSaveFile file(path);
  const auto bytes=serialize(data,html);
  return file.open(QIODevice::WriteOnly) && file.setPermissions(QFile::ReadOwner|QFile::WriteOwner) &&
         file.write(bytes)==bytes.size() && file.commit();
}
inline void exportDialog(QWidget *parent,const QString &target,const Scan &scan,const History &history={}) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Export storage analysis"));
  QVBoxLayout layout(&dialog);
  QComboBox scope,from,to,format;
  if (!scan.root.isEmpty()) scope.addItem(FscText::tr("Current analysis")+" · "+scan.root,QString());
  for (const auto &id:history.series()) {
    const auto series=history.read(id);
    if (series.size()>=2) scope.addItem(FscText::tr("Compare measurements")+" · "+describe(series.first().toObject()),id);
  }
  layout.addWidget(&scope);
  layout.addWidget(&from);
  layout.addWidget(&to);
  QLineEdit filter;
  filter.setPlaceholderText(FscText::tr("Filter exported paths"));
  layout.addWidget(&filter);
  format.addItems({"CSV","HTML"});
  layout.addWidget(&format);
  QTableWidget preview;
  preview.setEditTriggers(QAbstractItemView::NoEditTriggers);
  layout.addWidget(&preview);
  QDialogButtonBox buttons(QDialogButtonBox::Save|QDialogButtonBox::Cancel);
  layout.addWidget(&buttons);
  Export data;
  QJsonArray values;
  auto render=[&] {
    data={};
    if (!values.isEmpty() && from.currentIndex()>=0 && to.currentIndex()>=0)
      data=report(values[from.currentIndex()].toObject(),values[to.currentIndex()].toObject(),filter.text());
    else if (scope.currentIndex()>=0 && scope.currentData().toString().isEmpty())
      data=report(snapshot(target,scan),{},filter.text());
    buttons.button(QDialogButtonBox::Save)->setEnabled(!data.rows.isEmpty());
    preview.setColumnCount(data.headers.size());
    preview.setHorizontalHeaderLabels(data.headers);
    preview.setRowCount(data.rows.size());
    for (int i=0;i<data.rows.size();++i)
      for (int j=0;j<data.headers.size();++j) preview.setItem(i,j,new QTableWidgetItem(data.rows[i][j]));
    preview.resizeColumnsToContents();
  };
  auto select=[&] {
    QSignalBlocker left(from),right(to);
    from.clear();
    to.clear();
    const auto id=scope.currentData().toString();
    values=id.isEmpty()?QJsonArray():history.read(id);
    for (auto *box:{&from,&to}) {
      box->setVisible(!values.isEmpty());
      for (const auto &v:values) box->addItem(v.toObject()["time"].toString());
    }
    from.setCurrentIndex(1);
    render();
  };
  QObject::connect(&scope,&QComboBox::currentIndexChanged,&dialog,select);
  for (auto *box:{&from,&to}) QObject::connect(box,&QComboBox::currentIndexChanged,&dialog,render);
  QObject::connect(&filter,&QLineEdit::textChanged,&dialog,render);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  select();
  dialog.resize(880,510);
  if (!dialog.exec()) return;
  const bool html=format.currentIndex()==1;
  const auto path=QFileDialog::getSaveFileName(parent,dialog.windowTitle(),html?"FreeSCP.html":"FreeSCP.csv",html?"*.html":"*.csv");
  if (!path.isEmpty() && !saveReport(data,html,path))
    QMessageBox::warning(parent,dialog.windowTitle(),FscText::tr("Could not write the file."));
}
}
