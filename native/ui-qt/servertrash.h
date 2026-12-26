#pragma once
#include "transfermetadata.h"
#include "translations.h"
#include <QCheckBox>
#include <QDialogButtonBox>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QDir>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QUuid>
#include <QVBoxLayout>

class ServerTrash {
  QString key, endpoint;
  int session;
  QString store() const { return key + "receipts/" + endpoint + "/"; }
  static bool valid(const QString &path) {
    return path.startsWith('/') && path != "/" && QDir::cleanPath(path) == path &&
           !path.contains('\n') && !path.contains('\r') && !path.contains(QChar::Null);
  }
  static bool inside(QString path, QString root) {
    return (path.normalized(QString::NormalizationForm_C) + "/").startsWith(
        root.normalized(QString::NormalizationForm_C) + "/",Qt::CaseInsensitive);
  }
  static QString unavailable() { return FscText::tr("Invalid or inaccessible path, symbolic link or unsupported connection."); }
  bool folder(QString path) const {
    if (!available() || (!valid(path) && path != "/")) return false;
    std::string error;
    while (path != "/") {
      const auto meta = transfer::inspectPath(path,true,error);
      if (!error.empty() || !meta.folder || meta.link) return false;
      path = QFileInfo(path).path();
    }
    return true;
  }
  QString change(const QString &id, QString target, bool purge) {
    QSettings settings;
    const auto data = settings.value(store()+id).toStringList();
    if (data.size()!=3 || QUuid(id).isNull() || !valid(data[0]) || !valid(data[1]) || !folder(data[1]))
      return unavailable();
    if (QUuid(id).toString(QUuid::WithoutBraces) != id) return unavailable();
    const auto source = QDir(data[1]).filePath(id);
    std::string error;
    const auto meta = transfer::inspectPath(source,true,error);
    if (!error.empty() || !meta.exists || meta.link) return unavailable();
    if (purge) {
      if (!engine::remoteDelete(source.toStdString(),&error,true)) return unavailable()+" "+QString::fromStdString(error);
    } else {
      if (target.isEmpty()) target = data[0];
      if (!valid(target) || inside(target,data[1]) || (enabled() && inside(target,path())) ||
          !folder(QFileInfo(target).path())) return unavailable();
      if (transfer::inspectPath(target,true,error).exists)
        return FscText::tr("Target exists. Choose another destination.");
      if (!error.empty() || !engine::moveWithoutReplacement(source.toStdString(),target.toStdString(),error))
        return unavailable()+" "+QString::fromStdString(error);
    }
    settings.remove(store()+id);
    settings.sync();
    return settings.status()==QSettings::NoError ? QString() : FscText::tr("Operation completed but could not update local history.");
  }
public:
  ServerTrash(QString profile, QString server) :
      key(profile.isEmpty() ? QString() : "serverTrash/"+QString::fromLatin1(profile.toUtf8().toHex())+"/"),
      endpoint(server), session(engine::activeSessionId()) {}
  bool available() const {
    return !key.isEmpty() && !endpoint.isEmpty() && session == engine::activeSessionId() &&
           engine::exclusiveRenameSupported();
  }
  QString path() const { return key.isEmpty() ? QString() : QSettings().value(key+"path").toString(); }
  bool enabled() const { return !path().isEmpty(); }
  bool configure(QString dir) {
    if (!available() || (!dir.isEmpty() && (!valid(dir) || !folder(dir)))) return false;
    QSettings settings;
    settings.setValue(key+"server",endpoint);
    settings.setValue(key+"path",dir);
    settings.sync();
    return settings.status()==QSettings::NoError;
  }
  QStringList ids() const {
    QSettings settings;
    settings.beginGroup(store());
    return settings.childKeys();
  }
  bool protectedPath(const QString &source) const {
    if (key.isEmpty()) return false;
    QSettings settings;
    for (const auto &id : ids()) {
      const auto root = settings.value(store()+id).toStringList().value(1);
      if (valid(root) && (inside(source,root) || inside(root,source))) return true;
    }
    return false;
  }
  bool matches(QString id,QString original,QString current) const {
    const auto data=QSettings().value(store()+id).toStringList();
    return data.size()==3 && data[0]==original && QDir(data[1]).filePath(id)==current;
  }
  QString put(const QString &source,QString *receipt=nullptr) {
    const auto dir = path();
    QSettings settings;
    if (settings.value(key+"server").toString()!=endpoint || !valid(source) || !valid(dir) ||
        inside(source,dir) || inside(dir,source) || protectedPath(source) || !folder(dir) || !folder(QFileInfo(source).path()))
      return unavailable();
    std::string error;
    const auto meta = transfer::inspectPath(source,true,error);
    if (!error.empty() || !meta.exists || meta.link) return unavailable();
    const auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const auto dest = QDir(dir).filePath(id);
    // Write the receipt first so an interrupted session cannot lose the original name.
    settings.setValue(store()+id,QStringList{source,dir,QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)});
    settings.sync();
    if (settings.status()!=QSettings::NoError) return FscText::tr("Could not save local trash history.");
    if (engine::moveWithoutReplacement(source.toStdString(),dest.toStdString(),error)) {
      if (receipt) *receipt=id;
      return {};
    }
    std::string check;
    if (!transfer::inspectPath(dest,true,check).exists && check.empty()) settings.remove(store()+id);
    return unavailable()+" "+QString::fromStdString(error);
  }
  std::function<void(QString,QString,QString,bool)> record;
  QString restore(QString id, QString target = {}) {
    auto row=QSettings().value(store()+id).toStringList();
    const auto result=change(id,target,false);
    if (record) record(QUuid::createUuid().toString(),QDir(row.value(1)).filePath(id),
                       target.isEmpty()?row.value(0):target,result.isEmpty());
    return result;
  }
  QString purge(QWidget *parent, const QStringList &selection) {
    if (selection.isEmpty() || QMessageBox::warning(parent,FscText::tr("Permanent deletion"),
        FscText::tr("Permanently delete %n tracked trash item(s) including folder contents?",nullptr,int(selection.size())),
        QMessageBox::Yes | QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return {};
    QStringList errors;
    auto bundle=QUuid::createUuid().toString(QUuid::WithoutBraces);
    for (const auto &id : selection) {
      auto row=QSettings().value(store()+id).toStringList();
      auto message = change(id,{},true);
      if (record) record(bundle,QDir(row.value(1)).filePath(id),{},message.isEmpty());
      if (!message.isEmpty()) errors << id + " — " + message;
    }
    return errors.join("\n");
  }
  void manage(QWidget *parent) {
    QDialog dialog(parent);
    dialog.setWindowTitle(FscText::tr("Server trash"));
    auto layout = new QVBoxLayout(&dialog);
    auto use = new QCheckBox(FscText::tr("Move deleted items to server trash for this profile"),&dialog);
    use->setChecked(enabled());
    layout->addWidget(use);
    auto edit = new QLineEdit(path());
    edit->setPlaceholderText(FscText::tr("Existing absolute SFTP folder"));
    layout->addWidget(edit);
    auto save = new QPushButton(FscText::tr("Check and save"));
    layout->addWidget(save);
    auto status = new QLabel;
    status->setTextFormat(Qt::PlainText);
    status->setWordWrap(true);
    layout->addWidget(status);
    QObject::connect(save,&QPushButton::clicked,&dialog,[&] {
      const auto dir = use->isChecked() ? edit->text().trimmed() : QString();
      status->setText((!use->isChecked() || !dir.isEmpty()) && configure(dir) ? FscText::tr("Saved") : unavailable());
    });
    layout->addWidget(new QLabel(FscText::tr("Trash history on this computer for this profile and server")));
    auto list = new QListWidget;
    layout->addWidget(list);
    auto refresh = [&] {
      list->clear();
      for (const auto &id : ids()) {
        const auto data = QSettings().value(store()+id).toStringList();
        if (data.size()!=3) continue;
        auto item = new QListWidgetItem(data[2]+"  "+data[0]+"  ["+id.left(8)+"]",list);
        item->setData(Qt::UserRole,id);
        item->setToolTip(QDir(data[1]).filePath(id));
      }
    };
    refresh();
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Close);
    layout->addWidget(buttons);
    QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
    auto action = [&](QString label, bool remove, bool alternate) {
      auto button = buttons->addButton(label,QDialogButtonBox::ActionRole);
      button->setAutoDefault(false);
      QObject::connect(button,&QPushButton::clicked,&dialog,[&,remove,alternate] {
        auto item = list->currentItem();
        if (!item && !(remove && alternate)) return;
        if (remove) status->setText(purge(&dialog,alternate ? ids() : QStringList{item->data(Qt::UserRole).toString()}));
        else {
          auto id = item->data(Qt::UserRole).toString();
          QString target;
          if (alternate) {
            bool ok = false;
            target = QInputDialog::getText(&dialog,FscText::tr("Restore to"),FscText::tr("Absolute destination including name"),
                QLineEdit::Normal,QSettings().value(store()+id).toStringList().value(0),&ok);
            if (!ok || target.isEmpty()) return;
          }
          status->setText(restore(id,target));
        }
        refresh();
      });
    };
    action(FscText::tr("Restore"),false,false);
    action(FscText::tr("Restore to…"),false,true);
    action(FscText::tr("Delete permanently…"),true,false);
    action(FscText::tr("Empty tracked trash…"),true,true);
    dialog.exec();
  }
};
