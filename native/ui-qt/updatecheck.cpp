//---------------------------------------------------------------------------
// updatecheck.cpp — see updatecheck.h.
//---------------------------------------------------------------------------
#include "translations.h"
#include "updatecheck.h"
#include "updatepackage.h"
#include "portable.h"
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QListWidget>
#include <algorithm>
#include <QSslConfiguration>
#include <memory>
#include "uicommon.h"

#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

namespace {

const char * const kLatestUrl   = "https://api.github.com/repos/anli-xsigns/FreeSCP/releases?per_page=100";
const char * const kReleasesUrl = "https://github.com/anli-xsigns/FreeSCP/releases";
QJsonArray catalog;
const qint64 kDaySecs = 24 * 60 * 60;
const qint64 kMaxReply = 4 * 1024 * 1024;
const int kTimeoutMs = 10000;

QString fixture() {
  if (!uiScripted()) return {};
  const QUrl url(qEnvironmentVariable("WINSCP_UPDATE_URL"));
  if ((url.isLocalFile() && url.host().isEmpty()) ||
      (url.host()=="127.0.0.1" && (url.scheme()=="https" || url.scheme()=="http")))
    return url.toString();
  return {};
}
bool urlOverridden() {return !fixture().isEmpty();}
QString latestUrl() {return urlOverridden()?fixture():QString(kLatestUrl);}

std::function<void()> quitHandler;
struct Download : QObject {
  updatePackage::Asset asset;
  QTemporaryDir work;
  QFile file;
  QNetworkAccessManager network;
  bool automatic=false,ready=false;
  QPointer<QWidget> parent;
  void report(QString message) {
    if (!automatic && parent) appMessage(parent,FscText::tr("Update available"),message);
    else QSettings().setValue("updates/result",message);
  }
  void fetch(QUrl url,bool redirect=false) {
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,QNetworkRequest::ManualRedirectPolicy);
    request.setTransferTimeout(15000);
    auto *reply=network.get(request);
    reply->setReadBufferSize(256*1024);
    QTimer::singleShot(180000,reply,[reply]{if (reply->isRunning()) reply->abort();});
    connect(reply,&QNetworkReply::readyRead,this,[this,reply]{
      if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt()!=200) {reply->readAll();return;}
      const auto chunk=reply->readAll();
      if (!file.isOpen() || file.size()+chunk.size()>asset.size || file.write(chunk)!=chunk.size()) {
        file.close();
        reply->abort();
      }
    });
    connect(reply,&QNetworkReply::finished,this,[this,reply,redirect]{
      reply->deleteLater();
      const auto dest=reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
      const int status=reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
      if (!redirect && status==302 && dest.scheme()=="https" && dest.port(443)==443 &&
          dest.host()=="release-assets.githubusercontent.com" && dest.userInfo().isEmpty()) {
        fetch(dest,true);
        return;
      }
      const bool good=status==200 && reply->error()==QNetworkReply::NoError && file.isOpen() && file.flush();
      file.close();
      ready=good && updatePackage::verify(asset,file.fileName(),QByteArray::fromHex(FSC_UPDATE_KEY));
      if (!ready) {
        report(FscText::tr("Download incomplete or signature invalid. The installation is unchanged."));
        return;
      }
      if (!automatic && parent && quitHandler &&
          QMessageBox::question(parent,FscText::tr("Update available"),
            FscText::tr("Verified. Quit normally to install the update.")+"\n"+FscText::tr("Quit now?"),
            QMessageBox::Yes|QMessageBox::No,QMessageBox::No)==QMessageBox::Yes)
        QTimer::singleShot(0,parent,quitHandler);
    });
  }
};
std::unique_ptr<Download> pending;
void download(QWidget *parent,updatePackage::Asset asset,bool automatic) {
  if (pending && pending->file.isOpen()) return;
  pending=std::make_unique<Download>();
  auto &d=*pending;
  d.asset=asset;
  d.automatic=automatic;
  d.parent=parent;
  d.file.setFileName(d.work.filePath("package"));
  if (!d.work.isValid() || !d.file.open(QIODevice::WriteOnly|QIODevice::NewOnly)) {
    d.report(FscText::tr("Cannot save the update."));return;
  }
  d.fetch(asset.url);
}

QWidget * dialogParent(QWidget * fallback)
{
  QWidget * m = QApplication::activeModalWidget();   // e.g. the Login dialog at startup
  return m ? m : fallback;
}

void showAvailable(QWidget * parent, const QString & latest,const updatePackage::Asset &asset)
{
  QDialog d(dialogParent(parent)); d.setWindowTitle(FscText::tr("Update available"));
  auto * lay = new QVBoxLayout(&d); lay->setContentsMargins(24, 20, 24, 16); lay->setSpacing(14);
  auto * row = new QHBoxLayout; row->setSpacing(18);
  auto * icon = new QLabel;
  icon->setPixmap(QPixmap(":/winscp.png").scaled(64, 64, Qt::KeepAspectRatio, Qt::SmoothTransformation));
  icon->setAlignment(Qt::AlignTop);
  row->addWidget(icon);
  const bool install=updates::supported() && !asset.url.isEmpty() && !uiScripted();
  auto *body=new QLabel(FscText::tr("FreeSCP %1 is available. Installed version: %2.").arg(latest,FREESCP_VERSION)+"\n"+
    (install?FscText::tr("Download now and install at the next safe exit?"):
     !updates::supported()?FscText::tr("Use your package manager or the fork release page. This installation cannot update itself."):
     FscText::tr("No signed package matches this system.")));
  body->setTextFormat(Qt::PlainText); body->setWordWrap(true); body->setMinimumWidth(380);
  row->addWidget(body, 1);
  lay->addLayout(row);
  auto *history=new QPushButton(FscText::tr("Review changes"));
  lay->addWidget(history);
  QObject::connect(history,&QPushButton::clicked,&d,[&]{updates::history(&d,true);});
  auto * bb = new QDialogButtonBox;
  auto * closeBtn = bb->addButton(FscText::tr("Close"), QDialogButtonBox::RejectRole);
  auto * update = bb->addButton(FscText::tr("Update\xE2\x80\xA6"), QDialogButtonBox::AcceptRole);
  update->setDefault(true); (void)closeBtn;
  lay->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, &QDialog::accept);
  QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  if (execDialog(d, "update") != QDialog::Accepted) return;
  if (install) { if (releases::eligible(asset.row,releases::channel())) download(parent,asset,false);return; }
  if (uiScripted()) { fprintf(stderr, "[update] open %s\n", kReleasesUrl); return; }   // no browser in test runs
  QDesktopServices::openUrl(QUrl(QString::fromLatin1(kReleasesUrl)));
}

QPointer<QNetworkReply> g_reply;      // the request in flight, if any

}

namespace updates {

void history(QWidget *parent,bool upcoming) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Version history"));
  dialog.resize(690,510);
  QVBoxLayout layout(&dialog);
  QListWidget list;
  QPlainTextEdit notes;
  notes.setReadOnly(true);
  QPushButton link(FscText::tr("Open release on GitHub"));
  layout.addWidget(&list);
  layout.addWidget(&notes,2);
  layout.addWidget(&link);
  const auto installed=releases::installed();
  const int allowed=releases::channel();
  QList<releases::Entry> entries{installed};
  for (const auto &value:catalog) {
    auto row=releases::parse(value.toObject());
    if (row.valid() && row.tier<=allowed &&
        (row.newerThan(installed) || (!upcoming && installed.newerThan(row)))) entries<<row;
  }
  std::stable_sort(entries.begin(),entries.end(),[](const auto &a,const auto &b){return a.newerThan(b);});
  int selected=0;
  for (const auto &row:entries) {
    const bool local=row.source.isEmpty();
    const auto date=local?QStringLiteral(FSC_BUILD_DATE):
        QDateTime::fromString(row.source["published_at"].toString(),Qt::ISODate).date().toString(Qt::ISODate);
    const auto prefix=local?FscText::tr("Installed"):row.newerThan(installed)?FscText::tr("Newer version"):QString();
    if (local && !upcoming) selected=list.count();
    list.addItem(QStringList{prefix,row.label(),date.isEmpty()?FscText::tr("Unknown"):date,
      releases::channels.at(row.tier)}.join("   "));
  }
  QObject::connect(&list,&QListWidget::currentRowChanged,&dialog,[&](int i){
    if (i<0) return;
    const auto row=entries.at(i);
    const auto text=row.source.isEmpty()?
      FscText::tr("This build includes portable profiles, automation notifications and signed fork updates."):
      row.source["body"].toString().trimmed();
    notes.setPlainText(text.isEmpty()?FscText::tr("No release notes available."):text);
    link.setEnabled(!row.source.isEmpty());
  });
  QObject::connect(&link,&QPushButton::clicked,&dialog,[&]{
    const auto row=entries.value(list.currentRow());
    if (!row.source.isEmpty() && !uiScripted())
      QDesktopServices::openUrl(QUrl(updatePackage::origin+"/tag/"+row.source["tag_name"].toString()));
  });
  list.setCurrentRow(selected);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  layout.addWidget(&buttons);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  dialog.exec();
}

#ifdef FREESCP_SYNC_TEST
void fixtureCatalog(QJsonArray entries) { catalog=entries; }
#endif

void setQuitHandler(std::function<void()> quit) {quitHandler=std::move(quit);}
bool supported() {
  return eligibleInstall(portable::active(),FSC_UPDATE_APPROVED && sizeof(FSC_UPDATE_KEY)==65,!updatePackage::target().isEmpty());
}
bool automatic() {return supported() && QSettings().value("updates/install",false).toBool();}
void setAutomatic(bool on) {if (supported()) QSettings().setValue("updates/install",on);}
void applyOnExit() {
  auto d=std::move(pending);
  if (d && !releases::eligible(d->asset.row,releases::channel())) return;
  if (!d || !d->ready || !supported() || !permitted(d->automatic,enabled(),automatic())) return;
  if (!updatePackage::probe(updatePackage::target(),FREESCP_VERSION) ||
      !updatePackage::install(updatePackage::target(),d->asset,d->file.fileName(),QByteArray::fromHex(FSC_UPDATE_KEY)))
    QSettings().setValue("updates/result",FscText::tr("Installation failed. Check the previous copy and permissions."));
  else QSettings().remove("updates/result");
}

bool enabled() { return QSettings().value("updates/check", true).toBool(); }
void setEnabled(bool on) { QSettings().setValue("updates/check", on); }

void check(QWidget * parent, bool manual)
{
  if (g_reply || (uiScripted() && !urlOverridden())) return;
  QSettings settings;
  if (manual && settings.contains("updates/result")) {
    appMessage(parent,FscText::tr("Check for Updates"),settings.value("updates/result").toString());
    settings.remove("updates/result");
  }
  if (!manual)
  {
    if (!enabled()) return;
    if (uiScripted() && !urlOverridden()) return;       // headless/test runs never touch the network
    const qint64 last = QSettings().value("updates/lastCheck", 0).toLongLong();
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (!urlOverridden() && last > 0 && now >= last && now - last < kDaySecs) return;
  }

  const QUrl url(latestUrl());
  if (!url.isValid() || url.scheme().isEmpty()) return;
  static QPointer<QNetworkAccessManager> nam;
  if (!nam)
  {
    nam = new QNetworkAccessManager(qApp);
    // quitting with the request still open: drop it quietly, before anything is torn down
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [] {
      if (pending && !pending->ready) pending.reset();
      if (g_reply) { QNetworkReply * r = g_reply; g_reply = nullptr; r->disconnect(); r->abort(); r->deleteLater(); }
    });
  }
  QNetworkRequest rq{ url };
  rq.setRawHeader("Accept", "application/vnd.github+json");
  rq.setRawHeader("User-Agent", "FreeSCP");             // required by the API; deliberately no version
  rq.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
  if (urlOverridden() && url.scheme()=="https") {
    auto tls=rq.sslConfiguration();
    tls.setCaCertificates(QSslCertificate::fromPath(qEnvironmentVariable("FREESCP_TEST_CA")));
    rq.setSslConfiguration(tls);
  }
  rq.setTransferTimeout(kTimeoutMs);
  QNetworkReply * reply = nam->get(rq);
  if (!reply) return;
  g_reply = reply;
  // Hard limits on top of the transfer timeout (which only watches for inactivity): a total time,
  // and a size. Both end the request; `finished` then runs with an error.
  QTimer::singleShot(kTimeoutMs + 2000, reply, [reply] { if (reply->isRunning()) reply->abort(); });
  QObject::connect(reply, &QNetworkReply::downloadProgress, reply, [reply](qint64 got, qint64 total) {
    if (got > kMaxReply || total > kMaxReply) reply->abort();
  });
  QObject::connect(reply, &QNetworkReply::sslErrors, reply, [reply] { reply->abort(); });   // never accept a bad certificate
  QPointer<QWidget> guard(parent);
  QObject::connect(reply, &QNetworkReply::finished, qApp, [reply, guard, manual] {
    if (g_reply == reply) g_reply = nullptr;
    reply->deleteLater();
    releases::Entry row;
    if (reply->error()==QNetworkReply::NoError && reply->attribute(QNetworkRequest::RedirectionTargetAttribute).isNull()) {
      const auto data=reply->read(kMaxReply+1);
      if (data.size()<=kMaxReply) {
        const auto doc=QJsonDocument::fromJson(data);
        const auto list=doc.isArray()?doc.array():QJsonArray{doc.object()};
        row=releases::latest(list,releases::channel());
        if (row.valid()) catalog=list;
      }
    }
    const auto latest=row.label();
    const auto asset=updatePackage::select(row.source);
    const bool known=row.valid();
    const bool newer=releases::eligible(row,releases::channel());
    if (uiScripted())   // test runs assert on this line; a normal run prints nothing
      fprintf(stderr, "[update] latest=%s current=%s newer=%d%s\n", known ? latest.toUtf8().constData() : "?",
              FREESCP_VERSION, newer ? 1 : 0, known ? "" : " (check failed)");
    if (known) QSettings().setValue("updates/lastCheck", QDateTime::currentSecsSinceEpoch());
    if (!guard) return;
    if (newer && !manual && automatic() && !asset.url.isEmpty() && !uiScripted()) download(guard,asset,true);
    else if (newer) showAvailable(guard,latest,asset);
    else if (manual)
      appMessage(dialogParent(guard), FscText::tr("Check for Updates"),
                 known ? QString("You have the latest version of FreeSCP (%1).").arg(QStringLiteral(FREESCP_VERSION))
                       : QString("Could not check for a new version right now.\n\nYou can see every release at github.com/anli-xsigns/FreeSCP/releases."));
  });
}

}
