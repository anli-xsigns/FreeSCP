#include "syncoptions.h"
#include <QRegularExpression>

namespace directorySync {
bool Options::setExclusions(const QString & text)
{
  static const QRegularExpression invalid(R"([/\\|<>\[\]])");
  QStringList parsed;
  for (QString mask : text.split(';')) {
    mask = mask.trimmed();
    if (mask.isEmpty()) continue;
    const auto name = mask.endsWith('/') ? mask.chopped(1) : mask;
    if (name.isEmpty() || name.contains(invalid)) return false;
    parsed << mask;
  }
  exclusions = parsed;
  return true;
}

QString Options::remoteMasks() const
{
  QStringList masks;
  for (const auto & mask : exclusions) {
    masks << mask;
    if (!mask.endsWith('/')) masks << mask + "/";
  }
  return masks.join("; ");
}

} // namespace directorySync
