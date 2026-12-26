#pragma once
#include "../translations.h"

namespace notices::text {
inline QString menu() { return FscText::tr("Transfer Notifications…"); }
inline QString title() { return FscText::tr("Transfer Notifications"); }
inline QString background() { return FscText::tr("Notify me when FreeSCP is in the background"); }
inline QString success() { return FscText::tr("Successful transfers"); }
inline QString failure() { return FscText::tr("Failed or incomplete transfers"); }
inline QString checking() { return FscText::tr("Checking macOS notification settings…"); }
inline QString undecided() { return FscText::tr("Enable a notification above to request permission from macOS."); }
inline QString denied() { return FscText::tr("Blocked by macOS. Allow FreeSCP in System Settings → Notifications."); }
inline QString quiet() { return FscText::tr("Alerts are off. Check FreeSCP in System Settings → Notifications."); }
inline QString allowed() { return FscText::tr("macOS allows alerts. Focus may silence them."); }
inline QString unavailable() { return FscText::tr("Notifications unavailable. Open the signed FreeSCP app to try again."); }
inline QString errorTest() { return FscText::tr("Error test: switch to another app within 15 seconds."); }
inline QString successTest() { return FscText::tr("Success test: switch to another app within 15 seconds."); }
inline QString attention() { return FscText::tr("Transfers need attention"); }
inline QString complete() { return FscText::tr("Transfers complete"); }
inline QString summary() { return FscText::tr("Completed: %1 · Failed or incomplete: %2 · Skipped: %3 · Cancelled: %4"); }
}
