#include "updatepackage.h"
#include "updatecheck.h"
#include <QTimer>
using namespace updatePackage;
static void check(bool ok,int line) {
  if (!ok) qFatal("Update check failed at line %d",line);
}
#define CHECK(expr) check((expr),__LINE__)
static void write(QString path,QByteArray bytes) {
  QFile file(path);
  CHECK(file.open(QIODevice::WriteOnly));
  CHECK(file.write(bytes)==bytes.size());
  CHECK(file.setPermissions(QFile::ReadOwner|QFile::WriteOwner|QFile::ExeOwner));
}
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  QTemporaryDir tmp;
  CHECK(tmp.isValid() && target().isEmpty());
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat,QSettings::UserScope,tmp.path());
  app.setOrganizationName("Test");
  CHECK(releases::channel()==0);
  QJsonArray list;
  auto add=[&](QString tag,bool pre=false) {
    list.append(QJsonObject{{"tag_name",tag},{"prerelease",pre}});
  };
  add("v99.0.0-build.20");
  add("v99.0.0-build.8");
  add("v99.0.0-beta.21",true);
  add("v99.0.0-dev.22",true);
  add("v99.0.0-dev.4",true);
  add("v100.0.0-dev.25");
  add("v100.0.0-beta.00",true);
  add("v100.1.0garbage");
  add("v100.1.0",true);
  add("v999999999.0.0");
  const auto dev=releases::latest(list,2);
  CHECK(dev.build==22 && dev.tier==2);
  CHECK(releases::latest(list,1).build==21);
  CHECK(releases::latest(list,0).build==20);
  CHECK(!releases::latest(list,0).newerThan(dev));
  CHECK(releases::eligible(dev,2) && !releases::eligible(dev,0));
  add("v99.0.0-build.23");
  CHECK(releases::latest(list,2).tier==0 && releases::latest(list,1).build==23);
  CHECK(!releases::installed().newerThan(releases::installed()));
  qInfo("PASS mixed catalog, invalid tags, build ordering, downgrade and queued channel exclusion");
  const auto current=tmp.filePath("live");
  const auto file=tmp.filePath("payload");
  QString tag="v99.0.0";
  int tier=0;
  CHECK(!updates::safeToInstall(1,true,true) && !updates::safeToInstall(0,false,true) &&
        !updates::safeToInstall(0,true,false));
  CHECK(!updates::eligibleInstall(true,true,true) && !updates::eligibleInstall(false,true,false) &&
        !updates::eligibleInstall(false,false,true));
  CHECK(!updates::permitted(true,true,false) && !updates::permitted(true,false,true) &&
         updates::permitted(true,true,true));
  qInfo()<<"PASS opt-in, managed, portable, interrupted exit and busy gates"<<FREESCP_VERSION;
  QByteArray script="#!/bin/sh\necho '{\"version\":\"99.0.0\"}'\n";
  auto fixture=[&](QByteArray data) {
#ifdef Q_OS_MACOS
    auto bundle=tmp.filePath("FreeSCP.app");
    CHECK(QDir().mkpath(bundle+"/Contents/MacOS"));
    write(bundle+"/Contents/MacOS/winscp-qt",data);
    write(bundle+"/Contents/Info.plist","<plist version=\"1.0\"><dict><key>CFBundleExecutable</key><string>winscp-qt</string><key>CFBundleIdentifier</key><string>org.freescp.test</string></dict></plist>");
    CHECK(!QProcess::execute("/usr/bin/codesign",{"--force","--sign","-",bundle}));
    CHECK(!QProcess::execute("/usr/bin/ditto",{"-c","-k","--keepParent",bundle,file}));
#else
    write(file,data);
#endif
  };
  auto *gen=EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519,nullptr);
  EVP_PKEY *secret=nullptr;
  CHECK(gen && EVP_PKEY_keygen_init(gen)==1 && EVP_PKEY_keygen(gen,&secret)==1);
  EVP_PKEY_CTX_free(gen);
  unsigned char raw[32];
  size_t len=sizeof(raw);
  CHECK(EVP_PKEY_get_raw_public_key(secret,raw,&len)==1);
  const QByteArray key(reinterpret_cast<char*>(raw),len);
  auto sign=[&] {
    const auto url=origin+"/download/"+tag+"/"+filename();
    QFile in(file);
    CHECK(in.open(QIODevice::ReadOnly));
    auto msg=url.toUtf8()+'\n'+QCryptographicHash::hash(in.readAll(),QCryptographicHash::Sha256).toHex()+'\n';
    auto *ctx=EVP_MD_CTX_new();
    CHECK(ctx && EVP_DigestSignInit(ctx,nullptr,nullptr,nullptr,secret)==1);
    unsigned char sig[64];
    size_t n=sizeof(sig);
    CHECK(EVP_DigestSign(ctx,sig,&n,reinterpret_cast<const unsigned char*>(msg.constData()),msg.size())==1);
    EVP_MD_CTX_free(ctx);
    QJsonObject obj{{"browser_download_url",url},{"name",filename()},{"size",in.size()},
                    {"label",QString::fromLatin1(QByteArray(reinterpret_cast<char*>(sig),n).toBase64())}};
    auto release=[&]{return QJsonObject{{"tag_name",tag},{"prerelease",tier!=0},{"assets",QJsonArray{obj}}};};
    auto asset=select(release());
    obj["name"]="other";
    CHECK(select(release()).url.isEmpty());
    obj["name"]=filename();
    obj["browser_download_url"]="https://example.invalid/file";
    CHECK(select(release()).url.isEmpty());
    CHECK(verify(asset,file,key) && !verify(asset,file,QByteArray(32,'x')));
    return asset;
  };
  write(current,"original");
  fixture(script);
  for (tier=0;tier<3;++tier) {
    QSettings().setValue("updates/channel",releases::channels.at(tier));
    tag=QStringList{"v99.0.0","v99.0.0-beta.21","v99.0.0-dev.22"}.at(tier);
    const auto signedAsset=sign();
    CHECK(signedAsset.row.tier==tier);
    auto wrong=signedAsset;
    wrong.signature[0]=char(wrong.signature.at(0)^1);
    CHECK(!verify(wrong,file,key));
    qInfo()<<"PASS ephemeral signed asset"<<tag;
  }
  tier=0;tag="v99.0.0";
  QSettings().setValue("updates/channel","Stable");
  CHECK(!releases::eligible(releases::parse({{"tag_name","v0.0.1"}}),2));
  auto a=sign();
  write(file,QByteArray(a.size,'x'));
  CHECK(!verify(a,file,key));
  write(file,"partial");
  CHECK(!install(current,a,file,key));
  fixture("#!/bin/sh\ncase \"$0\" in */live|*/live/*) exit 1;; esac\n"+script);
  CHECK(!install(current,sign(),file,key));
  QFile old(current);
  CHECK(old.open(QIODevice::ReadOnly) && old.readAll()=="original");
  old.close();
  fixture(script);
  bool quit=false;
  QObject::connect(&app,&QCoreApplication::aboutToQuit,[&]{quit=true;});
  QTimer::singleShot(0,&app,&QCoreApplication::quit);
  int code=app.exec();
  CHECK(updates::safeToInstall(code,quit,true));
  CHECK(install(current,sign(),file,key) && probe(current,"99.0.0"));
  qInfo("PASS clean Qt exit and isolated switch to 99.0.0");
  EVP_PKEY_free(secret);
  qInfo("PASS signed package, origin, target, tampering, rollback and version");
}
