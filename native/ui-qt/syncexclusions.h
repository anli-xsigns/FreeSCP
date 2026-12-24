#pragma once
#include <QFile>
#include <QRegularExpression>
#include <QStringList>
#include <filesystem>
#include <stdexcept>

namespace directorySync {
struct Exclusions {
  QList<QRegularExpression> names, folders;
  explicit Exclusions(const QStringList & masks = {})
  {
    for (QString mask : masks) {
      const bool folder = mask.endsWith('/');
      if (folder) mask.chop(1);
      QRegularExpression re(QRegularExpression::wildcardToRegularExpression(mask),
                            QRegularExpression::CaseInsensitiveOption);
      if (!re.isValid()) throw std::runtime_error("Invalid exclusion pattern.");
      (folder ? folders : names).append(re);
    }
  }
  bool matches(const std::filesystem::path & path, bool dir) const
  {
    if (names.isEmpty() && (!dir || folders.isEmpty())) return false;
    const auto name = QFile::decodeName(path.filename().c_str());
    for (const auto & re : names) if (re.match(name).hasMatch()) return true;
    if (dir) for (const auto & re : folders) if (re.match(name).hasMatch()) return true;
    return false;
  }
};
} // namespace directorySync
