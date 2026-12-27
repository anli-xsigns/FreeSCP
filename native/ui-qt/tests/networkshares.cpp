// Run only inside a disposable guest with explicitly provisioned shares.
#include "../networkshares.h"
#include <QApplication>
#include <QTimer>
#include <QDebug>
#include <QThread>
static void check(bool ok,const char *message) {
  if (!ok) {qCritical()<<"FAILED"<<message<<errno;std::exit(1);}
}
int main(int argc,char **argv) {
  QApplication app(argc,argv);
  QCoreApplication::setOrganizationName("Fixture");
  QCoreApplication::setApplicationName("Shares");
  auto base=qEnvironmentVariable("SHARE_FIXTURE");
  check(base.startsWith("/tmp/") && QFileInfo::exists(base+"/.fixture"),"guest");
  auto server=qEnvironmentVariable("SHARE_HOST","127.0.0.1");
  shares::Profile rw{server,"write","sub","test"},ro{server,"read","sub","reader"};
  check(!shares::Profile{server,"write","../escape","test"}.valid() &&
        !shares::Profile{server,"write","sub","test:pass"}.valid() && rw.url().password().isEmpty(),"invalid fields");
  if (app.arguments().contains("save")) {
    check(shares::store(rw) && shares::store(ro),"save");
    return 0;
  }
  auto profiles=shares::saved();
  check(profiles.size()==2 && profiles.first().label()==rw.label(),"persist");
  shares::Browser view;
  view.show();
  auto &dir=view.current;
  auto lookup=[&](QString name) {
    for (auto item:dir.entries) if (item.name.normalized(QString::NormalizationForm_C)==name) return item;
    qFatal("missing item");
  };
  check(view.navigate(profiles.first(),"sub"),"open");
  check(!view.navigate({server,"write","sub","reader"},"sub") && dir.current(),"wrong identity");
  check(view.navigate(rw,"") && view.navigate(rw,"sub"),"navigate");
  auto remote=lookup("Grüße File");
  check(dir.copy(base+"/download",remote.name,false),"download");
  QFile local(base+"/download");
  check(local.open(QIODevice::ReadOnly) && local.readAll()=="seed","content");
  check(dir.copy(local.fileName(),"Upload ü",true) && !dir.copy(local.fileName(),"Upload ü",true),"copy exclusive");
  check(view.navigate(rw,"sub"),"refresh");
  check(dir.rename(lookup("Upload ü"),"Rename ü"),"rename");
  check(view.navigate(rw,"sub"),"refresh rename");
  for (int width:{800,510}) {
    view.resize(width,580);
    view.grab().save(base+"/share"+QString::number(width)+".png");
  }
  auto file=lookup("Rename ü");
  check(dir.copy(base+"/check",file.name,false),"download renamed");
  QFile other(base+"/check");
  check(other.open(QIODevice::ReadOnly) && other.readAll()=="seed","round trip");
  for (auto *button:view.findChildren<QPushButton*>()) if (button->text()==FscText::tr("Delete")) {
    view.tree->setCurrentItem(view.tree->findItems(file.name,Qt::MatchExactly).first());
    for (auto answer:{QMessageBox::Cancel,QMessageBox::Yes}) {
      QTimer::singleShot(0,&view,[answer]{
        auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        check(box!=nullptr,"prompt");
        box->button(answer)->click();
      });
      button->click();
      check(dir.same(file)==(answer==QMessageBox::Cancel),"delete outcome");
    }
  }
  check(!dir.same(file),"removed");
  check(view.navigate(ro,"sub") && !dir.copy(local.fileName(),"forbidden",true) &&
    !dir.remove(lookup("Grüße File")),"read-only");
  check(view.navigate(rw,"sub"),"reopen");
  if (app.arguments().contains("detach")) {
    QFile marker(base+"/ready");
    check(marker.open(QIODevice::WriteOnly),"ready");
    marker.close();
    for (int i=0;i<600 && !QFileInfo::exists(base+"/detached");++i) QThread::msleep(100);
    check(!dir.current() && !dir.copy(local.fileName(),"underlying",true),"detached");
  }
  qInfo()<<"PASS profiles, identities, navigation, Unicode copy, rename, confirmed delete and read-only";
}
