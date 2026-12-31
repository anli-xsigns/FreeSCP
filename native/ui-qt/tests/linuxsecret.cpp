#include "secrets.h"
#include "enginebridge.h"
#ifdef FREESCP_SECRET_SITE_TEST
#include "logindialog.h"
#endif
#include "keychain.h"
#include <QApplication>
#include <QSettings>
#include <QFile>
#include <QDir>
#include <QDebug>

#define REQUIRE(x) do { if (!(x)) qFatal("secret test failed on line %d",__LINE__); } while (0)

int main(int argc,char **argv)
{
  QApplication app(argc,argv);
  REQUIRE(argc==2 && QFile::exists(QDir::homePath()+"/.secret-test"));
  app.setOrganizationName("FreeSCP-private-secret-test");
  app.setApplicationName("FreeSCP");
  const QString stage=argv[1], value="synthetic-ü-763";
  QSettings s;
  QString error;
  bool ok=false;
  secrets::startup(nullptr);
  REQUIRE(secrets::keychainEnabled());
  if (stage=="seed") {
    s.setValue("sites/A/pass",value);
    s.setValue("sites/B/proxyPass",value+QChar(0)+"invalid");
  } else if (stage=="failure") {
    REQUIRE(!secrets::setUseKeychain(true,&error));
    REQUIRE(s.value("sites/A/pass")==value && secrets::plainPasswordCount()==2);
    s.setValue("sites/B/proxyPass",value);
  } else if (stage=="migrate") {
    REQUIRE(secrets::plainPasswordCount()==2);
    REQUIRE(secrets::setUseKeychain(true,&error));
    REQUIRE(secrets::plainPasswordCount()==0);
    const auto ref=secrets::toStored("B","tunnelPass",value,"",nullptr,&ok);
    REQUIRE(ok && secrets::isInKeychain(ref));
    s.setValue("sites/B/tunnelPass",ref);
  } else if (stage=="absent" || stage=="locked") {
    REQUIRE(secrets::fromStored("A","pass","keychain:",nullptr,&ok).isEmpty() && !ok);
    REQUIRE(secrets::toStored("C","pass",value,"",nullptr,&ok).isEmpty() && !ok);
    REQUIRE(s.value("sites/A/pass")=="keychain:");
  } else {
    s.setValue("security/idleVerifier",QString::fromStdString(engine::masterVerifier("fixture-passphrase")));
    secrets::expire();
    REQUIRE(secrets::fromStored("A","pass","keychain:",nullptr,&ok).isEmpty() && !ok);
    REQUIRE(!secrets::resume("wrong") && secrets::resume("fixture-passphrase"));
    for (auto path : QStringList{"A/pass","B/proxyPass","B/tunnelPass"}) {
      const auto marker=s.value("sites/"+path).toString();
      REQUIRE(secrets::isInKeychain(marker));
      REQUIRE(secrets::fromStored(path.section('/',0,0),path.section('/',1),marker,nullptr,&ok)==value && ok);
    }
    if (stage=="delete") {
#ifdef FREESCP_SECRET_SITE_TEST
      engine::ConnectOptions saved,copy;
      saved.host="127.0.0.1";
      saved.user="test";
      saved.password=value.toStdString();
      saved.encryptFiles=true;
      saved.storeFileKey=true;
      saved.fileKey=engine::generateFileKey();
      REQUIRE(saveSite("original",saved) && loadSite("original",copy));
      REQUIRE(copy.fileKey==saved.fileKey && copy.encryptFiles);
      for (const auto &key:s.allKeys()) REQUIRE(!s.value(key).toString().contains(QString::fromStdString(saved.fileKey)));
      REQUIRE(saveSite("duplicate",copy,"original") && renameSite("original","renamed"));
      deleteSite("renamed");
      REQUIRE(loadSite("duplicate",copy) && copy.password==saved.password && copy.fileKey==saved.fileKey);
      deleteSite("duplicate");
      REQUIRE(secrets::setMaster("", "synthetic-master",&error));
      REQUIRE(secrets::masterEnabled() && !secrets::keychainEnabled());
      REQUIRE(secrets::removeMaster("synthetic-master",&error) && secrets::keychainEnabled());
#endif
      secrets::forgetSite("B");
      secrets::lock();
      REQUIRE(secrets::fromStored("B","proxyPass","keychain:",nullptr,&ok).isEmpty() && !ok);
      secrets::askAgain();
      REQUIRE(secrets::fromStored("A","pass","keychain:",nullptr,&ok)==value && ok);
    }
  }
  qInfo()<<"PASS Secret Service"<<stage;
}
