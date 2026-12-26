#pragma once
#include "logindialog.h"
#include "translations.h"
#include <QDialog>
#include <QSet>
#include <QDialogButtonBox>
#include <QFile>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTableWidget>
#include <QUrl>
#include <QUuid>
#include <QVBoxLayout>
#include <QXmlStreamReader>

namespace siteImport {
using Values=QMap<QString,QString>;
struct Site {
  QString name,folder,host,user,protocol;
  int port=0;
  bool omitted=false;
};
inline QStringList supported() {return {"SFTP","SCP","FTP","WebDAV","S3","FTPES","FTPS","HTTPS"};}
inline bool safe(const QString &v) {
  static const QRegularExpression bad(QStringLiteral("[\\p{Cc}\\p{Cf}\\x{fffd}]"));
  return v.size()<=1024 && !v.contains(bad);
}
inline bool leaf(const QString &s) {
  return safe(s) && !s.trimmed().isEmpty() && s!="." && s!=".." && !s.contains('/') && !s.contains('\\');
}
inline bool append(QList<Site> &result,Site site,QString port) {
  if (site.name.isEmpty()) site.name=site.host;
  const auto protocol=site.protocol;
  site.port=port.isEmpty()?(protocol=="FTP" || protocol=="FTPES"?21:protocol=="FTPS"?990:
    protocol=="WebDAV"?80:protocol=="HTTPS" || protocol=="S3"?443:22):port.toInt();
  if (!leaf(site.name) || !leaf(site.host) || site.host.contains('@') || site.host.contains(' ') ||
      !safe(site.user) || !safe(site.protocol) || site.port<=0 || site.port>65535 || result.size()>=2000) return false;
  if (!site.folder.isEmpty()) {
    auto parts=site.folder.split('/');
    if (parts.size()>40) return false;
    for (const auto &part:parts) if (!leaf(part)) return false;
  }
  result.append(site);
  return true;
}

inline bool filezilla(QXmlStreamReader &xml,QList<Site> &out,QString folder,int depth=0) {
  if (depth>40) return false;
  while (!xml.atEnd()) {
    xml.readNext();
    if (xml.isEndElement()) return true;
    if (xml.isCharacters() && !xml.isWhitespace() && depth>0) {
      const auto name=xml.text().toString().trimmed();
      if (!leaf(name)) return false;
      folder+=folder.isEmpty()?name:"/"+name;
    }
    if (!xml.isStartElement()) continue;
    if (xml.name()==QStringLiteral("Folder")) {
      if (!filezilla(xml,out,folder,depth+1)) return false;
    } else if (xml.name()==QStringLiteral("Server")) {
      Values v;
      bool omitted=false;
      while (xml.readNextStartElement()) {
        const auto key=xml.name().toString();
        if (!QStringList{"Host","User","Name","Port","Protocol"}.contains(key)) {
          xml.skipCurrentElement();
          omitted=true;
          continue;
        }
        if (v.contains(key)) return false;
        v.insert(key,xml.readElementText().trimmed());
      }
      const Values types{{"0","FTP"},{"1","SFTP"},{"3","FTPS"},{"4","FTPES"},{"6","FTP"}};
      if (!append(out,{v["Name"],folder,v["Host"],v["User"],types.value(v["Protocol"]),0,omitted},v["Port"])) return false;
    } else xml.skipCurrentElement();
  }
  return false;
}

inline QList<Site> parse(const QByteArray &bytes) {
  QList<Site> out;
  if (bytes.size()>8*1024*1024 || bytes.contains('\0')) return {};
  const auto text=QString::fromUtf8(bytes).trimmed();
  if (text.contains(QChar::ReplacementCharacter)) return {};
  if (text.startsWith('<')) {
    // XML plist declarations are common. No custom entities or resource loading.
    if (text.contains("<!ENTITY",Qt::CaseInsensitive)) return {};
    QXmlStreamReader xml(text);
    if (!xml.readNextStartElement()) return {};
    if (xml.name()==QStringLiteral("FileZilla3")) {
      while (xml.readNextStartElement()) {
        if (xml.name()==QStringLiteral("Servers")) {
          if (!filezilla(xml,out,{})) return {};
        } else xml.skipCurrentElement();
      }
    } else if (xml.name()==QStringLiteral("plist")) {
      if (!xml.readNextStartElement() || xml.name()!=QStringLiteral("dict")) return {};
      Values v;
      bool omitted=false;
      while (xml.readNextStartElement()) {
        if (xml.name()!=QStringLiteral("key")) return {};
        const auto key=xml.readElementText();
        if (!xml.readNextStartElement()) return {};
        if (!QStringList{"Hostname","Username","Nickname","Port","Protocol","Folder"}.contains(key)) {
          omitted=true;
          xml.skipCurrentElement();
          continue;
        }
        if (v.contains(key) || (xml.name()!=QStringLiteral("string") && xml.name()!=QStringLiteral("integer"))) return {};
        v.insert(key,xml.readElementText().trimmed());
      }
      const Values types{{"sftp","SFTP"},{"ftp","FTP"},{"ftps","FTPES"},{"dav","WebDAV"},{"davs","HTTPS"},{"s3","S3"}};
      if (!append(out,{v["Nickname"],v["Folder"],v["Hostname"],v["Username"],types.value(v["Protocol"].toLower()),0,omitted},v["Port"])) return {};
      if (xml.readNextStartElement()) return {};
    } else return {};
    while (!xml.atEnd()) xml.readNext();
    return xml.hasError()?QList<Site>{}:out;
  }
  // Read INI as text, without QSettings type conversion or executable options.
  QString section;
  Values fields;
  bool omitted=false;
  auto finish=[&] {
    if (section.isEmpty()) return true;
    auto parts=section.split('/');
    const auto name=parts.takeLast();
    const Values types{{"0","SCP"},{"1","SFTP"},{"2","SFTP"},{"5","FTP"},{"6","WebDAV"},{"7","S3"}};
    auto type=types.value(fields.value("FSProtocol","1"));
    const auto tls=fields.value("Ftps","0");
    if (tls!="0") {
      if (type=="FTP") type=tls=="1"?"FTPS":"FTPES";
      else if (type=="WebDAV") type="HTTPS";
    }
    return append(out,{name,parts.join('/'),fields["HostName"],fields["UserName"],type,0,omitted},fields["PortNumber"]);
  };
  for (auto line:text.split('\n')) {
    line=line.trimmed();
    if (line.isEmpty() || line.startsWith(';') || line.startsWith('#')) continue;
    if (line.startsWith('[')) {
      if (!line.endsWith(']') || !finish()) return {};
      fields.clear();
      section.clear();
      omitted=false;
      const QString prefix="[Sessions\\";
      if (line.startsWith(prefix)) {
        section=QUrl::fromPercentEncoding(line.mid(prefix.size()).chopped(1).toUtf8());
        if (section=="Default Settings") section.clear();
      }
      continue;
    }
    const int equals=line.indexOf('=');
    if (equals<1) return {};
    if (section.isEmpty()) continue;
    const auto key=line.left(equals).trimmed();
    if (!QStringList{"HostName","UserName","PortNumber","FSProtocol","Ftps"}.contains(key)) {omitted=true;continue;}
    if (fields.contains(key)) return {};
    fields.insert(key,QUrl::fromPercentEncoding(line.mid(equals+1).trimmed().toUtf8()));
  }
  return finish()?out:QList<Site>{};
}

inline bool preview(QWidget *parent,const QList<Site> &entries) {
  if (entries.isEmpty()) return false;
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Import connections"));
  dlg.resize(870,480);
  auto *layout=new QVBoxLayout(&dlg);
  auto *hint=new QLabel(FscText::tr("Select connections to import. Edit names to resolve conflicts. Passwords, commands and trust decisions are excluded."));
  hint->setWordWrap(true);
  layout->addWidget(hint);
  auto *table=new QTableWidget(entries.size(),7);
  table->setHorizontalHeaderLabels({FscText::tr("Name"),FscText::tr("Folder"),FscText::tr("Host"),FscText::tr("User"),
                                    FscText::tr("Protocol"),FscText::tr("Port"),FscText::tr("Status")});
  table->horizontalHeader()->setStretchLastSection(true);
  layout->addWidget(table);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
  layout->addWidget(buttons);
  const auto existing=savedSiteNames();
  int r=0;
  for (const auto &site:entries) {
    const bool allowed=supported().contains(site.protocol);
    int c=0;
    for (const auto &column:{site.name,site.folder,site.host,site.user,site.protocol,QString::number(site.port),QString()}) {
      auto *item=new QTableWidgetItem(column);
      if (!c && allowed) item->setCheckState(Qt::Unchecked);
      else item->setFlags(Qt::ItemIsEnabled|Qt::ItemIsSelectable);
      table->setItem(r,c++,item);
    }
    ++r;
  }
  auto update=[&] {
    QSignalBlocker guard(table);
    int selected=0;
    bool valid=true;
    QSet<QString> used;
    for (const auto &name:existing) used.insert(name.toCaseFolded());
    for (int row=0;row<entries.size();++row) {
      const auto &site=entries[row];
      const auto *item=table->item(row,0);
      const auto name=item->text().trimmed();
      const bool allowed=supported().contains(site.protocol);
      const bool conflict=used.contains(name.toCaseFolded()) || !leaf(name);
      if (item->checkState()==Qt::Checked) {
        valid=valid && allowed && !conflict;
        used.insert(name.toCaseFolded());
        ++selected;
      }
      table->item(row,6)->setText(!allowed?FscText::tr("Unsupported protocol"):
        conflict?FscText::tr("Rename to import"):site.omitted?FscText::tr("Other fields skipped"):QString());
    }
    buttons->button(QDialogButtonBox::Ok)->setEnabled(valid && selected>0);
  };
  QObject::connect(table,&QTableWidget::itemChanged,&dlg,update);
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dlg,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dlg,&QDialog::reject);
  update();
  if (dlg.exec()!=QDialog::Accepted || savedSiteNames()!=existing) return false;
  QSettings s;
  auto paths=s.value("siteFolders").toStringList();
  for (int row=0;row<entries.size();++row) {
    const auto *item=table->item(row,0);
    if (item->checkState()!=Qt::Checked) continue;
    const auto &site=entries[row];
    const auto type=supported().indexOf(site.protocol);
    const auto key="sites/"+item->text().trimmed()+"/";
    s.setValue(key+"siteId",QUuid::createUuid().toString(QUuid::WithoutBraces));
    s.setValue(key+"host",site.host);
    s.setValue(key+"user",site.user);
    s.setValue(key+"protocol",type==7?3:type>=5?2:int(type));
    s.setValue(key+"tls",type>=4);
    s.setValue(key+"ftpExplicitTls",type!=6);
    s.setValue(key+"port",site.port);
    s.setValue(key+"folder",site.folder);
    QString path;
    for (const auto &part:site.folder.split('/',Qt::SkipEmptyParts)) {
      path+=path.isEmpty()?part:"/"+part;
      if (!paths.contains(path)) paths.append(path);
    }
  }
  s.setValue("siteFolders",paths);
  s.sync();
  return s.status()==QSettings::NoError;
}
}
