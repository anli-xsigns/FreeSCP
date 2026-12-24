#pragma once
#include "historytree.h"

namespace directorySync { class RemoteBackend; }

namespace syncHistory {
QString digest(const fs::path & path);
Tree localTree(const fs::path & root);
Tree remoteTree(const fs::path & root, directorySync::RemoteBackend & backend);
}
