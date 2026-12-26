#pragma once
#include <QFile>
#include <QRegularExpression>
#include <QStringList>
#include <filesystem>
#include <stdexcept>

namespace directorySync {
struct Exclusions {
  struct Rule { QString source; QRegularExpression pattern; bool folder, relative; };
  QList<Rule> rules;
  explicit Exclusions(const QStringList & masks = {})
  {
    for (const auto &source : masks) {
      auto mask=source;
      const bool folder=mask.endsWith('/');
      if (folder) mask.chop(1);
      const bool relative=mask.startsWith("./");
      if (relative) mask.remove(0,2);
      QRegularExpression re(QRegularExpression::wildcardToRegularExpression(mask),
                            QRegularExpression::CaseInsensitiveOption);
      if (!re.isValid()) throw std::runtime_error("Invalid exclusion pattern.");
      rules.append({source,re,folder,relative});
    }
  }
  QString rule(const QString &path, bool dir) const {
    const auto name=path.section('/',-1);
    for (const auto &r : rules)
      if ((!r.folder || dir) && r.pattern.match(r.relative ? path : name).hasMatch()) return r.source;
    return {};
  }
  bool matches(const std::filesystem::path &path, bool dir) const {
    return !rules.isEmpty() && !rule(QFile::decodeName(path.c_str()),dir).isEmpty();
  }
};
} // namespace directorySync
