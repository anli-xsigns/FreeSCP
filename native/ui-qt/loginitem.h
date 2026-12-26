#pragma once
#include "macservices.h"
#include "translations.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QVBoxLayout>

namespace macServices {
inline void loginDialog(QWidget *parent,std::function<LoginStatus()> getStatus=loginStatus,
                        std::function<bool(bool)> apply=setLoginEnabled) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Start at login"));
  QVBoxLayout layout(&dialog);
  QLabel status;
  status.setWordWrap(true);
  status.setMinimumWidth(410);
  layout.addWidget(&status);
  QCheckBox minimize(FscText::tr("Start minimized, including when opened manually"));
  minimize.setChecked(QSettings().value("menu/startMinimized",false).toBool());
  layout.addWidget(&minimize);
  status.setObjectName("loginStatus");
  QPushButton enable(FscText::tr("Enable login item")),disable(FscText::tr("Disable login item"));
  enable.setObjectName("loginEnable");
  disable.setObjectName("loginDisable");
  enable.setAutoDefault(false);
  disable.setAutoDefault(false);
  auto *line=new QHBoxLayout;
  layout.addLayout(line);
  line->addWidget(&enable);
  line->addWidget(&disable);
  QDialogButtonBox close(QDialogButtonBox::Close);
  layout.addWidget(&close);
  QObject::connect(&close,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  auto refresh=[&] {
    const auto state=getStatus();
    enable.setEnabled(state==LoginStatus::Off);
    disable.setEnabled(state==LoginStatus::On || state==LoginStatus::Approval);
    switch (state) {
      case LoginStatus::On: status.setText(FscText::tr("FreeSCP starts at login.")); break;
      case LoginStatus::Off: status.setText(FscText::tr("FreeSCP does not start at login.")); break;
      case LoginStatus::Approval: status.setText(FscText::tr("Disabled or awaiting approval in System Settings → Login Items.")); break;
      default: status.setText(FscText::tr("Install FreeSCP in Applications on macOS 13 or later to use login items."));
    }
  };
  auto update=[&](bool value){
    if (!apply(value))
      QMessageBox::warning(&dialog,dialog.windowTitle(),FscText::tr("macOS could not change the login item."));
    refresh();
  };
  QObject::connect(&enable,&QPushButton::clicked,&dialog,[&]{update(true);});
  QObject::connect(&disable,&QPushButton::clicked,&dialog,[&]{update(false);});
  QObject::connect(&minimize,&QCheckBox::toggled,&dialog,[](bool on){QSettings s; s.setValue("menu/startMinimized",on); s.sync();});
  QTimer timer;
  QObject::connect(&timer,&QTimer::timeout,&dialog,refresh);
  refresh();
  timer.start(2000);
  dialog.exec();
}
}
