#include "syncoptions.h"
#include <QRegularExpression>

namespace directorySync {
bool Options::setExclusions(const QString & text)
{
  static const QRegularExpression invalid(R"([\\|<>\[\]\r\n])");
  QStringList parsed;
  for (QString mask : text.split(';')) {
    mask = mask.trimmed();
    if (mask.isEmpty()) continue;
    const auto name = mask.endsWith('/') ? mask.chopped(1) : mask;
    if (name.isEmpty() || name.contains(invalid)) return false;
    if (name.contains('/')) {
      if (!name.startsWith("./")) return false;
      const auto parts=name.mid(2).split('/');
      for (int i=0;i<parts.size();++i) {
        const auto &part=parts[i];
        if (part.isEmpty() || part=="." || part==".." || part!=part.trimmed()) return false;
        if (i+1<parts.size() && (part.contains('*') || part.contains('?'))) return false;
      }
    }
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
