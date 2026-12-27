#pragma once
#include <QSystemTrayIcon>
#include <QApplication>
#include <QMenu>
#include "logindialog.h"
#include <QMainWindow>
#include <QSettings>
#include "translations.h"
#include "workspace.h"
#include "recentsites.h"
#include "queuetotals.h"

// Store only stable profile IDs. Resolve against the saved sites at use time.
namespace macMenu {
class Status {
  QMenu menu,dock;
  QSystemTrayIcon item;
  QAction *status=nullptr;
public:
  static bool enabled() { return QSettings().value("menu/enabled",false).toBool(); }
  void enable(bool on) {
    QSettings().setValue("menu/enabled",on);
    item.setVisible(on);
  }
  using Run=std::function<void()>;
  using Open=std::function<void(QString)>;
  void setup(QMainWindow &window,QIcon icon,Run login,Run newWindow,Open site,Open layout,Run queue,
             QAction *pause,QAction *resume,Run settings,Run quit) {
    item.setIcon(icon);
    item.setToolTip("FreeSCP");
    item.setContextMenu(&menu);
    auto present=[&window](Run run) {
      return [&window,run] {
        if (auto modal=QApplication::activeModalWidget()) {
          modal->raise();
          modal->activateWindow();
          return;
        }
        if (window.isMinimized()) window.showNormal();
        window.show();
        window.raise();
        window.activateWindow();
        run();
      };
    };
    status=menu.addAction("FreeSCP");
    status->setEnabled(false);
    auto destinations=[&](QMenu &target) {
      target.addAction(FscText::tr("Show FreeSCP"),present([]{}));
      target.addAction(FscText::tr("New connection…"),present(login));
      auto *favorites=target.addMenu(FscText::tr("Favorites"));
      auto *recent=target.addMenu(FscText::tr("Recent connections"));
      auto *layouts=target.addMenu(FscText::tr("Workspaces"));
      QObject::connect(&target,&QMenu::aboutToShow,&target,[=] {
        QSettings s;
        for (auto m:{favorites,recent,layouts}) m->clear();
        if (engine::credentialsLocked) {
          for (auto m:{favorites,recent,layouts}) m->menuAction()->setVisible(false);
          return;
        }
        const auto add=[&](QMenu *m,QString title,QString key,Open open) {
          if (title.isEmpty() || key.isEmpty()) return;
          title.replace('\t',' ').replace('\n',' ').replace('&',"&&");
          m->addAction(title,present([key,open]{open(key);}));
        };
        for (const auto &name:savedSiteNames()) {
          const auto key="sites/"+name+"/";
          if (!s.value(key+"favorite").toBool()) continue;
          const auto folder=s.value(key+"folder").toString();
          add(favorites,folder.isEmpty()?name:folder+" / "+name,s.value(key+"siteId").toString(),site);
        }
        for (const auto &id:recentSites::ids())
          add(recent,workspace::profileName(id),id,site);
        for (const auto &name:workspace::names()) add(layouts,name,name,layout);
        for (auto m:{favorites,recent,layouts}) m->menuAction()->setVisible(!m->isEmpty());
      });
      target.addSeparator();
      target.addAction(FscText::tr("Transfer queue"),present(queue));
    };
    destinations(menu);
    auto create=dock.addAction(FscText::tr("New Window"),present(newWindow));
    create->setObjectName("dockNewWindow");
    window.addAction(create);
    destinations(dock);
    dock.setAsDockMenu();
    menu.addAction(pause);
    menu.addAction(resume);
    menu.addSeparator();
    auto *pref=menu.addAction(FscText::tr("Preferences…"),present(settings));
    pref->setMenuRole(QAction::NoRole);
    auto *exit=menu.addAction(FscText::tr("Quit FreeSCP"),quit);
    exit->setMenuRole(QAction::NoRole);
    item.setVisible(enabled());
  }
  void update(const transfer::Totals &totals,bool paused,bool failed) {
    if (!status) return;
    QString text="FreeSCP";
    if (!totals.empty()) text+=totals.percent()<0 ? QStringLiteral(" · …") : QString(" · %1%").arg(totals.percent());
    if (paused) text+=" · "+FscText::tr("Paused");
    if (failed) text+=" · "+FscText::tr("Failed");
    if (status->text()==text) return;
    status->setText(text);
    item.setToolTip(text);
  }
};
}
