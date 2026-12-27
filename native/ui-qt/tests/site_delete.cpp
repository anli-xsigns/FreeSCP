// Test the real login dialog with a temporary profile and no system keychain backend.
#include "keychain.h"
#include <functional>
#include "folderdefaults.h"
#include "sitebackup.h"
#include "sitemerge.h"
#include "logindialog.h"
#include "recentsites.h"
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QInputDialog>
#include <QMimeData>
#include <QDropEvent>
#include <memory>
#include <QMenu>
#include <QSplitter>
#include <QScreen>
#include "translations.h"
#include <QToolButton>
#include <QTabWidget>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTest>
#include <QDialogButtonBox>
#include <QTimer>
#include <QSpinBox>
#include <QTableWidget>
#include <QCheckBox>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QUuid>

int importOpenSshConfigFile(QWidget *,const QString &,std::function<void()>);
int importWebSshJsonFile(QWidget *,const QString &,std::function<void()>);

#define CHECK(expr) do { if (!(expr)) qFatal("line %d: %s", __LINE__, #expr); } while (0)

static bool moving = false;
static bool multi = false;
static int accesses = 0;
namespace keychain {
bool available() { return true; }
bool authorize(QString *, bool) { return true; }
bool sessionLocked() { return false; }
bool biometricAvailable() { return false; }
bool biometricWanted() { return false; }
void lockSession() {}
QString describe() { return "test"; }
static bool restoring=false;
static int staged=0;
Result read(const Item &, QByteArray &, QString *) {
  if (restoring) return staged?Result::Found:Result::NotFound;
  ++accesses;
  return Result::NotFound;
}
bool write(const Item &, const QByteArray &, QString *) {
  if (restoring) { ++staged; return true; }
  qFatal("Unexpected password write");
}
bool remove(const Item & item, QString *)
{
  if (restoring) { --staged; return true; }
  ++accesses;
  QSettings().remove("mock/" + item.account + "/" + item.service);
  return true;
}
}

static const QMap<QString, QString> sites = {
  {"Hidden", "A/Kunde/Sub/Deep"}, {"Visible", "A/Kunde"}, {"Single", ""},
  {"Neighbour", "A/Kunde Alt"}, {"Other", "B/Kunde"}
};

static void verify(const QStringList & deleted, bool promoted = false, bool relocated = false)
{
  QSettings s;
  for (auto it = sites.begin(); it != sites.end(); ++it) {
    const auto name = it.key();
    const bool keep = !deleted.contains(name);
    CHECK(s.contains("sites/" + name + "/host") == keep);
    CHECK(s.contains("sync/sites/" + s.value("ids/" + name).toString() + "/history") == keep);
    for (QString service : {"FreeSCP", "FreeSCP proxy", "FreeSCP tunnel"})
      CHECK(s.contains("mock/" + name + "/" + service + " [DeleteTest]") == keep);
    if (keep) {
      QString folder = it.value();
      if (promoted && name == "Visible") folder.clear();
      if (promoted && name == "Hidden") folder = "Sub/Deep";
      if (promoted && name == "Neighbour") folder = "Kunde Alt";
      if (relocated && (name == "Hidden" || name == "Other")) folder = "A/Kunde Alt";
      CHECK(s.value("sites/" + name + "/folder").toString() == folder);
      CHECK(s.value("sites/" + name + "/siteId") == s.value("ids/" + name));
      CHECK(s.value("sites/" + name + "/host") == "test.invalid");
      CHECK(s.value("sites/" + name + "/pass") == "keychain:");
    }
  }
}

static void exercise(bool reopen)
{
  auto * dlg = qobject_cast<QDialog *>(QApplication::activeModalWidget());
  CHECK(dlg);
  auto * tree = dlg->findChild<QTreeWidget *>();
  auto * search = dlg->findChild<QLineEdit *>("siteSearch");
  QAction * action = nullptr;
  for (auto * a : tree->actions()) if (a->text() == "&Delete") action = a;
  CHECK(action && !action->isEnabled() && search);
  auto find = [&](QString path) {
    auto * node = tree->invisibleRootItem();
    for (const auto & part : path.split('/')) {
      QTreeWidgetItem * next = nullptr;
      for (int i = 0; i < node->childCount(); ++i)
        if (node->child(i)->text(0) == part) next = node->child(i);
      if (!next) return next;
      node = next;
    }
    return node;
  };
  if (qEnvironmentVariableIsSet("TEST_COLORS")) {
    auto * combo = dlg->findChild<QComboBox *>("tabColor");
    CHECK(combo && combo->count() > 5);
    auto select = [&](QString path) {
      tree->expandAll();
      CHECK(find(path));
      tree->setCurrentItem(find(path), 0, QItemSelectionModel::ClearAndSelect);
    };
    auto favorite = [&](QString command) {
      for (auto *b : dlg->findChildren<QToolButton*>()) {
        auto *a = b->defaultAction();
        if (!a || !a->isVisible() || a->text()!=command) continue;
        auto *tabs = dlg->findChild<QTabWidget*>("siteProperties");
        for (int i=0; i<tabs->count(); ++i)
          if (tabs->widget(i)->isAncestorOf(b)) tabs->setCurrentIndex(i);
        CHECK(b->isVisible() && b->isEnabled());
        b->click();
        return;
      }
      for (auto *b : dlg->findChildren<QPushButton*>()) if (b->menu())
        for (auto *a : b->menu()->actions())
          if (a->isVisible() && a->isEnabled() && a->text()==command) { a->trigger(); return; }
      qFatal("favorite command");
    };
    auto smart=[&](int step) {
      QTimer::singleShot(0,[step] {
        auto *box=QApplication::activeModalWidget();
        auto *list=box->findChild<QListWidget*>();
        auto *buttons=box->findChild<QDialogButtonBox*>();
        CHECK(list && buttons);
        if (step) box->findChild<QComboBox*>()->setCurrentIndex(1);
        auto *name=box->findChild<QLineEdit*>("viewName");
        if (step==2) {
          QTimer::singleShot(0,[] {
            auto *confirm=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            CHECK(confirm);
            confirm->button(QMessageBox::Yes)->click();
          });
          for (auto *b:buttons->buttons()) if (buttons->buttonRole(b)==QDialogButtonBox::DestructiveRole) {
            b->click();
            return;
          }
          qFatal("missing remove");
        }
        name->setText(step?"Servers":"First");
        box->findChild<QLineEdit*>("viewTag")->setText("shared");
        box->findChild<QLineEdit*>("viewHost")->setText("TEST.invalid");
        box->findChild<QComboBox*>("viewProtocol")->setCurrentIndex(1);
        CHECK(list->count()==(step?3:2));
        auto *mode=box->findChild<QComboBox*>("matchMode");
        mode->setCurrentIndex(1);
        CHECK(list->count()>2);
        mode->setCurrentIndex(0);
        buttons->button(QDialogButtonBox::Save)->click();
      });
      favorite("Smart folders");
    };
    auto colors = [&](QString title = "Tab Color") {
      dlg->findChild<QTabWidget*>("siteProperties")->setCurrentIndex(1);
      for (auto *b : dlg->findChildren<QToolButton*>())
        if (b->isVisible() && b->menu() && b->menu()->title().startsWith(title)) return b->menu();
      qFatal("missing tab colors");
    };
    auto choose = [&](QString value) {
      for (auto * a : colors()->actions()) if (a->text() == value) { a->trigger(); return; }
      qFatal("color missing");
    };
    auto symbol = [&](QString value) {
      auto * menu = colors("Symbol");
      for (auto * a : menu->actions()) if (a->text() == value) {
        CHECK(!a->icon().isNull() || value == "Default Symbol");
        a->trigger();
        return;
      }
      qFatal("symbol missing");
    };
    auto * notes = dlg->findChild<QPlainTextEdit *>("siteNotes");
    CHECK(notes);
    const QString sample = "Grüße & <Text> / 雪\nZeile 2";
    auto save = [&](QString name, bool cancel) {
        QTimer::singleShot(0, [=] {
          auto * prompt = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
          CHECK(prompt);
          prompt->setTextValue(name);
          if (cancel) prompt->reject(); else prompt->accept();
        });
        for (auto * b : dlg->findChildren<QPushButton *>())
          if (b->text().startsWith("&Save")) { b->click(); return; }
        qFatal("save button");
      };
    auto templates=[&](bool remove) {
      select("A/Kunde/Visible");
      QTimer::singleShot(0,[remove] {
        auto *box=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        auto *list=box->findChild<QComboBox*>("templates");
        auto *table=box->findChild<QTableWidget*>();
        CHECK(list && table);
        auto press=[&](QString action) {
          auto *b=box->findChild<QPushButton*>("template_"+action);
          CHECK(b && b->isEnabled());
          b->click();
        };
        auto name=[](QString title) {
          QTimer::singleShot(0,[title] {
            auto *prompt=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            CHECK(prompt);
            prompt->setTextValue(title);
            prompt->accept();
          });
        };
        if (remove) {
          CHECK(list->count()==2);
          while (list->count()) {
            QTimer::singleShot(0,[] {
              auto *q=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
              CHECK(q);
              q->button(QMessageBox::Yes)->click();
            });
            press("delete");
          }
          box->reject();
          return;
        }
        QTimer::singleShot(0,[name] {
          auto *edit=QApplication::activeModalWidget();
          CHECK(edit->findChild<QCheckBox*>("change_port")->isChecked());
          name("Base");
          edit->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
        });
        press("from");
        CHECK(list->count()==1 && table->rowCount()==6);
        name(" base ");
        press("copy");
        CHECK(list->count()==1);
        name("Draft");
        press("copy");
        name("Example");
        press("rename");
        CHECK(list->count()==2 && list->currentText()=="Example");
        box->accept();
      });
      favorite("Connection templates");
    };
    const auto org=QCoreApplication::organizationName();
    if (!reopen) {
      QCoreApplication::setOrganizationName("ExchangeSource");
      QSettings src;
      src.setValue("siteFolders",QStringList{"A/Sub","A/Empty","Alt"});
      src.setValue("folderStyles",QVariantMap{{"A",QVariantMap{{"color","#123456"},{"symbol","star"},{"defaults","marker"}}}});
      src.setValue("sites/Hidden/host","marker");
      src.beginGroup("sites/Demo");
      src.setValue("folder","A/Sub");
      src.setValue("host","demo.invalid");
      src.setValue("user","test");
      src.setValue("protocol",2);
      src.setValue("port",990);
      src.setValue("tls",true);
      src.setValue("ftpExplicitTls",false);
      src.setValue("symbol","star");
      src.setValue("tabColor","#123456");
      src.setValue("tags",QStringList{"Blue","Work"});
      for (QString k:{"pass","keyFile","token","proxyProgram","proxyPass","tunnelPass","note","siteId","trust"})
        src.setValue(k,"marker");
      src.endGroup();
      src.sync();
      const auto doc=siteExchange::collect({"Demo","Demo"},"A");
      CHECK(siteExchange::valid(doc));
      QTimer::singleShot(0,[] {
        auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        CHECK(d->findChild<QTableWidget*>()->rowCount()==4);
        d->accept();
      });
      CHECK(siteExchange::preview(dlg,doc,false));
      QTemporaryDir tmp;
      QFile f(tmp.filePath("sites.json"));
      CHECK(siteExchange::write(f.fileName(),QJsonDocument(doc).toJson()));
      CHECK(f.open(QIODevice::ReadOnly));
      const auto bytes=f.readAll();
      CHECK(!bytes.contains("marker") && !bytes.contains("Alt"));
      const auto incoming=QJsonDocument::fromJson(bytes).object();
      QCoreApplication::setOrganizationName("ExchangeTarget");
      QSettings().setValue("sites/Demo/host","original.invalid");
      auto bad=incoming;
      bad["version"]=2;
      CHECK(!siteExchange::preview(dlg,bad,true));
      auto injected=incoming["profiles"].toArray().first().toObject();
      injected["proxyProgram"]="forbidden";
      bad=incoming;
      bad["profiles"]=QJsonArray{injected};
      CHECK(!siteExchange::preview(dlg,bad,true));
      for (bool commit:{false,true}) {
        CHECK(savedSiteNames()==QStringList{"Demo"});
        QTimer::singleShot(0,[commit] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *ok=d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
          CHECK(!ok->isEnabled());
          d->findChild<QTableWidget*>()->item(0,0)->setText("Imported");
          CHECK(ok->isEnabled());
          if (commit) ok->click(); else d->reject();
        });
        CHECK(siteExchange::preview(dlg,incoming,true)==commit);
      }
    }
    QCoreApplication::setOrganizationName("ExchangeTarget");
    {
      QSettings dst;
      CHECK(dst.value("sites/Demo/host")=="original.invalid");
      CHECK(dst.value("siteFolders").toStringList().contains("A/Empty"));
      CHECK(dst.value("folderStyles").toMap()["A"].toMap()["symbol"]=="star");
      dst.beginGroup("sites/Imported");
      CHECK(dst.value("host")=="demo.invalid" && dst.value("user")=="test" && dst.value("port").toInt()==990);
      CHECK(dst.value("protocol").toInt()==2 && dst.value("tls").toBool() && !dst.value("ftpExplicitTls").toBool());
      CHECK(dst.value("folder")=="A/Sub" && dst.value("symbol")=="star" && dst.value("tabColor")=="#123456");
      CHECK(dst.value("tags").toStringList()==QStringList({"Blue","Work"}));
      CHECK(!dst.contains("pass") && !QUuid(dst.value("siteId").toString()).isNull());
      qInfo("PASS site exchange, separate stores, conflicts, exclusions, restart=%d",int(reopen));
    }
    QCoreApplication::setOrganizationName("MergeTest");
    {
      QSettings db;
      const QString keep="sites/Primary/",drop="sites/Copy/";
      if (!reopen) {
        const auto one=QUuid::createUuid().toString(),two=QUuid::createUuid().toString();
        db.setValue(keep+"siteId",one);
        db.setValue(drop+"siteId",two);
        db.setValue(keep+"host","EXAMPLE.invalid.");
        db.setValue(drop+"host","example.invalid");
        db.setValue(drop+"port",22);
        db.setValue(keep+"pass","keep-marker");
        db.setValue(keep+"tags",QStringList{"A"});
        db.setValue(drop+"tags",QStringList{"A","B"});
        db.setValue(drop+"favorite",true);
        db.setValue(drop+"tunnel",true);
        db.setValue(drop+"remoteDir","/copy");
        db.setValue(drop+"keyFile","hidden-marker");
        db.setValue("menu/recentIds",QStringList{two,one});
        db.setValue("menu/recentTime/"+two,123);
        const auto bytes=workspace::encode({{two,"title","","/a","/b",false,true,true}});
        db.setValue("workspaces/Test",bytes);
        db.setValue("lastSession/layout",bytes);
        auto plan=[&] {return siteMerge::prepare(db,"Primary","Copy",{});};
        for (QString k:{"port","protocol","user"}) {
          db.setValue(drop+k,1);
          CHECK(!plan().reason.isEmpty());
          db.remove(drop+k);
        }
        CHECK(!siteMerge::prepare(db,"Primary","Copy",{{two,"Connected"}}).reason.isEmpty());
        for (QString k:{drop+"pass","sync/sites/"+two+"/history","trustedProxyPrograms/"+two}) {
          db.setValue(k,"private-marker");
          CHECK(!plan().reason.isEmpty());
          db.remove(k);
        }
        db.setValue("syncProfiles/Test/refs",QStringList{"local",two+"@endpoint"});
        CHECK(!plan().reason.isEmpty());
        db.remove("syncProfiles");
        CHECK(plan().reason.isEmpty());
        QTemporaryDir tmp;
        QSettings failed(tmp.path(),QSettings::IniFormat);
        CHECK(!siteMerge::apply(failed,plan()));
        for (bool commit:{false,true}) {
          CHECK(savedSiteNames().size()==2 && db.value("workspaces/Test").toByteArray()==bytes);
          QTimer::singleShot(0,[commit] {
            auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
            const auto boxes=d->findChildren<QComboBox*>();
            CHECK(boxes.size()==2);
            boxes.last()->setCurrentIndex(1);
            auto *ok=d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
            CHECK(ok->isEnabled() && boxes.last()->currentText()=="Primary");
            const auto info=d->findChild<QLabel*>(QString(),Qt::FindDirectChildrenOnly);
            CHECK(info);
            QString details;
            for (auto *label:d->findChildren<QLabel*>()) details+=label->text();
            CHECK(details.contains("Tunnel") && details.contains("Authentication") && details.contains("Start directories"));
            CHECK(details.contains("workspaces/Test") && !details.contains("marker"));
            if (commit) ok->click(); else d->reject();
          });
          CHECK(siteMerge::preview(dlg,"Copy",{})==commit);
        }
      }
      const auto id=db.value(keep+"siteId").toString();
      CHECK(savedSiteNames()==QStringList{"Primary"} && db.value(keep+"favorite").toBool());
      CHECK(db.value(keep+"pass")=="keep-marker" && !db.contains(keep+"keyFile"));
      CHECK(siteTags::read("Primary")==QStringList({"A","B"}));
      CHECK(recentSites::ids()==QStringList{id} && db.value("menu/recentTime/"+id).toInt()==123);
      for (QString k:{"workspaces/Test","lastSession/layout"}) {
        const auto tabs=workspace::decode(db.value(k).toByteArray());
        CHECK(tabs.size()==1 && tabs.first().profile==id && tabs.first().pinned);
      }
      qInfo("PASS site merge, endpoints, references, credentials, cancellation, write failure, restart=%d",int(reopen));
    }
    const QString master="mock-storage-key";
    const auto secret=QStringLiteral("fixture-secret-786");
    if (!reopen) {
      QCoreApplication::setOrganizationName("ArchiveSource");
      QSettings source;
      QString error;
      CHECK(secrets::setMaster({},master,&error));
      const auto tid=QUuid::createUuid().toString();
      siteTemplates::save(tid,{"Default",{{"port",2222}}});
      source.setValue("siteFolders",QStringList{"Client","Empty"});
      source.setValue("folderStyles",QVariantMap{{"Client",QVariantMap{{"defaults",QVariantMap{{"template",tid}}}}}});
      const auto rule="smartFolders/"+QUuid::createUuid().toString()+"/";
      source.setValue(rule+"name","Work");
      source.setValue(rule+"tag","Work");
      source.setValue("sites/Alpha/host","test.invalid");
      source.setValue("sites/Alpha/folder","Client");
      source.setValue("sites/Alpha/tags",QStringList{"Work"});
      source.setValue("sites/Alpha/note","note-marker");
      source.setValue("sites/Alpha/keyFile","excluded");
      source.setValue("sites/Alpha/trust","excluded");
      source.setValue("sites/Other/host","excluded");
      for (QString key:{"pass","proxyPass"}) {
        bool ok=false;
        const auto stored=secrets::toStored("Alpha",key,secret,{},dlg,&ok);
        CHECK(ok && secrets::isProtected(stored));
        source.setValue("sites/Alpha/"+key,stored);
      }
      source.sync();
      siteBackup::Selection selected;
      selected.sites=QStringList{"Alpha"};
      CHECK(!QJsonDocument(siteBackup::collect(dlg,selected)).toJson().contains(secret.toUtf8()));
      selected.credentials=true;
      const auto doc=siteBackup::collect(dlg,selected);
      CHECK(!doc.isEmpty() && !QJsonDocument(doc).toJson().contains("excluded"));
      secrets::lock();
      QTemporaryDir dir;
      const QByteArray password="test-archive-password";
      QFile file(dir.filePath("test.fscbackup"));
      const auto bytes=siteArchive::seal(doc,password);
      CHECK(!bytes.isEmpty() && !bytes.contains(secret.toUtf8()) && !bytes.contains("note-marker"));
      CHECK(siteExchange::write(file.fileName(),bytes) && file.open(QIODevice::ReadOnly));
      CHECK(QDir(dir.path()).entryList(QDir::Files|QDir::Hidden).size()==1);
      QCoreApplication::setOrganizationName("ArchiveTarget");
      QSettings target;
      CHECK(siteArchive::open(bytes,"wrong").isEmpty());
      auto broken=bytes;
      broken[siteArchive::headerSize+2]^=1;
      CHECK(siteArchive::open(broken,password).isEmpty());
      CHECK(siteArchive::open(bytes.chopped(1),password).isEmpty());
      const auto incoming=siteArchive::open(file.readAll(),password);
      CHECK(!incoming.isEmpty() && target.allKeys().isEmpty());
      auto incomplete=incoming;
      incomplete["templates"]=QJsonObject();
      CHECK(siteBackup::prepare(incomplete).missing.contains(tid));
      target.setValue("sites/alpha/host","other.invalid");
      CHECK(!siteBackup::prepare(incoming).conflicts.isEmpty());
      target.remove("sites/alpha");
      QTimer::singleShot(0,[]{qobject_cast<QDialog*>(QApplication::activeModalWidget())->reject();});
      CHECK(!siteBackup::preview(dlg,incoming) && target.allKeys().isEmpty());
      keychain::restoring=true;
      CHECK(!siteBackup::restore(dlg,siteBackup::prepare(incoming)));
      keychain::restoring=false;
      CHECK(keychain::staged==0 && target.allKeys().isEmpty());
      CHECK(secrets::setMaster({},master,&error));
      QTimer::singleShot(0,[]{qobject_cast<QDialog*>(QApplication::activeModalWidget())->accept();});
      CHECK(siteBackup::preview(dlg,incoming));
      secrets::lock();
    }
    QCoreApplication::setOrganizationName("ArchiveTarget");
    {
      QSettings target;
      CHECK(savedSiteNames()==QStringList{"Alpha"});
      CHECK(target.value("sites/Alpha/note")=="note-marker");
      CHECK(target.value("siteFolders").toStringList().contains("Empty"));
      CHECK(folderDefaults::resolve("Client").values["port"].toInt()==2222);
      CHECK(smartFolders::rules().size()==1 && smartFolders::rules().first().matches("Alpha"));
      CHECK(!target.contains("sites/Alpha/keyFile") && !target.contains("sites/Alpha/trust"));
      qputenv("WINSCP_MASTER_PASSWORD",master.toUtf8());
      CHECK(secrets::unlock(dlg));
      qunsetenv("WINSCP_MASTER_PASSWORD");
      for (QString key:{"pass","proxyPass"}) {
        const auto stored=target.value("sites/Alpha/"+key).toString();
        CHECK(secrets::isProtected(stored) && !stored.contains(secret));
        bool ok=false;
        CHECK(secrets::fromStored("Alpha",key,stored,dlg,&ok)==secret && ok);
      }
      secrets::lock();
      qInfo("PASS encrypted backup, authentication, opt-in, references, cancellation, rollback, protected restore, restart=%d",int(reopen));
    }
    QCoreApplication::setOrganizationName(org);
    if (!reopen) {
      QTemporaryDir legacy;
      CHECK(legacy.isValid());
      QFile config(legacy.filePath("ssh_config"));
      CHECK(config.open(QIODevice::WriteOnly));
      config.write("Host LegacySSH\n HostName legacy.invalid\n User user\n Port 2231\n");
      config.close();
      CHECK(importOpenSshConfigFile(dlg,config.fileName(),{})==1);
      QFile web(legacy.filePath("web.json"));
      CHECK(web.open(QIODevice::WriteOnly));
      web.write(R"({"connections":[{"name":"LegacyWeb","host":"web.invalid","user":"test","group":"Web"}]})");
      web.close();
      CHECK(importWebSshJsonFile(dlg,web.fileName(),{})==1);
      CHECK(QSettings().value("sites/LegacySSH/port")==2231 && QSettings().value("sites/LegacyWeb/host")=="web.invalid");
      qInfo("PASS existing OpenSSH and WebSSH imports");
      using siteImport::parse;
      auto rows=parse(R"(<FileZilla3><Servers><Folder expanded="1">Clients<Server><Host>ftp.invalid</Host><Port>990</Port><Protocol>3</Protocol><Name>Visible</Name><User>bob</User><Pass>marker</Pass></Server></Folder></Servers></FileZilla3>)");
      CHECK(rows.size()==1 && rows.first().folder=="Clients");
      rows+=parse("[Sessions\\Lab/Remote%20Site]\nHostName=remote.invalid\nUserName=alice\nPortNumber=2233\nPassword=marker\nProxyLocalCommand=never\nFSProtocol=2\n");
      rows+=parse(R"(<plist version="1.0"><dict><key>Hostname</key><string>cloud.invalid</string><key>Nickname</key><string>Cloud</string><key>Protocol</key><string>davs</string><key>Port</key><integer>443</integer><key>Private Key File</key><string>marker</string></dict></plist>)");
      rows+=parse("[Sessions\\Skipped]\nHostName=skip.invalid\nFSProtocol=2\n[Sessions\\Unsupported]\nHostName=other.invalid\nFSProtocol=42\n");
      CHECK(rows.size()==5);
      CHECK(parse("[Sessions\\Valid]\nHostName=ignored.invalid\n[Sessions\\Bad]\nPortNumber=no").isEmpty());
      CHECK(parse("<FileZilla3><Servers><Server><Host>a</Host></Server>").isEmpty());
      CHECK(parse("<!DOCTYPE plist [<!ENTITY x SYSTEM 'file:///not-read'>]><plist/>").isEmpty());
      auto beforeImport=savedSiteNames();
      for (bool commit:{false,true}) {
        QTimer::singleShot(0,[commit] {
          auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          auto *table=d->findChild<QTableWidget*>();
          auto *ok=d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
          CHECK(!ok->isEnabled() && !table->item(4,0)->flags().testFlag(Qt::ItemIsUserCheckable));
          for (int row=0;row<3;++row) table->item(row,0)->setCheckState(Qt::Checked);
          CHECK(!ok->isEnabled());
          table->item(0,0)->setText("ImportedFTP");
          CHECK(ok->isEnabled());
          if (commit) ok->click(); else d->reject();
        });
        CHECK(siteImport::preview(dlg,rows)==commit);
        if (!commit) CHECK(savedSiteNames()==beforeImport);
      }
      select("B/Kunde/Other");
      QSettings().setValue("sites/Other/unknown", "protected");
      const auto original = QSettings().value("sites/Other/pass");
      notes->setPlainText(sample);
      save("Other", true);
      CHECK(!QSettings().contains("sites/Other/note"));
      save("Other", false);
      CHECK(QSettings().value("sites/Other/unknown") == "protected" && QSettings().value("sites/Other/pass") == original);
      select("A/Kunde/Visible");
      CHECK(notes->toPlainText().isEmpty());
      CHECK(colors("Symbol")->actions().first()->isChecked());
      CHECK(!QSettings().contains("sites/Visible/symbol"));
      symbol("Terminal");
      combo->setCurrentText("Red");
      save("Visible", true);
      CHECK(!QSettings().contains("sites/Visible/tabColor"));
      save("Visible", false);
      CHECK(QSettings().value("sites/Visible/tabColor") == "#e64852");
      select("A/Kunde/Visible");
      find("B/Kunde/Other")->setSelected(true);
      CHECK(colors()->title().contains("mixed"));
      CHECK(colors("Symbol")->title().contains("mixed"));
      symbol("Server");
      CHECK(QSettings().value("sites/Visible/tabColor") == "#e64852");
      CHECK(QSettings().value("sites/Other/symbol") == "server");
      select("A/Kunde/Visible");
      symbol("Cloud");
      find("B/Kunde/Other")->setSelected(true);
      choose("Blue");
      CHECK(QSettings().value("sites/Visible/symbol") == "cloud");
      CHECK(QSettings().value("sites/Other/tabColor") == "#3588ee");
      CHECK(QSettings().value("sites/Visible/tabColor") == "#3588ee");
      search->setText("Visible");
      choose("Green");
      CHECK(QSettings().value("sites/Other/tabColor") == "#3588ee");
      symbol("Default Symbol");
      CHECK(!QSettings().contains("sites/Visible/symbol"));
      CHECK(QSettings().value("sites/Visible/tabColor") == "#27b06f");
      symbol("Terminal");
      choose("No color");
      CHECK(!QSettings().contains("sites/Visible/tabColor"));
      choose("Red");
      search->clear();
      select("A/Kunde/Visible");
      find("B/Kunde/Other")->setSelected(true);
      favorite("Add to Favorites");
      CHECK(find("Favorites/Visible") && find("Favorites/Other"));
      auto tags=[&](int step) {
        QTimer::singleShot(0,dlg,[&,step] {
          auto *box=qobject_cast<QDialog*>(QApplication::activeModalWidget());
          CHECK(box);
          auto *list=box->findChild<QListWidget*>();
          auto *input=box->findChild<QLineEdit*>();
          auto *add=box->findChild<QPushButton*>("addTag");
          CHECK(list && input && add);
          input->setText("  ");
          CHECK(!add->isEnabled());
          if (!step) {
            input->setText(" Test  Group ");
            add->click();
            input->setText("test GROUP");
            CHECK(!add->isEnabled());
            input->setText("Keep");
            add->click();
          } else if (step==1) {
            CHECK(list->count()==2 && list->item(0)->checkState()==Qt::PartiallyChecked);
            list->item(1)->setCheckState(Qt::Checked);
            input->setText("Shared");
            box->findChild<QPushButton*>("renameTag")->click();
          } else {
            list->setCurrentRow(0);
            if (step==2) { list->item(0)->setCheckState(Qt::Unchecked); box->reject(); return; }
            QTimer::singleShot(0,dlg,[] {
              auto *msg=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
              CHECK(msg);
              msg->button(QMessageBox::Yes)->click();
            });
            box->findChild<QPushButton*>("deleteTag")->click();
          }
          box->accept();
        });
        favorite("Edit tags…");
      };
      select("Favorites/Visible");
      tags(0);
      select("A/Kunde/Visible");
      find("Favorites/Other")->setSelected(true);
      tags(1);
      select("Favorites/Visible");
      tags(2);
      CHECK(find("A/Kunde/Visible")->toolTip(0).contains("Keep"));
      tags(3);
      CHECK(!find("A/Kunde/Visible")->toolTip(0).contains("Keep"));
      CHECK(find("Favorites/Other")->toolTip(0).contains("Shared"));
      QSettings history;
      const auto otherId=history.value("sites/Other/siteId").toString();
      const auto visibleId=history.value("sites/Visible/siteId").toString();
      for (int i=0;i<11;++i) recentSites::remember(QUuid::createUuid().toString());
      CHECK(recentSites::ids().size()==10);
      recentSites::store({});
      recentSites::remember(otherId);
      recentSites::remember(visibleId);
      recentSites::remember(otherId);
      CHECK((recentSites::ids()==QStringList{otherId,visibleId}));
      CHECK(history.value("menu/recentTime/"+otherId).toLongLong()>0);
      for (QString folder:{"/A/Kunde Alt","/B/Kunde"}) {
        select("Favorites/Other");
        QTimer::singleShot(0,[folder] {
          auto *prompt=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
          CHECK(prompt);
          prompt->setTextValue(folder);
          prompt->accept();
        });
        favorite("&Move to…");
        CHECK(find(folder.mid(1)+"/Other")->toolTip(0).contains("Shared"));
      }
      smart(0);
      CHECK(find("First/Other"));
      QSettings().setValue("sites/NewProfile/host","test.invalid");
      QSettings().setValue("sites/NewProfile/tags",QStringList{"Shared"});
      select("First/Other");
      smart(1);
      CHECK(!find("First") && find("Servers/Other") && find("Servers")->childCount()==3);
      CHECK(find("Servers/NewProfile"));
      deleteSite("NewProfile");
      auto bulk=[&](int step) {
        select("Favorites/Visible");
        find("A/Kunde/Visible")->setSelected(true);
        find("Servers/Other")->setSelected(true);
        QTimer::singleShot(0,[step] {
          auto *box=QApplication::activeModalWidget();
          auto *table=box->findChild<QTableWidget*>();
          auto *ok=box->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
          CHECK(table && ok && !ok->isEnabled());
          auto *port=box->findChild<QCheckBox*>("change_port");
          CHECK(port->text().contains("mixed"));
          port->click();
          auto *field=box->findChild<QLineEdit*>("new_port");
          field->setText("99999");
          CHECK(!ok->isEnabled());
          field->setText("9922");
          CHECK(ok->isEnabled()==(step>0));
          CHECK(table->rowCount()==2 && table->item(0,3)->text()=="9922");
          if (!step) port->click();
          box->findChild<QCheckBox*>("change_localDir")->click();
          auto *dir=box->findChild<QLineEdit*>("new_localDir");
          dir->setText("relative");
          CHECK(!ok->isEnabled());
          dir->setText("/private/tmp");
          CHECK(ok->isEnabled());
          if (step==2) ok->click(); else qobject_cast<QDialog*>(box)->reject();
        });
        favorite("Edit connections");
      };
      history.setValue("sites/Other/port",2222);
      history.setValue("sites/Other/protocol",2);
      bulk(0);
      CHECK(!history.contains("sites/Visible/localDir"));
      history.setValue("sites/Other/protocol",0);
      bulk(1);
      CHECK(history.value("sites/Other/port")==2222);
      history.setValue("sites/Visible/keyFile","untouched");
      history.setValue("sites/Visible/trustMarker","private");
      bulk(2);
      CHECK(history.value("sites/Visible/pass")=="keychain:");
      CHECK(history.value("sites/Visible/trustMarker")=="private");
      history.setValue("sites/Visible/s3Token","token-marker");
      templates(false);
      CHECK(!history.contains("sites/FromTemplate/host"));
      CHECK(dlg->findChild<QLineEdit*>("loginPassword")->text().isEmpty());
      CHECK(dlg->findChild<QSpinBox*>("loginPort")->value()==9922);
      dlg->findChild<QLineEdit*>("loginHost")->setText("copy.invalid");
      save("FromTemplate",true);
      CHECK(!history.contains("sites/FromTemplate/host"));
      save("FromTemplate",false);
      const auto templateId=siteTemplates::load().firstKey();
      folderDefaults::save("A",{{"template",templateId},{"port",2222},{"remoteDir","/parent"}});
      folderDefaults::save("A/Kunde",{{"port",2223},{"localDir","/child"}});
      select("A/Kunde");
      const auto child=folderDefaults::resolve("A/Kunde/Sub");
      CHECK(child.values.value("port")==2223 && child.values.value("remoteDir")=="/parent");
      CHECK(child.values.value("localDir")=="/child" && child.values.value("tags").toStringList().contains("Shared"));
      CHECK(child.origins.value("localDir")=="A/Kunde" && child.origins.value("remoteDir")=="A");
      auto *spin=dlg->findChild<QSpinBox*>("loginPort");
      CHECK(spin->value()==2223);
      auto keepDraft = [] {
        QTimer::singleShot(0,[] {
          auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
          CHECK(box);
          for (auto *b:box->buttons()) if (b->text()=="Keep draft") { b->click(); return; }
          qFatal("keep draft unavailable");
        });
      };
      spin->setValue(3333);
      keepDraft();
      select("A");
      CHECK(spin->value()==3333);
      QTimer::singleShot(0,[] {
        auto *manager=qobject_cast<QDialog*>(QApplication::activeModalWidget());
        manager->accept();
      });
      favorite("Connection templates");
      CHECK(spin->value()==9922);
      spin->setValue(4444);
      keepDraft();
      select("A/Kunde");
      CHECK(spin->value()==4444);
      CHECK(renameSite("Other", "Renamed"));
      QTimer::singleShot(0,[]{
        auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        CHECK(box);
        box->button(QMessageBox::Discard)->click();
      });
    }
    select("A/Kunde/Visible");
    CHECK(QSettings().value("sites/Renamed/symbol") == "server");
    CHECK(QSettings().value("sites/Visible/symbol") == "terminal");
    CHECK(combo->currentText() == "Red");
    CHECK(QSettings().value("sites/Renamed/tabColor") == "#3588ee");
    CHECK(!QSettings().contains("sites/Hidden/tabColor"));
    search->setText("Visible");
    for (bool dark : {false, true}) {
      auto palette = tree->palette();
      palette.setColor(QPalette::Base, dark ? Qt::black : Qt::white);
      palette.setColor(QPalette::Highlight, dark ? Qt::darkGray : Qt::lightGray);
      tree->setPalette(palette);
      for (bool selected : {false, true}) {
        find("A/Kunde/Visible")->setSelected(selected);
        auto image = tree->viewport()->grab().toImage();
        int red = 0;
        for (int y = 0; y < image.height(); ++y)
          for (int x = 0; x < image.width(); ++x)
            if (image.pixelColor(x, y).name() == "#e64852") ++red;
        CHECK(red >= 15);
      }
    }
    if (reopen) {
      search->clear();
      select("Favorites/Renamed");
      CHECK(find("Favorites/Visible") && !find("Favorites/Renamed")->icon(0).isNull());
      CHECK(find("Favorites/Renamed")->toolTip(0).contains("Shared"));
      CHECK(find("B/Kunde/Renamed")->toolTip(0).contains("Shared"));
      for (QString site:{"Visible","Renamed"}) {
        CHECK(QSettings().value("sites/"+site+"/port").toInt()==9922);
        CHECK(QSettings().value("sites/"+site+"/localDir")=="/private/tmp");
      }
      CHECK(QSettings().value("sites/Visible/keyFile")=="untouched");
      QSettings snapshot;
      CHECK(snapshot.value("sites/ImportedFTP/folder")=="Clients" && snapshot.value("sites/ImportedFTP/tls").toBool());
      CHECK(snapshot.value("sites/Remote Site/port")==2233 && snapshot.value("sites/Remote Site/user")=="alice");
      CHECK(snapshot.value("sites/Cloud/protocol")==3 && snapshot.value("sites/Cloud/tls").toBool());
      CHECK(!snapshot.contains("sites/Skipped/host") && !snapshot.contains("sites/Unsupported/host"));
      for (const auto &key:snapshot.allKeys()) CHECK(snapshot.value(key).toString()!="marker" && snapshot.value(key).toString()!="never");
      qInfo("PASS FileZilla, WinSCP, Cyberduck, malformed inputs, no secrets, conflict, skip, cancel, restart");
      for (const auto &key:snapshot.allKeys()) {
        if (!key.startsWith("siteTemplates/") && !key.startsWith("sites/FromTemplate/")) continue;
        const auto value=snapshot.value(key).toString();
        CHECK(value!="keychain:" && value!="untouched" && value!="private" && value!="token-marker");
      }
      select("A/Kunde");
      CHECK(dlg->findChild<QSpinBox*>("loginPort")->value()==2223);
      QTimer::singleShot(0,[] {
        auto *manager=QApplication::activeModalWidget();
        auto *table=manager->findChild<QTableWidget*>();
        CHECK(table && table->item(1,1)->text()=="2223" && table->item(1,2)->text()=="A/Kunde");
        auto *buttons=manager->findChild<QDialogButtonBox*>();
        buttons->button(QDialogButtonBox::Reset)->click();
        CHECK(table->item(1,1)->text()=="2222" && table->item(1,2)->text()=="A");
        buttons->button(QDialogButtonBox::Ok)->click();
      });
      favorite("Folder defaults");
      CHECK(dlg->findChild<QSpinBox*>("loginPort")->value()==2222);
      templates(true);
      select("A/Kunde");
      CHECK(folderDefaults::resolve("A/Kunde").missing);
      bool warned=false;
      for (auto *label:dlg->findChildren<QLabel*>())
        if (label->isVisible() && label->text()==folderDefaults::warning()) warned=true;
      CHECK(warned && snapshot.value("sites/Visible/port")==9922);
      qInfo("PASS folder inheritance, origins, manual overrides, reset, missing template and restart");
      CHECK(snapshot.value("sites/FromTemplate/port")==9922);
      CHECK(snapshot.value("sites/FromTemplate/host")=="copy.invalid");
      CHECK(snapshot.value("sites/FromTemplate/tags").toStringList().contains("Shared"));
      qInfo("PASS templates, collision, copy, rename, no secrets, draft, cancel, restart and deletion");
      qInfo("PASS explicit site edits, repeated selection, mixed protocol rejection, cancel, restart");
      auto *feedback=dlg->findChild<QLabel*>("searchFeedback");
      auto *parent=find("B/Kunde");
      parent->setExpanded(false);
      const int beforeSearch=accesses;
      search->setText("TEST.inValId port:9922 protocol:sftp note:Grüße tag:Shared");
      CHECK(tree->currentItem() && tree->currentItem()->text(0)=="Renamed" && !feedback->isVisible());
      CHECK(!find("Servers/Renamed")->isHidden() && find("Servers/Visible")->isHidden());
      QTest::keyClick(search,Qt::Key_Down);
      CHECK(tree->currentItem()->text(0)=="Renamed");
      search->setText("port:22 tag:Shared");
      CHECK(feedback->text()=="No matching connections" && feedback->isVisible());
      search->setText("port:99220");
      CHECK(feedback->text()=="Invalid search filter" && feedback->isVisible());
      search->setText("token-marker");
      CHECK(feedback->isVisible() && !tree->currentItem());
      search->setText("user:unassigned");
      CHECK(feedback->isVisible());
      QTest::keyClick(search,Qt::Key_Escape);
      CHECK(!parent->isExpanded() && search->text().isEmpty() && beforeSearch==accesses);
      qInfo("PASS intersection, exact port, no secret reads, keyboard and folder state");
      CHECK(find("Servers/Renamed") && !find("Servers/Other") && !find("Servers/NewProfile"));
      select("Servers/Renamed");
      smart(2);
      CHECK(!find("Servers") && find("B/Kunde/Renamed"));
      qInfo("PASS smart folder rules, live preview, rename, restart and non-destructive delete");
      CHECK(find("Recent connections")->child(0)==find("Recent connections/Renamed"));
      select("Recent connections/Renamed");
      favorite("Remove from recent connections");
      CHECK(!find("Recent connections/Renamed") && find("Favorites/Renamed"));
      select("Recent connections/Visible");
      favorite("Clear recent connections");
      CHECK(!find("Recent connections") && find("Favorites/Visible") && recentSites::ids().isEmpty());
      select("Favorites/Renamed");
      qInfo("PASS recent sites limit, deduplication, time, move, rename, removal and restart");
      qInfo("PASS mixed tag assignments, cancel, delete, favorite and restart");
      CHECK(notes->toPlainText() == sample);
      notes->clear();
      save("Renamed", false);
      CHECK(!QSettings().contains("sites/Renamed/note"));
      search->setText("Renamed");
      CHECK(!find("Favorites/Renamed")->isHidden());
      search->clear();
      select("Favorites/Visible");
      find("Favorites/Renamed")->setSelected(true);
      favorite("Remove from Favorites");
      CHECK(!find("Favorites") && find("A/Kunde/Visible") && find("B/Kunde/Renamed"));
    }
    qInfo("PASS color menu, profile, filtered selection, light/dark images%s", reopen ? " after restart" : "");
    dlg->reject();
    return;
  }
  if (multi) {
    const QString hidden = "A/Kunde/Sub/Deep/Hidden", visible = "A/Kunde/Visible";
    const QString neighbour = "A/Kunde Alt/Neighbour", other = "B/Kunde/Other";
    if (!reopen) {
      tree->expandAll();
      auto click = [&](QString path, Qt::KeyboardModifiers mods = Qt::NoModifier,
                       Qt::MouseButton button = Qt::LeftButton) {
        auto * item = find(path);
        CHECK(item);
        tree->scrollToItem(item);
        QTest::mouseClick(tree->viewport(), button, mods, tree->visualItemRect(item).center());
      };
      click(hidden);
      click(other, Qt::ControlModifier);
      CHECK(tree->selectedItems().size() == 2);
      click(other, Qt::ControlModifier);
      CHECK(tree->selectedItems() == QList<QTreeWidgetItem *>{find(hidden)});
      click(hidden);
      click(other, Qt::ShiftModifier);
      CHECK(tree->selectedItems().size() >= 3);
      for (auto * item : tree->selectedItems()) CHECK(!item->data(0, Qt::UserRole).toString().isEmpty());
      click(hidden);
      click(other, Qt::ControlModifier);
      find("A/Kunde")->setExpanded(false);
      CHECK(tree->selectedItems() == QList<QTreeWidgetItem *>{find(other)});
      tree->expandAll();
      click(hidden);
      click(other, Qt::ControlModifier);
      search->setText("Hidden");
      CHECK(tree->selectedItems() == QList<QTreeWidgetItem *>{find(hidden)});
      search->clear();
      tree->expandAll();
      click(hidden);
      click(other, Qt::ControlModifier);
      click(neighbour, Qt::ControlModifier);
      click(hidden, Qt::NoModifier, Qt::RightButton);
      tree->customContextMenuRequested(tree->visualItemRect(find(hidden)).center());
      auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
      CHECK(menu && tree->selectedItems().size() == 3);
      QAction * move = nullptr;
      for (auto * a : menu->actions()) {
        if (a->text().startsWith("&Move")) move = a;
        if (a->text().startsWith("&Rename") || a->text().startsWith("D&uplicate")) CHECK(!a->isEnabled());
      }
      CHECK(move && move->isEnabled());
      menu->close();
      auto drag = [&](QString from, QString to) {
        dlg->activateWindow();
        tree->setFocus();
        QApplication::processEvents();
        auto * view = tree->viewport();
        CHECK(find(from)->isSelected());
        const auto end = tree->visualItemRect(find(to)).center();
        auto * model = tree->model();
        std::unique_ptr<QMimeData> data(model->mimeData(tree->selectionModel()->selectedIndexes()));
        QDragEnterEvent enter(end, Qt::MoveAction, data.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view, &enter);
        CHECK(enter.isAccepted());
        QDropEvent drop(end, Qt::MoveAction, data.get(), Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view, &drop);
        CHECK(drop.isAccepted());
        tree->expandAll();
      };
      for (bool cancel : {true, false}) {
        QTimer::singleShot(0, [cancel] {
          auto * prompt = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
          CHECK(prompt);
          prompt->setTextValue("/A/Kunde Alt");
          if (cancel) prompt->reject(); else prompt->accept();
        });
        move->trigger();
        verify({}, false, !cancel);
      }
      CHECK(accesses == 0);
      tree->expandAll();
      click("A/Kunde Alt/Hidden");
      click("A/Kunde Alt/Other", Qt::ControlModifier);
      drag("A/Kunde Alt/Hidden", "A/Kunde");
      CHECK(find("A/Kunde/Hidden") && find("A/Kunde/Other"));
      click("A/Kunde/Hidden");
      click("A/Kunde/Other", Qt::ControlModifier);
      drag("A/Kunde/Hidden", "New Site");
      CHECK(find("Hidden") && find("Other"));
      click("Hidden");
      click("Other", Qt::ControlModifier);
      drag("Hidden", "A/Kunde Alt");
      verify({}, false, true);
      tree->expandAll();
      click(visible);
      click("Single", Qt::ControlModifier);
      for (int i = 0; i < 4; ++i) {
        bool asked = false;
        dlg->activateWindow();
        tree->setFocus();
        QApplication::processEvents();
        QTimer::singleShot(0, [&] {
          auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
          CHECK(box && box->defaultButton() == box->button(QMessageBox::Cancel));
          for (auto text : {"2 saved sites", "Visible", "Single", "passwords", "sync history"})
            CHECK(box->text().contains(text));
          asked = true;
          if (!i) box->defaultButton()->click();
          else if (i == 1) QTest::keyClick(box, Qt::Key_Escape);
          else if (i == 2) box->close();
          else for (auto * b : box->buttons()) if (box->buttonRole(b) == QMessageBox::DestructiveRole) {
            b->click();
            break;
          }
        });
        if (i == 1) QTest::keyClick(tree, Qt::Key_Backspace, Qt::ShiftModifier);
        else action->trigger();
        CHECK(asked);
        if (i < 3) verify({}, false, true);
      }
    }
    verify({"Single", "Visible"}, false, true);
    CHECK(find("A/Kunde/Sub/Deep") && find("B/Kunde") && !find("Single") && !find(visible));
    CHECK(find("A/Kunde Alt")->childCount() == 3 && find("A/Kunde Alt/Other") && find("A/Kunde Alt/Hidden"));
    qInfo("PASS multi selection, move and delete%s", reopen ? " after restart" : "");
    dlg->reject();
    return;
  }
  if (!reopen) {
    auto * folder = find("A/Kunde");
    CHECK(folder);
    tree->expandAll();
    if (moving) {
      auto chooseStyle = [&](QString path, QString title, QString choice) {
        auto * item = find(path);
        CHECK(item);
        tree->setCurrentItem(item, 0, QItemSelectionModel::ClearAndSelect);
        for (auto *b : dlg->findChildren<QToolButton*>())
          if (b->isVisible() && b->menu() && b->menu()->title()==title)
            for (auto *c : b->menu()->actions()) if (c->text()==choice) {
            CHECK(!c->icon().isNull());
            c->trigger();
            return;
          }
        qFatal("folder style missing");
      };
      chooseStyle("A/Kunde", "Folder Color", "Blue");
      chooseStyle("A/Kunde/Sub", "Folder Symbol", "Star");
      chooseStyle("A/Kunde/Sub", "Folder Color", "Red");
      chooseStyle("A/Kunde/Sub", "Folder Symbol", "Default Folder");
      chooseStyle("A/Kunde/Sub", "Folder Color", "No color");
      CHECK(QSettings().value("folderStyles").toMap().size() == 1);
      chooseStyle("A/Kunde/Sub", "Folder Symbol", "Diamond");
      chooseStyle("A/Kunde/Sub", "Folder Color", "Red");
    }
    folder->setExpanded(false);
    tree->setCurrentItem(folder, 0, QItemSelectionModel::ClearAndSelect);
    CHECK(action->isEnabled());
    tree->customContextMenuRequested(tree->visualItemRect(folder).center());
    auto * menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
    CHECK(menu && menu->actions().contains(action) && action->isEnabled());
    menu->close();
    search->setText("Visible");
    CHECK(find("A/Kunde/Sub/Deep/Hidden")->isHidden());
    tree->setCurrentItem(folder, 0, QItemSelectionModel::ClearAndSelect);
    const auto before = QSettings().value("siteFolders");
    enum Choice { Cancel, Escape, Close, Confirm, Move, Conflict, Root };
    auto attempt = [&](Choice choice, bool branch, bool shortcut = false) {
      if (shortcut) {
        dlg->activateWindow();
        tree->setFocus();
        QApplication::processEvents();
        CHECK(tree->hasFocus());
      }
      bool asked = false;
      QTimer::singleShot(0, [&] {
        auto * box = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        CHECK(box && box->defaultButton() == box->button(QMessageBox::Cancel));
        if (choice == Root) {
          CHECK(box->text().contains("main list"));
        } else if (branch) {
          CHECK(box->text().contains("up to “A”"));
          for (auto text : {"A/Kunde", "Subfolders: 3", "Saved sites: 2", "passwords", "sync history"})
            CHECK(box->text().contains(text));
        }
        asked = true;
        if (choice == Escape) QTest::keyClick(box, Qt::Key_Escape);
        else if (choice == Close) box->close();
        else if (choice == Cancel) box->defaultButton()->click();
        else {
          if (choice == Conflict) QTimer::singleShot(0, [] {
            auto * warning = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
            CHECK(warning && warning->text().contains("A/Sub"));
            warning->accept();
          });
          const QString label = choice != Confirm ? "Move contents up and delete folder" :
                                branch ? "Delete folder and contents" : "Delete";
          for (auto * button : box->buttons())
            if (button->text() == label) {
              button->click();
              return;
            }
          qFatal("Missing delete button");
        }
      });
      CHECK(action->isEnabled());
      if (shortcut) {
        QTest::keyClick(tree, Qt::Key_Backspace, Qt::ShiftModifier);
      } else action->trigger();
      CHECK(asked);
    };
    for (auto choice : {Cancel, Escape, Close}) {
      attempt(choice, true, choice == Escape);
      verify({});
      CHECK(QSettings().value("siteFolders") == before && find("A/Kunde") == folder);
    }
    if (moving) {
      attempt(Conflict, true);
      verify({});
      CHECK(QSettings().value("siteFolders") == before && find("A/Sub"));
      search->clear();
      tree->setCurrentItem(find("A/Sub"), 0, QItemSelectionModel::ClearAndSelect);
      attempt(Confirm, false);
      search->setText("Visible");
      tree->setCurrentItem(find("A/Kunde"), 0, QItemSelectionModel::ClearAndSelect);
      attempt(Move, true);
      CHECK(find("A/Visible") && find("A/Sub/Deep/Hidden") && find("A/Leer") && !find("A/Kunde"));
      tree->setCurrentItem(find("A"), 0, QItemSelectionModel::ClearAndSelect);
      attempt(Root, true);
    } else {
      attempt(Confirm, true);
      verify({"Hidden", "Visible"});
      CHECK(!find("A/Kunde") && !action->isEnabled());
      for (auto path : {"Empty", "Single"}) {
        CHECK(find(path));
        tree->setCurrentItem(find(path), 0, QItemSelectionModel::ClearAndSelect);
        attempt(Confirm, false);
      }
    }
  }
  if (moving) {
    verify({}, true);
    CHECK(find("Visible") && find("Sub/Deep/Hidden") && find("Leer") && !find("A"));
    CHECK(find("Kunde Alt/Neighbour") && find("B/Kunde/Other"));
    CHECK(accesses == 0);
    const auto styles = QSettings().value("folderStyles").toMap();
    CHECK(styles.size() == 1 && styles.value("Sub").toMap().value("symbol") == "diamond");
    tree->expandAll();
    tree->scrollToItem(find("Sub"));
    for (bool dark : {false, true}) {
      auto palette = tree->palette();
      palette.setColor(QPalette::Base, dark ? Qt::black : Qt::white);
      tree->setPalette(palette);
      auto image = tree->viewport()->grab().toImage();
      int red = 0;
      for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x)
          if (image.pixelColor(x, y).name() == "#e64852") ++red;
      CHECK(red >= 10);
    }
    qInfo("PASS conflict, nested and root promotion, no keychain access%s", reopen ? " after restart" : "");
    dlg->reject();
    return;
  }
  verify({"Hidden", "Visible", "Single"});
  CHECK(!find("A/Kunde") && !find("Empty") && !find("Single"));
  CHECK(find("A/Kunde Alt/Neighbour") && find("B/Kunde/Other"));
  CHECK(QSettings().value("siteFolders").toStringList() == QStringList({"A", "A/Kunde Alt", "B/Kunde"}));
  qInfo("PASS %s", reopen ? "reopened profile" : "delete, cancellation, shortcut and mock keychain");
  dlg->reject();
}

// Separate processes share only the temporary INI directory.
static void properties(bool reopen)
{
  auto *d=qobject_cast<QDialog*>(QApplication::activeModalWidget());
  CHECK(d);
  auto *tree=d->findChild<QTreeWidget*>();
  auto *tabs=d->findChild<QTabWidget*>("siteProperties");
  auto *split=d->findChild<QSplitter*>();
  auto *host=d->findChild<QLineEdit*>("loginHost");
  auto *save=d->findChild<QPushButton*>("saveSite");
  auto *manage=d->findChild<QMenu*>("siteManagement");
  auto *search=d->findChild<QLineEdit*>("siteSearch");
  CHECK(tabs && split && host && save && manage && search);
  const auto path=qEnvironmentVariable("TEST_SITE_SHOTS");
  auto shot=[&](QString state) {
    QApplication::processEvents();
    if (!path.isEmpty()) CHECK(d->grab().save(path+"-"+state+".png"));
  };
  auto select=[&](QString name) {
    tree->expandAll();
    const auto rows=tree->findItems(name,Qt::MatchExactly|Qt::MatchRecursive);
    CHECK(!rows.isEmpty());
    tree->setCurrentItem(rows.first(),0,QItemSelectionModel::ClearAndSelect);
    tree->scrollToItem(tree->currentItem());
  };
  auto menu=[&](int count) {
    tree->customContextMenuRequested(tree->visualItemRect(tree->currentItem()).center());
    auto *context=d->findChild<QMenu*>("siteContext");
    CHECK(context && context->isVisible() && context->actions().size()==count);
    for (auto *a:context->actions()) CHECK(!a->menu() && a->isEnabled());
    context->close();
  };
  auto answer=[](QString name) {
    QTimer::singleShot(0,[name] {
      auto *prompt=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
      CHECK(prompt);
      prompt->setTextValue(name);
      prompt->accept();
    });
  };
  CHECK(host->isVisible() && save->isVisible() && !tabs->isTabVisible(4));
  CHECK(manage->actions().at(0)->menu()->actions().size()==5);
  CHECK(manage->actions().at(1)->menu()->actions().size()==2);
  QSettings settings;
  if (reopen) {
    CHECK(d->size()==settings.value("expectedSize").toSize());
    CHECK(split->sizes().first()==settings.value("expectedList").toInt());
  } else {
    CHECK(d->width()<=d->screen()->availableGeometry().width());
    d->resize(760,505);
    QApplication::processEvents();
    split->setSizes({360,360});
    settings.setValue("expectedSize",d->size());
    settings.setValue("expectedList",split->sizes().first());
  }
  const auto width=split->sizes().first();
  CHECK(search->width()==split->widget(0)->width());
  d->activateWindow();
  QApplication::processEvents();
  search->setFocus();
  QTest::keyClick(search,Qt::Key_Tab);
  CHECK(tree->hasFocus());
  shot("new");
  const QString name="Test server for a long name";
  select(name);
  CHECK(host->isVisible() && tabs->isTabVisible(3));
  CHECK(tree->visualItemRect(tree->currentItem()).width()>=tree->fontMetrics().horizontalAdvance(name)+26);
  shot("single");
  menu(5);
  for (int i:{1,2,3,0}) {
    tabs->setCurrentIndex(i);
    shot("tab"+QString::number(i));
    CHECK(width==split->sizes().first());
  }
  select("Empty");
  CHECK(!host->isVisible() && !save->isVisible() && tabs->currentIndex()==4);
  menu(3);
  shot("folder");
  select("Kunde");
  menu(4);
  select(name);
  tree->findItems("Visible",Qt::MatchRecursive|Qt::MatchExactly).first()->setSelected(true);
  CHECK(!tabs->isTabVisible(0) && !tabs->isTabVisible(3) && !save->isVisible());
  CHECK(tabs->isTabVisible(1) && tabs->isTabVisible(2));
  shot("multi");
  menu(3);
  CHECK(width==split->sizes().first());
  select("Visible");
  select(name);
  CHECK(host->isVisible());
  auto *notes=d->findChild<QPlainTextEdit*>("siteNotes");
  auto decide=[](QMessageBox::StandardButton choice) {
    QTimer::singleShot(0,[choice] {
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      CHECK(box && box->button(choice));
      if (choice==QMessageBox::Save) QTimer::singleShot(0,[]{
        auto *prompt=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        CHECK(prompt);
        prompt->accept();
      });
      box->button(choice)->click();
    });
  };
  if (!reopen) {
    tabs->setCurrentIndex(2);
    notes->insertPlainText("saved note");
    tabs->setCurrentIndex(0);
    CHECK(notes->toPlainText()=="saved note");
    decide(QMessageBox::Cancel);
    select("Visible");
    CHECK(tree->currentItem()->text(0)==name && notes->toPlainText()=="saved note");
    CHECK(!settings.contains("sites/"+name+"/note"));
    decide(QMessageBox::Save);
    select("Visible");
    QApplication::processEvents();
    CHECK(settings.value("sites/"+name+"/note")=="saved note");
    host->setText("discard.invalid");
    decide(QMessageBox::Discard);
    select(name);
    CHECK(settings.value("sites/Visible/host")=="test.invalid");
    tree->setCurrentItem(tree->topLevelItem(0),0,QItemSelectionModel::ClearAndSelect);
    answer("RootFolder");
    d->findChild<QAction*>("createFolder")->trigger();
    CHECK(settings.value("siteFolders").toStringList().contains("RootFolder"));
    select(name);
    answer("Duplicated");
    d->findChild<QAction*>("duplicateSite")->trigger();
    CHECK(settings.value("sites/Duplicated/host")=="sample.invalid");
  } else CHECK(notes->toPlainText()=="saved note");
  auto *proto=d->findChild<QComboBox*>("loginProtocol");
  auto *enc=d->findChild<QComboBox*>("loginEncryption");
  auto *key=d->findChild<QLineEdit*>("loginKey");
  auto *token=d->findChild<QLineEdit*>("s3Token");
  for (int i=0;i<9;++i) {
    QString site="protocol"+QString::number(i);
    select(site);
    CHECK(host->isVisible() && host->text()=="sample.invalid");
    const int pr=i<2?i:i<5?2:i<7?3:4;
    CHECK(proto->currentIndex()==pr && key->isVisible()==(i<2));
    CHECK(enc->isVisible()==(i>=2) && enc->currentIndex()==(i<2?0:i<5?i-2:(i-5)%2));
    CHECK(token->isVisible()==(i>=7) && token->text().isEmpty());
    if (i>=7) {
      CHECK(d->findChild<QLineEdit*>("s3Region")->text()=="eu-west-1");
      CHECK(d->findChild<QComboBox*>("s3Style")->currentIndex()==1);
      if (!reopen) token->setText("temporary-marker");
      shot("s3");
    }
    if (!reopen) {
      tabs->setCurrentIndex(1);
      d->findChild<QComboBox*>("tabColor")->setCurrentIndex(1);
      answer(site);
      save->click();
    }
    engine::ConnectOptions o;
    CHECK(loadSite(site,o) && o.timeout==43 && o.host=="sample.invalid" && o.tabColor=="#e64852");
    CHECK(o.localDir=="/tmp" && o.remoteDir=="/test" && o.proxyHost=="proxy.invalid" && o.proxyMethod==2);
    if (i<2) CHECK(o.keyFile=="/fixture/key" && !o.useAgent && o.tunnel && o.tunnelHost=="jump.invalid");
    if (i>=7) CHECK(o.s3Token.empty() && !settings.contains("sites/"+site+"/s3Token"));
  }
  const auto size=d->size();
  d->resize(d->minimumSizeHint().expandedTo(QSize(600,340)));
  for (QString item:{name,QString("Empty"),tree->topLevelItem(0)->text(0),QString("Visible")}) {
    select(item);
    if (item=="Visible") tree->findItems(name,Qt::MatchRecursive|Qt::MatchExactly).first()->setSelected(true);
    CHECK(!tree->geometry().intersects(search->geometry()));
    CHECK(split->sizes().first()>=160 && split->sizes().last()>=290);
    shot("minimum"+QString::number(tabs->currentIndex())+(item==name?"saved":""));
  }
  d->resize(size);
  split->setSizes({width,split->width()-width-split->handleWidth()});
  qInfo("PASS properties, scope, geometry, protocols, dirty selection and restart=%d",int(reopen));
  if (!reopen) d->findChild<QPushButton*>("closeLogin")->click();
  else {
    select(name);
    tree->findItems("Visible",Qt::MatchRecursive|Qt::MatchExactly).first()->setSelected(true);
    d->findChild<QPushButton*>("loginAction")->click();
  }
}

#include "site_switch.h"
#include "site_fields.h"

int main(int argc, char ** argv)
{
  if (!qEnvironmentVariableIsSet("TEST_SITE_VM")) qputenv("QT_QPA_PLATFORM", "offscreen");
  qunsetenv("WINSCP_LOGIN_SELECT_SITE");
  qunsetenv("WINSCP_LOGIN_SAVE_AS");
  QApplication app(argc, argv);
  QTemporaryDir temp;
  CHECK(temp.isValid());
  multi = qEnvironmentVariableIsSet("TEST_MULTI");
  moving = !multi && qEnvironmentVariableIsSet("TEST_PROMOTE");
  const bool reopen = argc == 2;
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, reopen ? argv[1] : temp.path());
  app.setOrganizationName("DeleteTest");
  if (!reopen) {
    QSettings s;
    s.setValue("siteFolders", QStringList{"A", "A/Kunde", "A/Kunde/Sub/Deep", "A/Kunde/Leer",
                                         "A/Kunde Alt", "B/Kunde", "Empty"});
    if (moving) s.setValue("siteFolders", s.value("siteFolders").toStringList() << "A/Sub");
    for (auto it = sites.begin(); it != sites.end(); ++it) {
      const auto name = it.key();
      const auto id = QUuid::createUuid().toString();
      s.setValue("ids/" + name, id);
      s.setValue("sites/" + name + "/siteId", id);
      s.setValue("sites/" + name + "/host", "test.invalid");
      s.setValue("sites/" + name + "/folder", it.value());
      s.setValue("sync/sites/" + id + "/history", true);
      for (QString key : {"pass", "proxyPass", "tunnelPass"})
        s.setValue("sites/" + name + "/" + key, "keychain:");
      for (QString service : {"FreeSCP", "FreeSCP proxy", "FreeSCP tunnel"})
        s.setValue("mock/" + name + "/" + service + " [DeleteTest]", true);
    }
  }
  if (qEnvironmentVariableIsSet("TEST_FIELDS")) {
    Appearance appearance;
    appearance.save(qgetenv("TEST_FIELDS")=="dark"?Appearance::Dark:Appearance::Light);
    QTimer::singleShot(80,[]{fieldChecks(false);});
    showLoginDialog(nullptr);
    engine::ConnectOptions o;
    o.protocol=engine::Protocol::Sftp;o.proxyMethod=2;o.tunnel=true;
    QTimer::singleShot(80,[]{fieldChecks(true);});
    testAdvancedTime(nullptr,o);
    o.protocol=engine::Protocol::Ftp;o.tunnel=false;
    QTimer::singleShot(80,[]{fieldChecks(true);});
    testAdvancedTime(nullptr,o);
    qInfo()<<"PASS fields"<<QApplication::platformName()<<qgetenv("TEST_FIELDS");
    return 0;
  }
  if (qEnvironmentVariableIsSet("TEST_SWITCH")) {
    AppCatalog catalog;
    bool german=qEnvironmentVariable("FREESCP_LANGUAGE")=="de";
    if (german) CHECK(FscText::install(catalog));
    QTimer::singleShot(60,[=]{checkSwitch(german);});
    showLoginDialog(nullptr);
    return 0;
  }
  if (qEnvironmentVariableIsSet("TEST_PROPERTIES")) {
    AppCatalog catalog;
    if (qEnvironmentVariable("FREESCP_LANGUAGE")=="de") CHECK(FscText::install(catalog));
    auto font=app.font();
    font.setPointSize(qEnvironmentVariableIntValue("TEST_SITE_FONT"));
    app.setFont(font);
    if (!reopen) {
      QSettings settings;
      settings.setValue("loginLayout/list",-50);
      settings.setValue("loginLayout/width",999999);
      settings.setValue("loginLayout/height","invalid");
      engine::ConnectOptions o;
      o.host="sample.invalid";
      CHECK(saveSite("Test server for a long name",o));
      for (int i=0;i<9;++i) {
        using P=engine::Protocol;
        o.protocol=i==0?P::Sftp:i==1?P::Scp:i<5?P::Ftp:i<7?P::WebDav:P::S3;
        o.tls=i==3 || i==4 || i==6 || i==8;
        o.ftpExplicitTls=i!=4;
        o.keyFile=i<2?"/fixture/key":"";
        o.tunnel=i<2;
        o.tunnelHost="jump.invalid";
        o.useAgent=false;
        o.timeout=43;
        o.proxyHost="proxy.invalid";
        o.proxyMethod=2;
        o.proxyPort=1080;
        o.localDir="/tmp";
        o.remoteDir="/test";
        o.s3Region="eu-west-1";
        o.s3Virtual=true;
        CHECK(saveSite("protocol"+QString::number(i),o));
      }
    }
    QTimer::singleShot(0,[&]{properties(reopen);});
    auto result=showLoginDialog(nullptr);
    if (reopen) CHECK(result.ok && result.sites.size()==2);
    else CHECK(!result.ok && QProcess::execute(app.applicationFilePath(), {temp.path()})==0);
    if (reopen) for (int step=0;step<4;++step) {
      QTimer::singleShot(0,[step] {
        auto *d=QApplication::activeModalWidget();
        auto *tree=d->findChild<QTreeWidget*>();
        auto *split=d->findChild<QSplitter*>();
        CHECK(split->sizes().first()==QSettings().value("loginLayout/list").toInt());
        tree->expandAll();
        auto *item=tree->findItems(step==3?"A":"protocol0",Qt::MatchRecursive|Qt::MatchExactly).first();
        tree->setCurrentItem(item,0,QItemSelectionModel::ClearAndSelect);
        tree->scrollToItem(item);
        if (step==0) QTest::keyClick(tree,Qt::Key_Return);
        if (step==1) {
          auto pos=tree->visualItemRect(item).center();
          QTest::mouseClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,pos);
          QTest::mouseDClick(tree->viewport(),Qt::LeftButton,Qt::NoModifier,pos);
        }
        if (step==2) QTest::keyClick(tree,Qt::Key_Escape);
        if (step==3) {
          tree->customContextMenuRequested(tree->visualItemRect(item).center());
          auto *menu=d->findChild<QMenu*>("siteContext");
          menu->close();
          menu->actions().first()->trigger();
        }
      });
      const auto opened=showLoginDialog(nullptr,nullptr,{{"test","connected"}});
      CHECK(opened.ok==(step!=2));
      if (step==3) CHECK(opened.sites.contains("Visible") && !opened.sites.contains("Other"));
    }
    return 0;
  }
  bool tested = false;
  QTimer::singleShot(0, [&] { exercise(reopen); tested = true; });
  showLoginDialog(nullptr);
  CHECK(tested);
  if (!reopen) {
    CHECK(QProcess::execute(app.applicationFilePath(), {temp.path()}) == 0);
    if (!moving && !multi && !qEnvironmentVariableIsSet("TEST_COLORS")) {
      qputenv("TEST_COLORS", "1");
      CHECK(QProcess::execute(app.applicationFilePath(), QStringList{}) == 0);
      qunsetenv("TEST_COLORS");
      qputenv("TEST_MULTI", "1");
      CHECK(QProcess::execute(app.applicationFilePath(), QStringList{}) == 0);
      qunsetenv("TEST_MULTI");
      qputenv("TEST_PROMOTE", "1");
      CHECK(QProcess::execute(app.applicationFilePath(), QStringList{}) == 0);
    }
  }
}
