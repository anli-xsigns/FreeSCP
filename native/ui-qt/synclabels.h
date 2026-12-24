#pragma once
#include "syncitem.h"

namespace directorySync {
inline const char * actionLabel(Action action, bool local)
{
  switch (action) {
    case Action::CopyRight: return local ? "Left → Right" : "Upload";
    case Action::CopyLeft: return local ? "Right → Left" : "Download";
    case Action::DeleteRight: return local ? "Delete right" : "Delete remote";
    case Action::DeleteLeft: return local ? "Delete left" : "Delete local";
    default: return "?";
  }
}
}
