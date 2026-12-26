#pragma once
#include "sitetags.h"
#include "transferdialog.h"
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFormLayout>
#include <QTableWidget>
#include <QHeaderView>
#include <QUuid>

namespace siteFields {
inline QString transferKey(const QString &id) { return "transferProfiles/"+id+"/selection"; }
inline QStringList keys() { return {"protocol","port","localDir","remoteDir","tags","preset"}; }
inline QStringList protocols() { return {"SFTP","SCP","FTP","WebDAV (HTTP)","Amazon S3 (HTTPS)","FTP (TLS explicit)","FTP (TLS implicit)","WebDAV (HTTPS)"}; }
inline QStringList labels() {
  return {FscText::tr("Protocol"),FscText::tr("Port"),FscText::tr("Local start folder"),
          FscText::tr("Remote start folder"),FscText::tr("Tags"),FscText::tr("Transfer preset")};
}
using Fields=QMap<QString,QVariant>;

// An explicit allowlist shared with the template editor. Never load credentials.
inline Fields read(QString name) {
  QSettings s;
  const auto base="sites/"+name+"/";
  const auto id=s.value(base+"siteId").toString();
  int protocol=s.value(base+"protocol",0).toInt();
  const bool tls=s.value(base+"tls",protocol==3 && s.value(base+"port").toInt()==443).toBool();
  if (tls && protocol==2) protocol=s.value(base+"ftpExplicitTls",true).toBool()?5:6;
  else if (tls && protocol==3) protocol=7;
  return {{"protocol",protocol},{"port",s.value(base+"port",22).toInt()},
          {"localDir",s.value(base+"localDir").toString()},{"remoteDir",s.value(base+"remoteDir").toString()},
          {"tags",siteTags::read(name)},{"preset",QUuid(id).isNull()?QString():s.value(transferKey(id)).toString()}};
}
inline QString display(const QString &key,const QVariant &v,const TransferPresets &presets) {
  if (key=="protocol") return protocols().value(v.toInt());
  if (key=="tags") return v.toStringList().join(", ");
  if (key=="preset") {
    if (v.toString().isEmpty()) return FscText::tr("Global settings");
    if (v=="custom") return FscText::tr("Custom settings");
    return presets.value(v.toString()).name;
  }
  return v.toString();
}
inline void write(const QString &name,const Fields &fields) {
  QSettings s;
  const auto base="sites/"+name+"/";
  for (auto it=fields.cbegin();it!=fields.cend();++it) {
    if (!keys().contains(it.key()) || it.key()=="protocol") continue;
    if (it.key()=="preset") {
      auto id=s.value(base+"siteId").toString();
      if (QUuid(id).isNull()) {
        id=QUuid::createUuid().toString(QUuid::WithoutBraces);
        s.setValue(base+"siteId",id);
      }
      s.setValue(transferKey(id),it.value());
    } else s.setValue(base+it.key(),it.value());
  }
}

inline bool edit(QWidget *parent,QStringList names,Fields *draft=nullptr,bool folder=false) {
  names.removeDuplicates();
  if (!draft && names.size()<2) return false;
  const auto presets=loadTransferPresets();
  const auto fields=keys();
  const auto titles=labels();
  QDialog dlg(parent);
  dlg.setWindowTitle(draft?FscText::tr("Template fields"):FscText::tr("Edit connections"));
  dlg.resize(680,470);
  auto *layout=new QVBoxLayout(&dlg);
  auto *form=new QFormLayout;
  layout->addLayout(form);
  QMap<QString,Fields> original;
  if (draft) original.insert(FscText::tr("Template"),*draft);
  else for (const auto &name:names) original.insert(name,read(name));
  QMap<QString,QCheckBox*> enabled;
  QMap<QString,QLineEdit*> text;
  QMap<QString,QComboBox*> combos;
  for (int i=draft?0:1;i<fields.size();++i) {
    const auto key=fields[i];
    if (folder && (key=="protocol" || key=="preset")) continue;
    const auto first=original.first().value(key);
    bool mixed=false;
    for (const auto &profile:original) if (profile.value(key)!=first) mixed=true;
    auto *check=new QCheckBox(titles[i]+(mixed?FscText::tr(" (mixed)"):QString()));
    enabled.insert(key,check);
    check->setObjectName("change_"+key);
    QWidget *input=nullptr;
    if (key=="protocol" || key=="preset") {
      auto *box=new QComboBox;
      if (key=="protocol") {
        for (auto p:protocols()) box->addItem(p,box->count());
      } else {
        box->addItem(FscText::tr("Global settings"),QString());
        for (auto p=presets.cbegin();p!=presets.cend();++p) box->addItem(p->name,p.key());
      }
      box->setCurrentIndex(mixed?-1:box->findData(first));
      input=box;
      combos.insert(key,box);
    } else {
      auto *line=new QLineEdit;
      if (!mixed) line->setText(display(key,first,presets));
      if (key=="tags") line->setPlaceholderText(FscText::tr("Comma-separated tags"));
      input=line;
      text.insert(key,line);
    }
    input->setObjectName("new_"+key);
    input->setEnabled(false);
    QObject::connect(check,&QCheckBox::toggled,input,&QWidget::setEnabled);
    check->setChecked(draft && first.isValid() && (!combos.contains(key) || combos[key]->currentIndex()>=0));
    form->addRow(check,input);
  }
  auto *preview=new QTableWidget(0,4);
  preview->setEditTriggers(QAbstractItemView::NoEditTriggers);
  preview->setHorizontalHeaderLabels({FscText::tr("Connection"),FscText::tr("Setting"),FscText::tr("Before"),FscText::tr("After")});
  preview->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  layout->addWidget(preview);
  auto *error=new QLabel;
  error->setWordWrap(true);
  layout->addWidget(error);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  Fields changes;
  auto update=[&] {
    changes.clear();
    error->clear();
    preview->setRowCount(0);
    for (int i=0;i<fields.size();++i) {
      const auto key=fields[i];
      if (!enabled.contains(key) || !enabled[key]->isChecked()) continue;
      QVariant value=combos.contains(key)?combos[key]->currentData():QVariant(text[key]->text().trimmed());
      if (!value.isValid()) error->setText(FscText::tr("Choose a value for each selected setting."));
      if (key=="port") {
        value=value.toInt();
        if (value.toInt()<1 || value.toInt()>65535) error->setText(FscText::tr("Enter a port from 1 to 65535."));
        QSet<int> families;
        for (const auto &p:original) {
          const int protocol=p.value("protocol").toInt();
          families.insert(protocol==1?0:protocol);
        }
        if (families.size()>1) error->setText(FscText::tr("Change ports separately for incompatible protocols."));
      } else if (key.endsWith("Dir") && !value.toString().isEmpty() && !QDir::isAbsolutePath(value.toString())) {
        error->setText(FscText::tr("Use absolute start folders or leave them empty."));
      } else if (key=="tags" && draft && !text[key]->isModified()) {
        value=original.first().value(key,QStringList{});
      } else if (key=="tags") {
        QStringList tags;
        QSet<QString> used;
        if (!value.toString().isEmpty()) for (auto tag:value.toString().split(',')) {
          const auto normalized=siteTags::normalized(tag);
          if (normalized.isEmpty() || used.contains(normalized)) error->setText(FscText::tr("Use distinct, nonempty tags."));
          used.insert(normalized);
          tags.append(tag.simplified());
        }
        value=tags;
      }
      changes.insert(key,value);
      for (auto p=original.cbegin();p!=original.cend();++p) {
        int r=preview->rowCount();
        preview->insertRow(r);
        int column=0;
        for (const auto &v:{p.key(),titles[i],display(key,p->value(key),presets),display(key,value,presets)}) {
          auto *item=new QTableWidgetItem(v);
          item->setToolTip(v.toHtmlEscaped());
          preview->setItem(r,column++,item);
        }
      }
    }
    buttons->button(QDialogButtonBox::Ok)->setEnabled((folder || !changes.isEmpty()) && error->text().isEmpty());
  };
  for (auto *c:enabled) QObject::connect(c,&QCheckBox::toggled,&dlg,update);
  for (auto *c:combos) QObject::connect(c,&QComboBox::currentIndexChanged,&dlg,update);
  for (auto *l:text) QObject::connect(l,&QLineEdit::textChanged,&dlg,update);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  update();
  if (dlg.exec()!=QDialog::Accepted) return false;
  if (draft) *draft=changes;
  else for (const auto &name:names) write(name,changes);
  return true;
}
}
