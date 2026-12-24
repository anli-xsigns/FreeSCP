#pragma once
#include "historytree.h"
#include "syncexclusions.h"
#include <QJsonObject>
#include <vector>

// Last successful common state. Only fingerprints are persisted, never file contents.
namespace syncHistory {
struct Removal {
  fs::path name;
  int side;
  int index;
  bool directory = false;
};

class History {
  Tree trees[2];
  QJsonObject previous;
  directorySync::Exclusions exclusions;
  std::map<fs::path, Listing> cache[2];

  const Listing & list(int side, const fs::path & parent);

  static QString id(const fs::path & name);
  static QString stamp(const File & f);

  void collect(const fs::path & parent, QJsonObject & result);

  bool matchesFile(const Removal & r, const File & file);

  bool unchanged(const Removal & r);

  struct FolderPlan {
    Removal root;
    std::vector<Removal> entries;
    QJsonObject retained;
  };
  std::vector<FolderPlan> folders;
  std::vector<Removal> removals;

  void verifyFolders();
  // Build a private plan first. A single conflict invalidates the entire missing tree.
  bool inspect(const Removal & dir, FolderPlan & plan);

public:
  History(Tree left, Tree right, const QStringList & masks, const QByteArray & data);

  bool propose(const Removal & r);
  std::vector<Removal> folderEntries() const
  {
    std::vector<Removal> result;
    for (const auto & p : folders) result.insert(result.end(), p.entries.begin(), p.entries.end());
    return result;
  }
  size_t deletionCount() const;
  bool hasFolders() const { return !folders.empty(); }
  void applyFolders();
  void verify();
  QByteArray snapshot();
};
}
