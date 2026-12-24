#pragma once
#include "syncbackend.h"
#include <memory>

namespace directorySync {
std::unique_ptr<RemoteBackend> engineBackend(const QString & pairKey);
}
