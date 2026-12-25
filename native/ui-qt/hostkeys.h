#pragma once
#include "enginebridge.h"
#include "translations.h"
#include <QApplication>
#include <QClipboard>
#include <QCryptographicHash>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtEndian>
#include <algorithm>
#include <cctype>

namespace hostkeys {
inline QByteArray field(const QByteArray &bytes)
{
  const quint32 size=qToBigEndian(quint32(bytes.size()));
  return QByteArray(reinterpret_cast<const char*>(&size),4)+bytes;
}

// Convert PuTTY's public cache fields into SSH wire strings. Accept a key
// only if the engine can read the resulting OpenSSH line back identically.
inline QByteArray publicBlob(QByteArray type,QByteArray cache)
{
  if (cache.size()>16384) return {};
  auto fields=cache.split(',');
  const bool ed=type=="ssh-ed25519" || type=="ssh-ed448";
  const bool ec=type.startsWith("ecdsa-sha2-");
  if (!ed && !ec && type!="ssh-rsa" && type!="ssh-dss") return {};
  QByteArray blob=field(type);
  int width=0;
  if (ec) {
    const auto curve=fields.takeFirst();
    if ("ecdsa-sha2-"+curve!=type) return {};
    width=curve=="nistp256" ? 32 : curve=="nistp384" ? 48 : curve=="nistp521" ? 66 : 0;
    if (!width) return {};
    blob+=field(curve);
  } else if (ed) width=type=="ssh-ed25519" ? 32 : 57;
  if (fields.size()!=(type=="ssh-dss" ? 4 : 2)) return {};
  for (auto &part : fields) {
    if (!part.startsWith("0x") || part.size()<3) return {};
    const auto hex=part.mid(2);
    if (!std::all_of(hex.begin(),hex.end(),[](unsigned char c){return std::isxdigit(c);})) return {};
    part=QByteArray::fromHex(hex);
    if (width) {
      if (part.size()>width) return {};
      part=part.rightJustified(width,'\0');
    } else {
      if (part.isEmpty() || part.front()==0) return {};
      if (part.front()&0x80) part.prepend('\0');
      blob+=field(part);
    }
  }
  if (ec) blob+=field(QByteArray(1,'\4')+fields[0]+fields[1]);
  if (ed) {
    auto y=fields[1];
    std::reverse(y.begin(),y.end());
    y[y.size()-1]=char((y.back()&127)|((fields[0].back()&1)<<7));
    blob+=field(y);
  }
  return blob;
}
inline QString fingerprint(const QByteArray &blob)
{
  return "SHA256:"+QString::fromLatin1(QCryptographicHash::hash(blob,QCryptographicHash::Sha256)
                                           .toBase64(QByteArray::OmitTrailingEquals));
}

struct Key {
  engine::HostEntry original;
  int index;
  QString host,port,type,line,hash;
};

inline QString decodeLine(const QString &type,const QString &line)
{
  if (line.size()>24576 || line.contains('\n') || line.contains('\r')) return {};
  const auto words=line.simplified().split(' ');
  if (words.size()<2 || words.first()!=type) return {};
  const auto blob=QByteArray::fromBase64(words[1].toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
  if (blob.isEmpty() || !blob.startsWith(field(type.toLatin1()))) return {};
  const auto cache=QString::fromStdString(engine::hostKeyFromOpenSSH((type+" "+words[1]).toStdString()));
  return !cache.isEmpty() && publicBlob(type.toLatin1(),cache.toLatin1())==blob ? cache : QString();
}

inline void show(QWidget *parent)
{
  QDialog d(parent);
  d.setWindowTitle(FscText::tr("SSH host keys"));
  d.resize(860,460);
  auto *layout=new QVBoxLayout(&d);
  auto *search=new QLineEdit;
  search->setPlaceholderText(FscText::tr("Search by host, port, type or fingerprint"));
  search->setObjectName("keySearch");
  layout->addWidget(search);
  auto *table=new QTreeWidget;
  table->setRootIsDecorated(false);
  table->setHeaderLabels({FscText::tr("Host"),FscText::tr("Port"),FscText::tr("Key type"),"SHA-256"});
  table->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  table->header()->setStretchLastSection(false);
  layout->addWidget(table);
  auto *compare=new QLineEdit;
  compare->setMaxLength(32768);
  compare->setObjectName("compareKey");
  compare->setPlaceholderText(FscText::tr("Paste a SHA256 fingerprint or an OpenSSH public key to compare"));
  layout->addWidget(compare);
  auto *status=new QLabel;
  status->setObjectName("comparison");
  layout->addWidget(status);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
  auto button=[&](QString title,const char *name) {
    auto *b=buttons->addButton(title,QDialogButtonBox::ActionRole);
    b->setObjectName(name);
    b->setAutoDefault(false);
    return b;
  };
  auto *copy=button(FscText::tr("Copy public key"),"copyPublic");
  auto *hash=button(FscText::tr("Copy fingerprint"),"copyHash");
  auto *replace=button(FscText::tr("Replace with pasted key…"),"replaceKey");
  auto *remove=button(FscText::tr("Remove…"),"removeKey");
  layout->addWidget(buttons);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
  QList<Key> keys;
  auto current=[&]() -> const Key* {
    int row=table->indexOfTopLevelItem(table->currentItem());
    return row<0 || row>=keys.size() || table->currentItem()->isHidden() ? nullptr : &keys[row];
  };
  auto refresh=[&] {
    const auto *key=current();
    const auto input=compare->text().trimmed();
    const bool valid=key && !key->hash.isEmpty();
    copy->setEnabled(valid);
    hash->setEnabled(valid);
    remove->setEnabled(key);
    replace->setEnabled(false);
    status->clear();
    if (!valid || input.isEmpty()) return;
    bool match=false;
    if (input.startsWith("SHA256:")) {
      auto bytes=QByteArray::fromBase64(input.mid(7).toLatin1(),QByteArray::AbortOnBase64DecodingErrors);
      if (bytes.size()!=32 || bytes.toBase64(QByteArray::OmitTrailingEquals)!=input.mid(7).toLatin1()) {
        status->setText(FscText::tr("Invalid comparison value")); return;
      }
      match=input==key->hash;
    } else {
      const auto type=input.simplified().section(' ',0,0);
      static const QStringList allowed={"ssh-ed25519","ssh-ed448","ssh-rsa","ssh-dss",
        "ecdsa-sha2-nistp256","ecdsa-sha2-nistp384","ecdsa-sha2-nistp521"};
      const auto cache=allowed.contains(type) ? decodeLine(type,input) : QString();
      if (cache.isEmpty()) { status->setText(FscText::tr("Invalid comparison value")); return; }
      match=fingerprint(publicBlob(type.toLatin1(),cache.toLatin1()))==key->hash;
      replace->setEnabled(!match && type==key->type &&
                          !QString::fromStdString(key->original.value).split(';').contains(cache));
    }
    status->setText(match ? FscText::tr("Match") : FscText::tr("Mismatch"));
  };
  auto filter=[&] {
    QTreeWidgetItem *first=nullptr;
    for (int i=0;i<keys.size();++i) {
      const auto &k=keys[i];
      const bool visible=(k.host+":"+k.port+" "+k.type+" "+k.hash).contains(search->text(),Qt::CaseInsensitive);
      table->topLevelItem(i)->setHidden(!visible);
      if (visible && !first) first=table->topLevelItem(i);
    }
    if (!current()) table->setCurrentItem(first);
    refresh();
  };
  auto load=[&] {
    table->clear(); keys.clear(); compare->clear();
    std::vector<engine::HostEntry> entries;
    if (!engine::hostEntries(entries)) {
      refresh();
      status->setText(FscText::tr("Cannot read the SSH host key store."));
      return;
    }
    for (const auto &entry : entries) {
      const auto name=QByteArray::fromStdString(entry.name);
      const auto at=name.indexOf('@'), colon=name.indexOf(':',at+1);
      if (at<=0 || colon<=at+1) continue;
      auto type=name.left(at);
      if (type=="rsa2") type="ssh-rsa";
      if (type=="dss") type="ssh-dss";
      const auto values=QByteArray::fromStdString(entry.value).split(';');
      for (int i=0;i<values.size();++i) {
        const auto blob=publicBlob(type,values[i]);
        const auto line=type+" "+blob.toBase64();
        const bool valid=!blob.isEmpty() && engine::hostKeyFromOpenSSH(line.toStdString())==values[i].toStdString();
        Key key{entry,i,QString::fromUtf8(QByteArray::fromPercentEncoding(name.mid(colon+1))),
                QString::fromLatin1(name.mid(at+1,colon-at-1)),QString::fromLatin1(type),
                valid ? QString::fromLatin1(line) : QString(),valid ? fingerprint(blob) : QString()};
        keys.append(key);
        new QTreeWidgetItem(table,{key.host,key.port,key.type,valid ? key.hash : FscText::tr("Unknown format")});
      }
    }
    filter();
  };
  auto change=[&](bool erase) {
    if (!current()) return;
    const auto key=*current();
    auto values=QString::fromStdString(key.original.value).split(';');
    const auto replacement=erase ? QString() : decodeLine(key.type,compare->text().trimmed());
    const auto old=key.hash.isEmpty() ? values[key.index] : key.hash;
    QString question=FscText::tr("Remove the trusted key for %1:%2 (%3)?\n%4").arg(key.host,key.port,key.type,old);
    if (erase) values.removeAt(key.index);
    else {
      if (replacement.isEmpty() || values.contains(replacement)) return;
      const auto next=fingerprint(publicBlob(key.type.toLatin1(),replacement.toLatin1()));
      question=FscText::tr("Replace the trusted key for %1:%2 (%3)?\nCurrent: %4\nNew: %5\nVerify both fingerprints independently.").arg(key.host,key.port,key.type,old,next);
      values[key.index]=replacement;
    }
    QMessageBox prompt(QMessageBox::Warning,d.windowTitle(),question,QMessageBox::Yes|QMessageBox::Cancel,&d);
    prompt.setTextFormat(Qt::PlainText);
    prompt.setDefaultButton(QMessageBox::Cancel);
    if (prompt.exec()!=QMessageBox::Yes) return;
    const bool ok=engine::updateHostEntry(key.original,values.join(';').toStdString());
    load();
    if (!ok) status->setText(FscText::tr("Could not update this key. Check the current entry and try again."));
  };
  QObject::connect(search,&QLineEdit::textChanged,&d,filter);
  QObject::connect(table,&QTreeWidget::currentItemChanged,&d,refresh);
  QObject::connect(compare,&QLineEdit::textChanged,&d,refresh);
  QObject::connect(copy,&QPushButton::clicked,&d,[&]{ if (current()) QApplication::clipboard()->setText(current()->line); });
  QObject::connect(hash,&QPushButton::clicked,&d,[&]{ if (current()) QApplication::clipboard()->setText(current()->hash); });
  QObject::connect(replace,&QPushButton::clicked,&d,[&]{ change(false); });
  QObject::connect(remove,&QPushButton::clicked,&d,[&]{ change(true); });
  load();
  d.exec();
}
}
