// Fork release checks and optional signed replacement on clean exit.
#ifndef WINSCP_UIQT_UPDATECHECK_H
#define WINSCP_UIQT_UPDATECHECK_H

#include <functional>
class QWidget;

namespace updates {

bool enabled();                 // Preferences switch (default: on)
void setEnabled(bool on);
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
