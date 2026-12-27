#pragma once
#include "editor.h"
#include "keychain.h"
#include "portable.h"
#include "translations.h"
#include "enginebridge.h"
#include <QtWidgets>
#include <openssl/evp.h>
#include <openssl/rand.h>
#include <memory>
#include <unistd.h>

namespace drafts {
inline bool enabled() {return QSettings().value("editor/secureDrafts",false).toBool();}
inline QString scope() {
  auto identity=QFileInfo(QSettings().fileName()).absoluteFilePath()+":"+QString::number(getuid());
  if (portable::active()) identity+=":"+portable::root;
  return QCryptographicHash::hash(identity.toUtf8(),QCryptographicHash::Sha256).toHex();
}
inline QString dir() {
  return portable::state(QStandardPaths::AppLocalDataLocation)+"/editor-drafts/"+scope();
}
inline bool prepare() {
  return QDir().mkpath(dir()) && !QFileInfo(dir()).isSymLink() &&
      QFileInfo(dir()).ownerId()==getuid() &&
      QFile::setPermissions(dir(),QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner);
}
struct Key {
  QByteArray value;
  ~Key(){value.fill(0);}
  bool unlock(bool create,bool history=false) {
    if (engine::credentialsLocked) return false;
#ifdef FREESCP_SYNC_TEST
    if (qEnvironmentVariableIsSet("DRAFT_TEST_KEY")) {
      value=QByteArray::fromHex(qgetenv("DRAFT_TEST_KEY"));return value.size()==32;
    }
#endif
    if (!keychain::available() || keychain::sessionLocked()) return false;
    keychain::Item item{history?"FreeSCP editor history":"FreeSCP editor drafts",scope(),"FreeSCP",history?"Editor history":"Editor drafts"};
    QByteArray stored;
    QString error;
    auto result=keychain::read(item,stored,&error);
    if (result==keychain::Result::NotFound && create) {
      if (!prepare()) return false;
      QLockFile lock(dir()+"/key.lock");
      if (!lock.tryLock() || keychain::read(item,stored,&error)!=keychain::Result::NotFound ||
          !(history?QDir(dir()+"/versions").entryList({"*.version"},QDir::Files):
                     QDir(dir()).entryList({"*.draft"},QDir::Files)).isEmpty()) return false;
      value.resize(32);
      if (RAND_bytes(reinterpret_cast<unsigned char*>(value.data()),32)!=1 ||
          !keychain::write(item,value.toBase64(),&error)) return false;
      result=keychain::read(item,stored,&error);
    }
    if (result!=keychain::Result::Found) return false;
    value=QByteArray::fromBase64(stored,QByteArray::AbortOnBase64DecodingErrors);
    stored.fill(0);
    return value.size()==32;
  }
};
// Each envelope authenticates its profile and random file ID as associated data.
inline QByteArray crypt(bool encrypt,const Key &key,QString id,QByteArray input) {
  if (key.value.size()!=32 || input.isEmpty() || (!encrypt && (input.size()<32 || !input.startsWith("ED1")))) return {};
  QByteArray nonce=encrypt?QByteArray(12,0):input.mid(3,12);
  QByteArray tag=encrypt?QByteArray(16,0):input.right(16);
  if (!encrypt) input=input.mid(15,input.size()-31);
  auto *iv=reinterpret_cast<unsigned char*>(nonce.data());
  if (encrypt && RAND_bytes(iv,12)!=1) return {};
  std::unique_ptr<EVP_CIPHER_CTX,decltype(&EVP_CIPHER_CTX_free)> ctx(EVP_CIPHER_CTX_new(),EVP_CIPHER_CTX_free);
  auto aad=("ED1/"+scope()+"/"+id).toUtf8();
  QByteArray output(input.size()+16,0);
  auto *out=reinterpret_cast<unsigned char*>(output.data());
  auto bytes=[](const QByteArray &data){return reinterpret_cast<const unsigned char*>(data.constData());};
  int n=0,last=0;
  if (!ctx || EVP_CipherInit_ex(ctx.get(),EVP_aes_256_gcm(),nullptr,bytes(key.value),iv,encrypt)!=1 ||
      EVP_CipherUpdate(ctx.get(),nullptr,&n,bytes(aad),int(aad.size()))!=1 ||
      EVP_CipherUpdate(ctx.get(),out,&n,bytes(input),int(input.size()))!=1 ||
      (!encrypt && EVP_CIPHER_CTX_ctrl(ctx.get(),EVP_CTRL_GCM_SET_TAG,16,tag.data())!=1) ||
      EVP_CipherFinal_ex(ctx.get(),out+n,&last)!=1) return {};
  output.resize(n+last);
  if (!encrypt) return output;
  if (EVP_CIPHER_CTX_ctrl(ctx.get(),EVP_CTRL_GCM_GET_TAG,16,tag.data())!=1) return {};
  return "ED1"+nonce+output+tag;
}
struct Record {
  QString id=QUuid::createUuid().toString(QUuid::WithoutBraces);
  QString path,profile,site,endpoint,text;
  QByteArray baseline;
  editorlogic::FileKind kind;
  QDateTime when;
  bool remote=false;
  QString file() const {return dir()+"/"+id+".draft";}
  QByteArray pack() const {
    QJsonObject obj{{"path",path},{"profile",profile},{"site",site},{"endpoint",endpoint},
      {"remote",remote},{"text",text},{"base",QString::fromLatin1(baseline.toBase64())},
      {"utc",when.toString(Qt::ISODateWithMs)},{"encoding",int(kind.encoding)},{"eol",int(kind.eol)},
      {"mixed",kind.mixedEol},{"bom",int(kind.bomSize)}};
    return QJsonDocument(obj).toJson(QJsonDocument::Compact);
  }
  bool read(const Key &key) {
    QFile in(file());
    if (QUuid(id).isNull() || QFileInfo(in).isSymLink() || !in.open(QFile::ReadOnly) || in.size()>256*1024*1024) return false;
    auto obj=QJsonDocument::fromJson(crypt(false,key,id,in.readAll())).object();
    path=obj["path"].toString();profile=obj["profile"].toString();site=obj["site"].toString();
    endpoint=obj["endpoint"].toString();text=obj["text"].toString();remote=obj["remote"].toBool();
    baseline=QByteArray::fromBase64(obj["base"].toString().toLatin1());
    when=QDateTime::fromString(obj["utc"].toString(),Qt::ISODateWithMs);
    kind.encoding=editorlogic::Encoding(obj["encoding"].toInt());
    kind.eol=editorlogic::Eol(obj["eol"].toInt());kind.mixedEol=obj["mixed"].toBool();kind.bomSize=obj["bom"].toInt();
    return when.isValid() && !baseline.isEmpty() && path.startsWith('/') && !QFileInfo(path).fileName().isEmpty()
      && (!remote || !endpoint.isEmpty()) && obj["text"].isString();
  }
  bool write() const {
    Key key;
    if (!prepare() || !key.unlock(true)) return false;
    auto payload=pack();
    if (payload.size()>256*1024*1024-31) return false;
    auto bytes=crypt(true,key,id,payload);
    if (bytes.isEmpty()) return false;
    QSaveFile out(file());
    out.setDirectWriteFallback(false);
    if (!out.open(QFile::WriteOnly) || !out.setPermissions(QFile::ReadOwner|QFile::WriteOwner)) return false;
#ifdef FREESCP_SYNC_TEST
    if (qEnvironmentVariableIsSet("DRAFT_TEST_FULL")) {
      out.write(bytes.left(10));out.cancelWriting();return false;
    }
#endif
    return out.write(bytes)==bytes.size() && out.commit();
  }
};
class Session:public QObject {
  EditorWindow *editor;
  std::shared_ptr<QByteArray> baseline;
  QTimer timer;
  std::unique_ptr<QLockFile> lock;
public:
  static Session *find(EditorWindow *ed) {
    for (auto *child:ed->children()) if (auto *s=dynamic_cast<Session*>(child)) return s;
    return nullptr;
  }
  QByteArray digest() const {return *baseline;}
  inline static QPointer<EditorWindow> last;
  bool eventFilter(QObject *,QEvent *event) override {
    if (event->type()==QEvent::WindowActivate && editor->isVisible()) last=editor;
    return false;
  }
  Record data;
  explicit Session(EditorWindow *ed,Record r,std::shared_ptr<QByteArray> base):
    QObject(ed),editor(ed),baseline(base),data(std::move(r)) {
    ed->installEventFilter(this);
    timer.setInterval(25000);timer.setSingleShot(true);timer.setTimerType(Qt::PreciseTimer);
    connect(&timer,&QTimer::timeout,this,[this]{flush();});
    ed->draftChanged=[this]{schedule();};
    ed->draftFinished=[this]{clear();};
    ed->draftFailed=[this]{return flush(editor->closingForSession);};
    if (data.when.isValid()) acquire();
  }
  bool acquire() {
    if (!lock && prepare()) lock=std::make_unique<QLockFile>(data.file()+".lock");
    return lock && (lock->isLocked() || lock->tryLock());
  }
  void schedule() {
    if (enabled() && !timer.isActive()) timer.start();
  }
  void warn() {
    editor->statusBar()->showMessage(FscText::tr("Draft not secured. Check protected storage and free space."));
  }
  bool flush(bool force=false) {
    timer.stop();
    if (!editor->isModified() || (!force && !enabled())) return false;
    data.text=editor->text();data.kind=editor->kind();data.baseline=*baseline;
    data.when=QDateTime::currentDateTimeUtc();
    bool ok=acquire() && data.write();
    data.text.clear();
    if (!ok) {warn();schedule();}
    else editor->statusBar()->showMessage(FscText::tr("Encrypted draft saved"),3000);
    return ok;
  }
  void clear() {
    timer.stop();
    if (QFile::exists(data.file()) && (!acquire() || !QFile::remove(data.file()))) warn();
    lock.reset();
  }
#ifdef FREESCP_SYNC_TEST
  int remaining() const {return timer.remainingTime();}
  void advance() {QMetaObject::invokeMethod(&timer,"timeout",Qt::DirectConnection);}
#endif
};

inline QStringList files() {
  return QDir(dir()).entryList({"*.draft"},QDir::Files|QDir::NoSymLinks,QDir::Time);
}
inline void recover(QWidget *parent,std::function<void(Record)> restore,QSet<QString> exclude={}) {
  if (files().isEmpty()) return;
  QString error;
  Key key;
  if (engine::credentialsLocked || (
      keychain::sessionLocked() && !keychain::authorize(&error)) || !key.unlock(false)) {
    QMessageBox::warning(parent,FscText::tr("Drafts"),FscText::tr("Unlock protected storage to read drafts."));return;
  }
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Recover editor drafts"));
  auto *box=new QVBoxLayout(&dialog);
  auto *tree=new QTreeWidget;
  tree->setRootIsDecorated(false);
  tree->setHeaderLabels({FscText::tr("File"),FscText::tr("Profile"),FscText::tr("Saved")});
  tree->header()->setStretchLastSection(false);
  tree->header()->setSectionResizeMode(QHeaderView::ResizeToContents);
  tree->header()->setSectionResizeMode(0,QHeaderView::Stretch);
  box->addWidget(tree);
  int skipped=0;
  for (auto file:files()) {
    Record r;
    r.id=QFileInfo(file).baseName();
    if (exclude.contains(r.id)) continue;
    QLockFile lock(r.file()+".lock");
    if (!lock.tryLock() || !r.read(key)) {++skipped;continue;}
    auto *row=new QTreeWidgetItem(tree,{r.path,r.profile,r.when.toLocalTime().toString("yyyy-MM-dd HH:mm:ss")});
    row->setToolTip(0,r.path);row->setData(0,Qt::UserRole,r.id);
  }
  auto *notice=new QLabel(FscText::tr("Opening a draft does not write to the original. Locked or unreadable: %1").arg(skipped));
  notice->setWordWrap(true);box->addWidget(notice);
  auto *buttons=new QDialogButtonBox(QDialogButtonBox::Open|QDialogButtonBox::Discard|QDialogButtonBox::Cancel);
  box->addWidget(buttons);
  auto selected=[tree]{Record r;r.id=tree->currentItem()?tree->currentItem()->data(0,Qt::UserRole).toString():QString();return r;};
  QObject::connect(buttons,&QDialogButtonBox::accepted,&dialog,&QDialog::accept);
  QObject::connect(buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  QObject::connect(buttons->button(QDialogButtonBox::Discard),&QPushButton::clicked,&dialog,[&]{
    auto r=selected();
    if (r.id.isEmpty() || QMessageBox::question(&dialog,dialog.windowTitle(),FscText::tr("Discard the selected draft permanently?"),
        QMessageBox::Yes|QMessageBox::No,QMessageBox::No)!=QMessageBox::Yes) return;
    QLockFile lock(r.file()+".lock");
    if (!engine::credentialsLocked && lock.tryLock() && QFile::remove(r.file())) delete tree->currentItem();
  });
  QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,&dialog,[&]{if (engine::credentialsLocked) dialog.reject();});
  timer.start(500);
  dialog.resize(720,360);
  if (dialog.exec()!=QDialog::Accepted || engine::credentialsLocked) return;
  auto r=selected();
  if (!r.id.isEmpty() && r.read(key)) restore(r);
}
}
