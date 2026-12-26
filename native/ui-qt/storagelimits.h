#pragma once
#include "storagehistory.h"
#include <QFormLayout>
#include <QLineEdit>
#include <QRegularExpressionValidator>

namespace storage {
enum class Metric { Logical,Blocks,Free };
inline QString metricName(Metric metric) {
  return metric==Metric::Free?FscText::tr("Minimum free space"):FscText::tr("Maximum folder size")+" · "+unit(metric==Metric::Blocks);
}
inline QString ruleKey(const QString &target,const QString &path,Metric metric) {
  return "storage/thresholds/"+seriesId(target,path,false)+"/"+QString::number(int(metric));
}
inline void configure(const QString &target,const QString &path,Metric metric,qint64 limit,bool enabled) {
  QSettings s;
  const auto key=ruleKey(target,path,metric);
  auto rule=s.value(key).toMap();
  if (!enabled || !rule.value("enabled").toBool() || rule.value("limit").toLongLong()!=limit)
    rule.remove("active");
  rule["enabled"]=enabled;
  rule["limit"]=limit;
  rule["path"]=path;
  rule["target"]=target;
  rule["metric"]=int(metric);
  s.setValue(key,rule);
}
inline QString evaluate(const QString &target,const QString &path,Metric metric,qint64 value,
                        const QDateTime &time,bool usable) {
  QSettings s;
  const auto key=ruleKey(target,path,metric);
  auto rule=s.value(key).toMap();
  if (!rule.value("enabled").toBool() || rule.value("target")!=target ||
      rule.value("path")!=path || rule.value("metric").toInt()!=int(metric)) return {};
  const auto limit=rule.value("limit").toLongLong();
  const auto title=target+" · "+path+" · "+time.toString(Qt::ISODate)+" · "+metricName(metric);
  if (!usable || value<0 || !time.isValid()) return title+" · "+FscText::tr("Unknown");
  const bool reached=metric==Metric::Free?value<=limit:value>=limit;
  if (rule.value("active").toBool()==reached) return {};
  rule["active"]=reached;
  s.setValue(key,rule);
  return reached ? title+FscText::tr(" · %1 B (limit %2 B)").arg(value).arg(limit) : QString();
}
inline void settings(QWidget *parent,const QString &target,const QString &path) {
  if (target.isEmpty() || path.isEmpty()) return;
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Storage thresholds"));
  QFormLayout layout(&dialog);
  auto *title=new QLabel;
  title->setTextFormat(Qt::PlainText);
  title->setText(target+"\n"+path);
  layout.addRow(title);
  QMap<Metric,QPair<QCheckBox*,QLineEdit*>> inputs;
  QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  auto check=[&] {
    bool valid=true;
    for (const auto &row:inputs) {
      bool ok=false;
      row.second->text().toLongLong(&ok);
      if (row.first->isChecked() && !ok) valid=false;
      row.second->setEnabled(row.first->isChecked());
    }
    buttons.button(QDialogButtonBox::Ok)->setEnabled(valid);
  };
  for (auto m:{Metric::Logical,Metric::Blocks,Metric::Free}) {
    auto *enabled=new QCheckBox(metricName(m)+" (B)");
    const auto rule=QSettings().value(ruleKey(target,path,m)).toMap();
    enabled->setChecked(rule.value("enabled").toBool());
    auto *amount=new QLineEdit(rule.value("limit",0).toString());
    amount->setValidator(new QRegularExpressionValidator(QRegularExpression("[0-9]{1,19}"),amount));
    inputs[m]={enabled,amount};
    layout.addRow(enabled,amount);
    QObject::connect(enabled,&QCheckBox::toggled,&dialog,check);
    QObject::connect(amount,&QLineEdit::textChanged,&dialog,check);
  }
  check();
  layout.addRow(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  if (!dialog.exec()) return;
  for (auto it=inputs.begin();it!=inputs.end();++it)
    configure(target,path,it.key(),it->second->text().toLongLong(),it->first->isChecked());
}
}
