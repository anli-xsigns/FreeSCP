#pragma once
#include "workspace.h"
#include "deployment.h"
#include "scheduledjob.h"
#include "transfermetadata.h"
#include <QtWidgets>

namespace offline {
inline QByteArray digest(QString path) {
  QFileInfo info(path);
  QFile f(path);
  if (!info.isFile() || info.isSymLink() || !f.open(QFile::ReadOnly)) return {};
  QCryptographicHash hash(QCryptographicHash::Sha256);
  if (!hash.addData(&f) || f.error()!=QFile::NoError) return {};
  return hash.result().toHex();
}
inline bool valid(QString path) {
  return path.startsWith('/') && path==QDir::cleanPath(path) && !path.contains(QChar::Null) &&
      !path.contains('\n') && !path.contains('\r') && !path.contains('\\');
}
inline bool profile(const transfer::Job &job) {
  auto name=workspace::profileName(job.site);
  engine::ConnectOptions o;
  return !name.isEmpty() && siteMetadata(name,o) && deployment::fingerprint(o)==job.endpoint
      && QString::fromStdString(o.siteId)==job.site;
}
inline bool prepare(transfer::Job &job,deployment::Site site,bool upload,QString local,QString remote,
                    qint64 earliest,bool automatic) {
  if (site.id.isEmpty() || !valid(local) || !valid(remote) || earliest<=0) return false;
  auto name=QFileInfo(upload?local:remote).fileName();
  if (!transfer::validTargetName(name)) return false;
  job.deferred=true;job.restored=true;
  job.earliest=earliest;
  job.site=site.id;job.endpoint=site.endpoint;
  job.upload=upload;job.download=!upload;
  job.operation=upload?"Upload":"Download";
  job.source=upload?local:remote;
  job.destination=QDir(upload?remote:local).filePath(name);
  job.settings.mode=0;job.settings.resume=2;
  job.settings.fileNameCase=0;
  job.confirm=true;
  if (!profile(job)) return false;
  if (upload) {
    QFileInfo file(local);
    job.size=file.size();
    job.modified=file.lastModified().toMSecsSinceEpoch();
    job.sourceHash=digest(local);
    if (job.sourceHash.size()!=64) return false;
  } else if (!QFileInfo(local).isDir()) return false;
  job.pause->individual=!automatic;
  job.pause->set(!automatic);
  return !automatic || transfer::timed::arm(job,earliest,false);
}
inline bool review(QWidget *parent,transfer::Job &job) {
  if (!profile(job)) return false;
  engine::DirEntry remote{};
  std::string error;
  auto source=transfer::inspectPath(job.source,job.download,error,nullptr,&remote);
  if (!error.empty() || !source.exists || source.folder || source.link || source.size<0) return false;
  auto hash=job.upload?digest(job.source):QByteArray();
  if (job.upload && hash.isEmpty()) return false;
  qint64 modified=job.upload?QFileInfo(job.source).lastModified().toMSecsSinceEpoch():remote.mtimeSecs;
  if (job.download || hash!=job.sourceHash || source.size!=job.size || modified!=job.modified) {
    QMessageBox box(QMessageBox::Question,FscText::tr("Review offline transfer"),
        FscText::tr("Use the current source (%1 bytes)?").arg(source.size)+"\n"+
        workspace::profileName(job.site)+"\n"+job.source+" → "+job.destination,
        QMessageBox::Yes|QMessageBox::No,parent);
    box.setObjectName("offlineReview");box.setDefaultButton(QMessageBox::No);
    box.setTextFormat(Qt::PlainText);
    if (box.exec()!=QMessageBox::Yes || (job.upload && digest(job.source)!=hash)) return false;
    job.size=source.size;job.modified=modified;job.sourceHash=hash;
  }
  return true;
}
struct Dialog:QDialog {
  QComboBox *direction=new QComboBox,*profiles=new QComboBox;
  QLineEdit *local=new QLineEdit,*remote=new QLineEdit;
  QLabel *preview=new QLabel;
  QCheckBox *automatic=new QCheckBox(FscText::tr("Start automatically after checks"));
  QDateTimeEdit *time=new QDateTimeEdit(QDateTime::currentDateTime());
  QList<deployment::Site> sites=deployment::sites();
  transfer::Job job;
  explicit Dialog(QWidget *parent):QDialog(parent) {
    setWindowTitle(FscText::tr("Queue offline transfer"));
    auto *form=new QFormLayout(this);
    direction->addItems({FscText::tr("Upload"),FscText::tr("Download")});
    form->addRow(FscText::tr("Direction"),direction);
    for (auto s:sites) profiles->addItem(s.name+" · "+s.address);
    profiles->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    profiles->setMinimumContentsLength(16);
    form->addRow(FscText::tr("Profile"),profiles);
    auto *line=new QHBoxLayout;
    line->addWidget(local);
    auto *browse=new QPushButton(FscText::tr("Browse…"));line->addWidget(browse);
    connect(browse,&QPushButton::clicked,this,[this]{
      auto path=direction->currentIndex()?QFileDialog::getExistingDirectory(this):QFileDialog::getOpenFileName(this);
      if (!path.isEmpty()) local->setText(path);
    });
    form->addRow(FscText::tr("Local"),line);
    form->addRow(FscText::tr("Remote"),remote);
    time->setDisplayFormat("yyyy-MM-dd HH:mm");
    time->setCalendarPopup(true);
    form->addRow(FscText::tr("Earliest start"),time);
    form->addRow(automatic);
    preview->setWordWrap(true);preview->setTextFormat(Qt::PlainText);
    preview->setMinimumHeight(90);
    preview->setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Preferred);
    form->addRow(preview);
    auto update=[this]{
      bool up=direction->currentIndex()==0;
      auto file=FscText::tr("File"),folder=FscText::tr("Folder");
      local->setPlaceholderText(up?file:folder);remote->setPlaceholderText(up?folder:file);
      auto src=up?local->text():remote->text();
      auto dir=up?remote->text():local->text();
      preview->setText(direction->currentText()+" · "+profiles->currentText()+"\n"+src+"\n→ "+
        QDir(dir).filePath(QFileInfo(src).fileName())+"\n"+
        FscText::tr("Server, content and permissions are not checked yet. Connect the saved profile before starting."));
    };
    connect(direction,&QComboBox::currentIndexChanged,this,update);
    connect(profiles,&QComboBox::currentIndexChanged,this,update);
    for (auto *field:{local,remote}) connect(field,&QLineEdit::textChanged,this,update);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    form->addRow(buttons);
    connect(buttons,&QDialogButtonBox::rejected,this,&QDialog::reject);
    connect(buttons,&QDialogButtonBox::accepted,this,[this]{
      auto when=transfer::timed::instant(time->date(),time->time(),QTimeZone::systemTimeZone());
      transfer::Job candidate;
      if (!prepare(candidate,sites.value(profiles->currentIndex()),direction->currentIndex()==0,
                   local->text(),remote->text(),when,automatic->isChecked())) {
        preview->setText(FscText::tr("Check the saved profile, absolute paths and local time."));return;
      }
      job=candidate;accept();
    });
    update();resize(570,355);
  }
};
}
