#pragma once
#include "trashproof.h"
#include "deletionreview.h"
#include <QSpinBox>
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
  QString policy() const { return key+"retention/"+endpoint+"/"; }
  QString proofKey(QString id) const { return policy()+"items/"+id; }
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
    settings.remove(proofKey(id));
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
    if (dir!=path() || settings.value(key+"server").toString()!=endpoint)
      settings.remove(key+"retention");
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
      const QStringList moved{source,dir,QDateTime::currentDateTimeUtc().toString(Qt::ISODateWithMs)};
      settings.setValue(store()+id,moved);
      if (retentionDays() && folder(dir)) {
        const auto proof=TrashProof::capture(session,dest,moved);
        if (!proof.digest.isEmpty())
          settings.setValue(proofKey(id),QStringList{QString::fromLatin1(proof.digest.toHex()),QString::number(proof.bytes)});
      }
      settings.sync();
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
    deletionReview::Targets targets;
    for (const auto &id:selection) targets.append(deletionReview::Target{QDir(path()).filePath(id),session});
    if (!deletionReview::approve(parent,targets,FscText::tr("Permanent deletion"))) return {};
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
  std::function<void(QString,QString,QString)> history;
  int retentionDays() const {
    QSettings db;
    const int days=db.value(policy()+"days").toInt();
    return days>=1 && days<=3650 && available() && enabled() &&
        db.value(key+"server").toString()==endpoint && db.value(policy()+"dir").toString()==path() ? days : 0;
  }
  struct Due {
    QString id,path;
    QStringList receipt;
    QByteArray digest;
    qint64 bytes=-1;
  };
  QList<Due> due(int days,QDateTime now) const {
    QList<Due> result;
    if (days<=0 || !available() || !enabled()) return result;
    QSettings db;
    for (const auto &id:ids()) {
      const auto row=db.value(store()+id).toStringList();
      if (row.size()!=3 || row[1]!=path() || !valid(row[0]) || !valid(row[1]) ||
          inside(row[0],row[1]) || inside(row[1],row[0]) || QUuid(id).isNull() ||
          QUuid(id).toString(QUuid::WithoutBraces)!=id) continue;
      const auto moved=QDateTime::fromString(row[2],Qt::ISODateWithMs);
      if (!moved.isValid() || moved.addSecs(qint64(days)*86400)>now) continue;
      const auto saved=db.value(proofKey(id)).toStringList();
      const auto digest=QByteArray::fromHex(saved.value(0).toLatin1());
      bool known=false;
      auto size=saved.value(1).toLongLong(&known);
      result.append({id,QDir(row[1]).filePath(id),row,digest,known?size:-1});
    }
    return result;
  }
  int cleanDue(QDateTime now,QWidget *parent=nullptr,std::function<bool()> cancel={}) {
    const auto days=retentionDays();
    const auto group=QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSettings db;
    int count=0;
    const auto candidates=due(days,now);
    deletionReview::Targets targets;
    for (const auto &item:candidates)
      if (item.bytes>=0 && item.digest.size()==32) targets.append(deletionReview::Target{item.path,session});
    if (!(parent ? deletionReview::approve(parent,targets,FscText::tr("Permanent deletion"))
                 : deletionReview::unattended(targets))) {
      if (history) for (const auto &item:candidates) history(group,item.path,deletionReview::reason());
      return 0;
    }
    for (const auto &item:candidates) {
      if ((cancel && cancel()) || retentionDays()!=days) break;
      const auto dir=item.receipt[1];
      auto status=FscText::tr("Skipped");
      if (item.digest.size()==32 && item.bytes>=0 && folder(dir)) {
        const auto proof=TrashProof::capture(session,item.path,item.receipt);
        if (proof.digest==item.digest && proof.bytes==item.bytes && !proof.entries.isEmpty() &&
            db.value(store()+item.id).toStringList()==item.receipt) {
          bool ok=true;
          for (const auto &entry:proof.entries) {
            if ((cancel && cancel()) || retentionDays()!=days || !folder(QFileInfo(entry.path).path()) ||
                !engine::removeSftpEntry(session,entry.path.toStdString(),entry.folder)) {
              ok=false;
              break;
            }
          }
          if (ok) {
            db.remove(store()+item.id);
            db.remove(proofKey(item.id));
            db.sync();
            ++count;
          }
          status=ok && db.status()==QSettings::NoError ? FscText::tr("Success") : FscText::tr("Failed");
        }
      }
      if (history) history(group,item.path,status);
    }
    return count;
  }
  bool setRetention(QWidget *parent,int days) {
    QSettings db;
    if (!available() || days<0 || days>3650) return false;
    if (!days) {
      db.remove(policy()+"days");
    } else {
      const auto dir=path();
      if (!valid(dir) || db.value(key+"server").toString()!=endpoint) return false;
      if (QMessageBox::warning(parent,FscText::tr("Permanent deletion"),
          FscText::tr("Automatically delete verified items permanently after %1 full days in %2? Verification reads up to 16 MiB per item over SFTP.").arg(days).arg(dir),
          QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes ||
          !available() || dir!=path() || !folder(dir)) return false;
      db.setValue(policy()+"dir",dir);
      db.setValue(policy()+"days",days);
    }
    db.sync();
    return db.status()==QSettings::NoError;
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
    auto *retention=new QHBoxLayout;
    auto *days=new QSpinBox;
    days->setRange(1,3650);
    days->setValue(retentionDays()?retentionDays():30);
    days->setAccessibleName(FscText::tr("Retention in days"));
    auto *apply=new QPushButton(FscText::tr("Enable automatic cleanup…"));
    auto *off=new QPushButton(FscText::tr("Disable cleanup"));
    auto *run=new QPushButton(FscText::tr("Clean up now"));
    retention->addWidget(new QLabel(days->accessibleName()));
    retention->addWidget(days);
    for (auto button:{apply,off,run}) { button->setAutoDefault(false); retention->addWidget(button); }
    layout->addLayout(retention);
    auto *preview=new QListWidget;
    layout->addWidget(preview);
    auto update=[&] {
      preview->clear();
      const int active=retentionDays();
      run->setEnabled(active && active==days->value());
      off->setEnabled(active);
      apply->setEnabled(enabled() && active!=days->value());
      preview->addItem(path()+" · "+(active?FscText::tr("Automatic cleanup after %1 days").arg(active):FscText::tr("Off")));
      const auto items=due(days->value(),QDateTime::currentDateTimeUtc());
      preview->addItem(FscText::tr("Due after %1 days: %2").arg(days->value()).arg(items.size()));
      for (const auto &item:items)
        preview->addItem(item.receipt.first()+" · "+(item.bytes>=0?QString::number(item.bytes)+" B":FscText::tr("Unverified")));
    };
    update();
    QObject::connect(days,&QSpinBox::valueChanged,&dialog,update);
    QObject::connect(save,&QPushButton::clicked,&dialog,update);
    QObject::connect(apply,&QPushButton::clicked,&dialog,[&]{setRetention(&dialog,days->value());update();});
    QObject::connect(off,&QPushButton::clicked,&dialog,[&]{setRetention(&dialog,0);update();});
    QObject::connect(run,&QPushButton::clicked,&dialog,[&]{
      if (retentionDays()!=days->value()) return;
      status->setText(FscText::tr("Removed: %1").arg(cleanDue(QDateTime::currentDateTimeUtc(),&dialog)));
      refresh();
      update();
    });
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
        update();
      });
    };
    action(FscText::tr("Restore"),false,false);
    action(FscText::tr("Restore to…"),false,true);
    action(FscText::tr("Delete permanently…"),true,false);
    action(FscText::tr("Empty tracked trash…"),true,true);
    dialog.exec();
  }
};
