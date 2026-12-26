#pragma once
#include "translations.h"
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <functional>

namespace eventSounds {
enum Event { Success,Failure,Change };
inline QString key(int event) {
  return QStringList{"sounds/success","sounds/failure","sounds/change"}.value(event);
}
inline bool play(int tone) {
#ifdef Q_OS_MACOS
  const QString player="/usr/bin/afplay";
  const QStringList paths{"","/System/Library/Sounds/Glass.aiff","/System/Library/Sounds/Basso.aiff"};
#else
  const QString player="/usr/bin/paplay";
  const QStringList paths{"","/usr/share/sounds/freedesktop/stereo/complete.oga","/usr/share/sounds/freedesktop/stereo/dialog-warning.oga"};
#endif
  const auto path=paths.value(tone);
  return !path.isEmpty() && QFileInfo(path).isFile() && QFileInfo(player).isExecutable()
    && QProcess::startDetached(player,QStringList{path});
}
struct Player {
  std::function<bool(int)> output=play;
  QElapsedTimer timer;
  qint64 next[3]{};
  Player(){timer.start();}
  bool preview(int tone) {return tone>0 && tone<=2 && output(tone);}
  void signal(Event event,qint64 now=-1) {
    if (now<0) now=timer.elapsed();
    const int tone=QSettings().value(key(event),0).toInt();
    if (!tone || now<next[event]) return;
    next[event]=now+3000;
    preview(tone);
  }
  void settings(QWidget *parent) {
    QDialog d(parent);
    d.setWindowTitle(FscText::tr("Event sounds"));
    QFormLayout layout(&d);
    const QStringList labels{FscText::tr("Completion"),FscText::tr("Error"),FscText::tr("Watched changes")};
    QComboBox choices[3];
    for (int i=0;i<3;++i) {
      auto *choice=&choices[i];
      choice->addItems({FscText::tr("Silent"),FscText::tr("Chime"),FscText::tr("Warning")});
      choice->setCurrentIndex(QSettings().value(key(i),0).toInt());
      auto *line=new QHBoxLayout;
      line->addWidget(choice);
      auto *test=new QPushButton(FscText::tr("Preview"));
      line->addWidget(test);
      QObject::connect(test,&QPushButton::clicked,&d,[this,choice]{preview(choice->currentIndex());});
      layout.addRow(labels[i],line);
    }
    layout.addRow(new QLabel(FscText::tr("At most one sound per event type every three seconds.")));
    QDialogButtonBox buttons(QDialogButtonBox::Ok|QDialogButtonBox::Cancel);
    layout.addRow(&buttons);
    QObject::connect(&buttons,&QDialogButtonBox::accepted,&d,&QDialog::accept);
    QObject::connect(&buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    if (d.exec()) for (int i=0;i<3;++i) QSettings().setValue(key(i),qMax(0,choices[i].currentIndex()));
  }
};
}
