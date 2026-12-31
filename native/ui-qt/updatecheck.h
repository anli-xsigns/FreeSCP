// Fork release checks and optional signed replacement on clean exit.
#ifndef WINSCP_UIQT_UPDATECHECK_H
#define WINSCP_UIQT_UPDATECHECK_H

#include <functional>
#include <QJsonArray>
class QWidget;

namespace updates {
inline bool safeToInstall(int exitCode,bool clean,bool idle) {
  return exitCode==0 && clean && idle;
}
inline bool eligibleInstall(bool portable,bool approved,bool userInstall) {
  return !portable && approved && userInstall;
}
inline bool permitted(bool automaticRequest,bool checksEnabled,bool optedIn) {
  return !automaticRequest || (checksEnabled && optedIn);
}
#ifdef FREESCP_SYNC_TEST
void fixtureCatalog(QJsonArray entries);
#endif

bool enabled();                 // Preferences switch (default: on)
void setEnabled(bool on);
void history(QWidget *parent,bool upcoming=false);
bool supported();
bool automatic();
void setAutomatic(bool on);
void applyOnExit();
void setQuitHandler(std::function<void()> quit);

// automatic (manual == false): only if enabled and not already checked in the last 24 hours; says
// nothing unless a newer version exists. manual: always asks and always answers.
void check(QWidget * parent, bool manual);

}

#endif
