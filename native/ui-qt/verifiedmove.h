#pragma once
#include "transferjob.h"
#include "transfermetadata.h"
#include <QCryptographicHash>
#include <QDirIterator>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopeGuard>

namespace transfer {
// A pending receipt is evidence only. It never authorizes a background delete.
class VerifiedMove {
  using Tree = QMap<QString, QByteArray>;
  QString directory;
  static QByteArray digest(const QString & path) {
    QFile file(path);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !hash.addData(&file) || file.error() != QFile::NoError) return {};
    return hash.result().toHex();
  }
  static bool safe(const QString & relative) {
    if (relative.isEmpty()) return true;
    for (const auto & name : relative.split('/'))
      if (name.isEmpty() || name == "." || name == ".." || name.contains('\\') ||
          name.contains('\n') || name.contains('\r')) return false;
    return true;
  }
  static QString join(const QString & base, const QString & relative) {
    return relative.isEmpty() ? base : base + "/" + relative;
  }
  static bool select(int id) {
    const int index = engine::sessionIndex(id);
    if (index < 0 || !engine::connectedSession(index)) return false;
    if (engine::activeSessionId() != id) engine::switchSession(index);
    return engine::activeSessionId() == id && engine::remoteConnected() && !engine::sessionLost();
  }
  static bool same(int id, const QString & path, const QByteArray & expected) {
    if (!select(id)) return false;
    std::string error;
    const auto meta = transfer::inspectPath(path, true, error);
    if (!error.empty() || !meta.exists || meta.link || meta.folder != (expected == "dir")) return false;
    if (meta.folder) return true;
    QTemporaryDir temp;
    engine::TransferSettings binary;
    binary.mode = 0;
    binary.resume = 2;
    if (!temp.isValid() || !engine::downloadFromRemote(path.toStdString(),temp.path().toStdString(),
                                                        &error,false,&binary)) return false;
    const auto local = temp.filePath(QFileInfo(path).fileName());
    return !QFileInfo(local).isSymLink() && expected.size() == 64 && digest(local) == expected;
  }
  static bool write(const QString & file, const Tree & tree) {
    QJsonObject object;
    for (auto it = tree.cbegin(); it != tree.cend(); ++it) object[it.key()] = QString::fromLatin1(it.value());
    const auto data = QJsonDocument(object).toJson(QJsonDocument::Compact);
    QSaveFile out(file);
    return out.open(QIODevice::WriteOnly) && out.setPermissions(QFile::ReadOwner | QFile::WriteOwner) &&
           out.write(data) == data.size() && out.commit();
  }
public:
  void open(const QString & dir) {
    if (!dir.isEmpty() && QDir().mkpath(dir + "/pending-moves")) directory = dir + "/pending-moves";
  }
  int pending() const { return directory.isEmpty() ? 0 : QDir(directory).entryList({"*.json"}, QDir::Files).size(); }
  QString receipt(const ServerCopy & route) const {
    if (directory.isEmpty()) return {};
    const auto key = (route.origin + '\n' + route.source + '\n' + route.endpoint + '\n' + route.destination).toUtf8();
    return directory + "/" + QCryptographicHash::hash(key, QCryptographicHash::Sha256).toHex() + ".json";
  }
  bool prepare(const Job & job) const {
    const auto file = job.relay.journal;
    if (file.isEmpty() || QFileInfo::exists(file)) return false;
    Tree tree;
    if (job.folder) {
      tree[{}] = "dir";
      QDirIterator it(job.source, QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot,
                      QDirIterator::Subdirectories);
      while (it.hasNext()) {
        it.next();
        const auto info = it.fileInfo();
        const auto relative = QDir(job.source).relativeFilePath(info.filePath());
        if (!safe(relative) || info.isSymLink() || (!info.isDir() && !info.isFile())) return false;
        tree[relative] = info.isDir() ? QByteArray("dir") : digest(info.filePath());
        if (tree[relative].isEmpty()) return false;
      }
    } else {
      tree[{}] = digest(job.source);
      if (tree.value({}).isEmpty()) return false;
    }
    return write(file,tree);
  }
  bool finish(const Job & job) const {
    const auto & route = job.relay;
    QFile input(route.journal);
    if (route.journal != receipt(route) || !input.open(QIODevice::ReadOnly)) return false;
    const auto data = QJsonDocument::fromJson(input.readAll()).object();
    input.close();
    Tree tree;
    for (auto it = data.constBegin(); it != data.constEnd(); ++it) {
      if (!safe(it.key())) return false;
      tree[it.key()] = it.value().toString().toLatin1();
    }
    if (!tree.contains({}) || (tree.value({}) == "dir") != job.folder) return false;
    for (auto it = tree.cbegin(); it != tree.cend(); ++it) {
      if (it.key().isEmpty()) continue;
      const int slash = it.key().lastIndexOf('/');
      const QString parent = slash < 0 ? QString() : it.key().left(slash);
      if (tree.value(parent) != "dir") return false;
    }
    const int original = engine::activeSession();
    const auto restore = qScopeGuard([&] { if (original >= 0) engine::switchSession(original); });
    auto check = [&](const QString & key) {
      return !job.cancelled->load() && same(route.to, join(route.destination,key), tree.value(key)) &&
             !job.cancelled->load() && same(route.from, join(route.source,key), tree.value(key)) &&
             !job.cancelled->load();
    };
    // Check the full tree before the first removal. Then recheck each leaf
    // immediately before removal and never send a recursive delete.
    const auto keys = tree.keys();
    for (const auto & key : keys) {
      if (!check(key)) return false;
      if (tree.value(key) == "dir") {
        std::string error;
        const auto entries = engine::listRemoteDir(join(route.source,key).toStdString(), &error, true);
        if (!error.empty()) return false;
        for (const auto & e : entries)
          if (!e.isParent && (e.isLink || !tree.contains(key.isEmpty() ? QString::fromStdString(e.name)
                 : key + "/" + QString::fromStdString(e.name)))) return false;
      }
    }
    for (auto it = keys.crbegin(); it != keys.crend(); ++it) {
      if ((keys.size() > 1 && !check(*it)) || job.cancelled->load()) return false;
      const auto path = join(route.source,*it).toStdString();
      const bool folder = tree.value(*it) == "dir";
      std::string error;
      if (folder) {
        const auto entries = engine::listRemoteDir(path, &error, true);
        if (!error.empty() || std::any_of(entries.begin(), entries.end(), [](const auto & e) { return !e.isParent; }))
          return false;
      }
      if (engine::activeSessionId() != route.from || job.cancelled->load() ||
          !engine::syncRemoveEntry(path, folder, error, true)) return false;
      tree.remove(*it);
      if (!tree.isEmpty() && !write(route.journal, tree)) return false;
    }
    return QFile::remove(route.journal);
  }
};
}
