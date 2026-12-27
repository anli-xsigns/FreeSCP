#pragma once
#include "production.h"
#include "screenlock.h"
#include "secrets.h"
#include "translations.h"
#include "uicommon.h"
#include <QElapsedTimer>
#include <QFormLayout>
#include <QDialogButtonBox>
#include <QStatusBar>
#include <QInputDialog>
#include <QSpinBox>
#include <QSettings>
#include <QPushButton>
#include <QCheckBox>
#include <QTimer>
#include <QMessageBox>

class CredentialLock final: public QObject {
  QElapsedTimer idle;
  QTimer timer;
  QPushButton *unlock;
  int minutes=0;
  bool screen=false;
#ifdef Q_OS_LINUX
  ScreenLock watcher;
#endif
  void reload() {
    QSettings s;
    minutes=qBound(0,s.value("security/idleMinutes").toInt(),1440);
    screen=s.value("security/screenLock").toBool();
    idle.start();
  }
  void expire() {
    production::revoke();
    secrets::expire();
    unlock->show();
    idle.restart();
  }
  bool eventFilter(QObject *,QEvent *e) override {
    if (e->spontaneous() && (e->type()==QEvent::KeyPress || e->type()==QEvent::MouseButtonPress ||
        e->type()==QEvent::Wheel || e->type()==QEvent::TouchBegin || e->type()==QEvent::MouseMove)) {
      check(idle.elapsed());
      idle.restart();
    }
    return false;
  }
public:
  void check(qint64 elapsed) {
    if (minutes && elapsed>=minutes*60000LL && !engine::credentialsLocked) expire();
  }
  void screenLocked() { production::revoke(); if (screen) expire(); }
  explicit CredentialLock(QStatusBar *bar) {
    reload();
    unlock=new QPushButton(FscText::tr("Unlock passwords • Reconnect and schedules paused"));
    bar->addPermanentWidget(unlock);
    unlock->hide();
    if (QSettings().value("security/locked").toBool()) expire();
    connect(unlock,&QPushButton::clicked,this,[this]{
      if (engine::insideEngine()) return;
      bool ok=false;
      const auto value=QInputDialog::getText(unlock,FscText::tr("Unlock saved passwords"),
        secrets::masterEnabled()?FscText::tr("Master password"):FscText::tr("FreeSCP lock password"),
        QLineEdit::Password,{},&ok);
      if (!ok) return;
      if (!secrets::resume(value)) {
        QMessageBox::warning(unlock,FscText::tr("Saved passwords"),FscText::tr("Passwords remain locked."));
        return;
      }
      idle.restart();
      unlock->hide();
    });
    qApp->installEventFilter(this);
    connect(&timer,&QTimer::timeout,this,[this]{ check(idle.elapsed()); });
    timer.start(1000);
#ifdef Q_OS_MACOS
    watchScreenLock(this,[this]{screenLocked();});
#elif defined(Q_OS_LINUX)
    watcher.notify=[this]{screenLocked();};
    watcher.watch();
#endif
  }
  void configure(QWidget *parent) {
    if (engine::credentialsLocked) return;
    QDialog d(parent);
    d.setWindowTitle(FscText::tr("Automatic password lock"));
    QFormLayout form(&d);
    QSpinBox interval;
    interval.setRange(0,1440);
    interval.setSpecialValueText(FscText::tr("Off"));
    interval.setValue(minutes);
    form.addRow(FscText::tr("Minutes without input in FreeSCP"),&interval);
    QCheckBox onLock(FscText::tr("Lock when the screen locks"));
    onLock.setChecked(screen);
    form.addRow(&onLock);
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    form.addRow(&buttons);
    connect(&buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
    connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if (!d.exec() || engine::credentialsLocked) return;
    QSettings s;
    const bool enabled=interval.value() || onLock.isChecked();
    if (enabled && !secrets::masterEnabled() && !s.contains("security/idleVerifier")) {
      const auto first=QInputDialog::getText(parent,d.windowTitle(),
        FscText::tr("Set a FreeSCP lock password for system storage (at least 12 characters)"),QLineEdit::Password);
      if (first.isEmpty()) return;
      if (first.size()<12 || first!=QInputDialog::getText(parent,d.windowTitle(),
          FscText::tr("Repeat lock password"),QLineEdit::Password)) {
        QMessageBox::warning(parent,d.windowTitle(),FscText::tr("Check password length and confirmation."));
        return;
      }
      if (engine::credentialsLocked) return;
      const auto verifier=engine::masterVerifier(s8(first));
      if (verifier.empty()) return;
      s.setValue("security/idleVerifier",u8(verifier));
    } else if (!enabled || secrets::masterEnabled()) s.remove("security/idleVerifier");
    s.setValue("security/idleMinutes",interval.value());
    s.setValue("security/screenLock",onLock.isChecked());
    reload();
  }
};
