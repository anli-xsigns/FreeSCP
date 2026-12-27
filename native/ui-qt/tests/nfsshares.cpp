#include "../nfsshares.h"
#include <QApplication>
#include <QTimer>
#include <QElapsedTimer>
#include <QDebug>

static void check(bool ok,const char *message) {
  if (!ok) {qCritical()<<"FAILED"<<message<<errno;std::exit(1);}
}
int main(int argc,char **argv) {
  QApplication app(argc,argv);
  QCoreApplication::setOrganizationName("Fixture");
  QCoreApplication::setApplicationName("NFS");
  check(QFileInfo::exists("/tmp/f/.fixture"),"isolated guest");
  if (app.arguments().contains("seed")) {
    for (auto e:shares::exports()) {
      if (e.profile.mountPoint=="/mnt/a") {
        e.profile.folder="sub";
        check(shares::saveNfs(e.profile),"saved");
      }
    }
    return 0;
  }
  auto profiles=shares::savedNfs();
  check(profiles.size()==1 && profiles.first().share=="/alpha","profile");
  auto rw=profiles.first();
  shares::Folder dir;
  if (app.arguments().contains("reject")) {
    check(!dir.open(rw,"sub") && !dir.copy("/tmp/f/input","forbidden",true),"no fallback");
    qInfo()<<"PASS missing or replaced export";
    return 0;
  }
  shares::Profile ro{"127.0.0.1","/beta","","","/mnt/b"};
  check(dir.open(ro,"sub") && dir.mount.readOnly && !dir.copy("/tmp/f/input","x",true),"read only");
  check(dir.open(rw,rw.folder) && dir.current(),"mounted");
  check(dir.copy("/tmp/f/input","Grüße Name",true) && !dir.copy("/tmp/f/input","Grüße Name",true),"new only");
  check(dir.copy("/tmp/f/output","Grüße Name",false),"download");
  check(dir.open(rw,"sub"),"refresh");
  shares::Nfs dialog;
  dialog.show();
  auto wait=[](int ms) {
    QEventLoop loop;
    QTimer::singleShot(ms,&loop,&QEventLoop::quit);
    loop.exec();
  };
  std::atomic_bool release{false},started{false},finished{false};
  dialog.load(ro,"sub",[&] {
    started=true;
    while (!release) QThread::msleep(10);
    finished=true;return true;
  });
  for (int i=0;i<100 && !started;++i) wait(10);
  check(started,"worker started");
  for (auto *b:dialog.findChildren<QPushButton*>()) if (b->text()==FscText::tr("Cancel")) b->click();
  dialog.load(rw,"sub");
  for (int i=0;i<250 && dialog.tree->topLevelItemCount()<2;++i) wait(20);
  check(dialog.tree->topLevelItemCount()==2,"responsive");
  release=true;
  wait(800);
  check(finished && dialog.tree->topLevelItemCount()==2,"late reply ignored");
  for (int w:{540,910}) {
    dialog.resize(w,480);
    dialog.grab().save("/tmp/f/nfs"+QString::number(w)+".png");
  }
  for (auto item:dir.entries) if (item.name=="Grüße Name") check(dir.remove(item),"delete");
  qInfo()<<"PASS NFS identity, rights, copy, cancellation and late reply";
}
