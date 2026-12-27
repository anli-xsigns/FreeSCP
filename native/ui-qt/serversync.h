#include "deletionreview.h"
#pragma once
#include "writeguard.h"
#include "transfermetadata.h"
#include "synclog.h"
#include "syncfilters.h"
#include "syncexclusions.h"
#include "translations.h"
#include <filesystem>
#include <QSaveFile>
#include <QCheckBox>
#include <QComboBox>
#include <QCryptographicHash>
#include <QDialog>
#include <QDir>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScopeGuard>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QVBoxLayout>

namespace serverSync {
struct Remote { int session; QString label, root, identity, siteId; bool local=false; };
using Tree = QMap<QString,QByteArray>;
enum Action { Ignore, ToRight, ToLeft, DeleteLeft, DeleteRight };
inline int loggedAction(Action a) {
  return a==DeleteLeft ? 4 : a==DeleteRight ? 3 : int(a);
}
struct Change {
  QString path;
  QByteArray values[2];
  Action action = Ignore;
  bool conflict = false;
};

inline QByteArray hash(const QByteArray & data) {
  return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

class Comparison {
  Remote sides[2];
  QString group;
  directorySync::Exclusions exclusions;
  Tree trees[2];
  QSettings settings;
  static QString key(const QString & path) { return QString::fromLatin1(hash(path.toUtf8())); }
  bool select(int i) const {
    if (sides[i].local) return true;
    const auto id = sides[i].session;
    const int index = engine::sessionIndex(id);
    if (index < 0 || !engine::connectedSession(index)) return false;
    if (engine::activeSessionId() != id) engine::switchSession(index);
    return engine::activeSessionId() == id && !engine::sessionLost();
  }
  QString full(int i, const QString & path) const { return QDir(sides[i].root).filePath(path); }
  static bool valid(const QString & name) {
    return !name.isEmpty() && name != "." && name != ".." && !name.contains('/') &&
           !name.contains('\\') && !name.contains('\r') && !name.contains('\n');
  }
  bool read(int i, const QString & path, QByteArray & result, const QString & folder = {}) {
    if (!select(i)) return false;
    QTemporaryDir tmp;
    const QString dir = folder.isEmpty() ? tmp.path() : folder;
    if (dir.isEmpty()) return false;
    std::string error;
    engine::TransferSettings binary;
    binary.resume = 2;
    const auto staged=QDir(dir).filePath(QFileInfo(path).fileName());
    if (sides[i].local) {
      if (!folder.isEmpty() && !QFile::copy(full(i,path),staged)) return false;
    } else if (!engine::downloadFromRemote(full(i,path).toStdString(),dir.toStdString(),&error,false,&binary)) return false;
    QFile file(sides[i].local && folder.isEmpty()?full(i,path):staged);
    QCryptographicHash digest(QCryptographicHash::Sha256);
    if (!file.open(QIODevice::ReadOnly) || !digest.addData(&file) || file.error() != QFile::NoError) return false;
    result = digest.result().toHex();
    return true;
  }
  bool scan(int i, const QString & prefix) {
    if (!select(i) || prefix.count('/') > 128) return false;
    std::string error;
    if (sides[i].local) {
      namespace fs=std::filesystem;
      std::error_code ec;
      fs::directory_iterator it(full(i,prefix).toStdString(),ec);
      for (; !ec && it!=fs::directory_iterator{}; it.increment(ec)) {
        const auto raw=it->path().filename().string();
        const auto name=QString::fromStdString(raw);
        const auto path=prefix+name;
        const auto type=it->symlink_status(ec);
        if (ec || !valid(name) || name.toStdString()!=raw || cancelled()) return false;
        if (!exclusions.rule(path,fs::is_directory(type)).isEmpty()) continue;
        if (fs::is_directory(type)) {
          trees[i][path]="dir";
          if (!scan(i,path+"/")) return false;
        } else if (!fs::is_regular_file(type) || !read(i,path,trees[i][path])) return false;
      }
      return !ec;
    }
    const auto entries = engine::listRemoteDir(full(i,prefix).toStdString(), &error, true);
    if (!error.empty()) return false;
    for (const auto & e : entries) {
      if (e.isParent) continue;
      const auto name = QString::fromStdString(e.name);
      const auto path = prefix + name;
      if (!exclusions.rule(path,e.isDir).isEmpty()) continue;
      if (e.isLink || !valid(name) || trees[i].contains(path) || cancelled()) return false;
      if (e.isDir) {
        trees[i][path] = "dir";
        if (!scan(i,path + "/")) return false;
      } else if (!read(i,path,trees[i][path])) return false;
    }
    return true;
  }
  bool current(int i, const QString & path, const QByteArray & expected, const QString & stage = {}, bool needParent = false) {
    if (!select(i)) return false;
    std::string error;
    QString parent = sides[i].root;
    auto parts = path.split('/');
    parts.removeLast();
    for (const auto & part : parts) {
      parent = QDir(parent).filePath(part);
      const auto entry = transfer::inspectPath(parent,!sides[i].local,error);
      if (!error.empty() || entry.link) return false;
      if (!entry.exists) return expected.isEmpty() && !needParent;
      if (!entry.folder) return false;
    }
    auto meta = transfer::inspectPath(full(i,path),!sides[i].local,error);
    if (!error.empty() || meta.link) return false;
    if (!meta.exists) return expected.isEmpty();
    if (meta.folder) return expected == "dir";
    QByteArray bytes;
    return !expected.isEmpty() && read(i,path,bytes,stage) && bytes == expected;
  }
  void remember(const QString & path, const QByteArray & value) {
    if (value.isEmpty()) settings.remove(group + key(path));
    else settings.setValue(group + key(path),value);
  }
public:
  std::function<bool()> cancelled = [] { return false; };
  QList<Change> changes;
  bool scheduled = false;
  bool readOnly = false;
  QByteArray snapshot() const {
    QCryptographicHash digest(QCryptographicHash::Sha256);
    for (int i:{0,1}) for (auto it=trees[i].cbegin();it!=trees[i].cend();++it)
      digest.addData(QJsonDocument(QJsonArray{i,it.key(),QString::fromLatin1(it.value())}).toJson(QJsonDocument::Compact));
    return digest.result().toHex();
  }
  void saveUnchanged() {
    if (!complete || readOnly) return;
    QSet<QString> present;
    for (const auto &tree:trees) for (auto it=tree.cbegin();it!=tree.cend();++it)
      present.insert(key(it.key()));
    settings.beginGroup(group);
    for (const auto &old:settings.childKeys()) if (!present.contains(old)) settings.remove(old);
    settings.endGroup();
    for (auto it=trees[0].cbegin();it!=trees[0].cend();++it)
      if (it.value()==trees[1].value(it.key())) remember(it.key(),it.value());
  }
  bool complete = false;
  Comparison(Remote a, Remote b) : sides{a,b} {}
  bool compare(int direction, bool remove) {
    directorySync::NamedPair pair{sides[0].root,sides[1].root,
      {sides[0].siteId+"@"+sides[0].identity,sides[1].siteId+"@"+sides[1].identity},{},{},{}};
    pair.options.direction=directorySync::Direction(direction);
    pair.options.deleteOneWay=remove;
    return compare(direction,remove,pair);
  }
  bool compare(int direction, bool remove, const directorySync::NamedPair &pair) {
    sides[0].root=pair.left;
    sides[1].root=pair.right;
    if (!pair.valid()) return false;
    const auto left=QDir::cleanPath(pair.left)+"/", right=QDir::cleanPath(pair.right)+"/";
    if (sides[0].identity==sides[1].identity && (left=="//" || right=="//" ||
        left.startsWith(right,Qt::CaseInsensitive) || right.startsWith(left,Qt::CaseInsensitive))) return false;
    exclusions=directorySync::Exclusions(pair.options.exclusions);
    const auto fingerprint=QJsonDocument(QJsonArray{pair.left,pair.right,pair.scope()}).toJson(QJsonDocument::Compact);
    group="serverSync/"+QString::fromLatin1(hash(fingerprint))+"/";
    if (scheduled) group.prepend("scheduled/");
    complete = false;
    changes.clear();
    for (int i : {0,1}) {
      trees[i].clear();
      if (!scan(i,{})) return false;
    }
    QMap<QString,bool> paths;
    for (const auto & tree : trees) for (const auto & path : tree.keys()) paths[path] = true;
    QList<Change> deletions;
    for (const auto & path : paths.keys()) {
      const auto a = trees[0].value(path), b = trees[1].value(path);
      if (a == b) continue;
      Change c{path,{a,b}};
      const auto base = settings.value(group + key(path)).toByteArray();
      if (!a.isEmpty() && !b.isEmpty() && (a == "dir") != (b == "dir")) c.conflict = true;
      else if (direction == 0) c.action = !a.isEmpty() ? ToRight : remove ? DeleteRight : Ignore;
      else if (direction == 1) c.action = !b.isEmpty() ? ToLeft : remove ? DeleteLeft : Ignore;
      else if (base.isEmpty()) {
        if (a.isEmpty()) c.action = ToLeft;
        else if (b.isEmpty()) c.action = ToRight;
        else c.conflict = true;
      } else if (a == base) c.action = !b.isEmpty() ? ToLeft : remove ? DeleteLeft : Ignore;
      else if (b == base) c.action = !a.isEmpty() ? ToRight : remove ? DeleteRight : Ignore;
      else c.conflict = true;
      if (scheduled && direction!=2 && c.action!=Ignore) {
        const auto &target=direction==0 ? b : a;
        // Never replace a file changed independently, including before the first run.
        if (target!=base) c.conflict=true;
      }
      if (c.action == DeleteLeft || c.action == DeleteRight) deletions.prepend(c);
      else changes.append(c);
    }
    changes.append(deletions);
    complete = true;
    saveUnchanged();
    return true;
  }
  deletionReview::Targets deletions(const QList<int> &selected) const {
    deletionReview::Targets result;
    for (int row:selected) {
      const auto &c=changes[row];
      if (c.action!=DeleteLeft && c.action!=DeleteRight) continue;
      const int side=c.action==DeleteLeft?0:1;
      result.append(deletionReview::Target{full(side,c.path),sides[side].local?0:sides[side].session});
    }
    return result;
  }
  bool apply(const Change & c) {
    if (!complete || c.action == Ignore || cancelled()) return false;
    const bool remove = c.action == DeleteLeft || c.action == DeleteRight;
    const int target = c.action == ToLeft || c.action == DeleteLeft ? 0 : 1;
    const int source = 1-target;
    QTemporaryDir temp;
    if (!temp.isValid() || !current(source,c.path,c.values[source],remove ? QString() : temp.path()) ||
        !current(target,c.path,c.values[target],{},true) || cancelled()) return false;
    std::string error;
    const auto destination = full(target,c.path);
    if (!writeGuard::allow(!sides[target].local,destination.toStdString())) return false;
    if (scheduled && (remove || c.conflict)) return false;
    if (sides[target].local) {
      if (remove) return false;
      if (c.values[source]=="dir") {
        if (!QDir().mkdir(destination)) return false;
      } else {
        QFile input(temp.filePath(QFileInfo(c.path).fileName()));
        QSaveFile out(destination);
        if (!input.open(QIODevice::ReadOnly) || !out.open(QIODevice::WriteOnly)) return false;
        while (!input.atEnd()) {
          const auto bytes=input.read(256*1024);
          if (bytes.isEmpty() || cancelled() || out.write(bytes)!=bytes.size()) return false;
        }
        if (input.error()!=QFile::NoError || cancelled() ||
            !current(target,c.path,c.values[target],{},true) || !out.commit()) return false;
      }
    } else if (remove) {
      if (!c.values[source].isEmpty() || c.values[target].isEmpty()) return false;
      const bool folder = c.values[target] == "dir";
      if (folder) {
        auto children = engine::listRemoteDir(destination.toStdString(),&error,true);
        if (!error.empty() || std::any_of(children.begin(),children.end(),[](const auto & e){return !e.isParent;})) return false;
      }
      if (!current(source,c.path,{}) || !select(target)) return false;
      if (!engine::syncRemoveEntry(destination.toStdString(),folder,error,true)) return false;
    } else if (c.values[source] == "dir") {
      if (!c.values[target].isEmpty()) return false;
      const auto prior = engine::remoteCurrentDir();
      const auto restore = qScopeGuard([&] { engine::listRemoteDir(prior); });
      engine::listRemoteDir(QFileInfo(destination).path().toStdString(),&error);
      if (!error.empty() || !engine::remoteMakeDir(QFileInfo(destination).fileName().toStdString(),&error)) return false;
    } else {
      if (c.values[source].isEmpty() || c.values[target] == "dir") return false;
      const auto staged = temp.filePath(QFileInfo(c.path).fileName());
      engine::TransferSettings binary;
      binary.resume = 2;
      if (!engine::uploadToRemote(staged.toStdString(),QFileInfo(destination).path().toStdString(),&error,false,&binary))
        return false;
    }
    if (!current(target,c.path,c.values[source])) return false;
    remember(c.path,c.values[source]);
    return true;
  }
};

class Preview : public QDialog {
  Comparison plan;
  directorySync::NamedPair pair;
  directorySync::ProfileBar *profiles;
  directorySync::FilterButton *filters;
  QLineEdit *exclude=new QLineEdit;
  directorySync::NamedPair current() const {
    auto p=pair;
    p.options.direction=directorySync::Direction(direction->currentIndex());
    p.options.deleteOneWay=remove->isChecked();
    if (!p.options.setExclusions(exclude->text())) p.left.clear();
    return filters->snapshot(p);
  }
  QTableWidget * rows = new QTableWidget;
  QComboBox * direction = new QComboBox;
  QCheckBox * remove = new QCheckBox(FscText::tr("Allow deletions"));
  QPushButton * compare = new QPushButton(FscText::tr("Compare"));
  QPushButton * apply = new QPushButton(FscText::tr("Apply selected"));
  QPushButton * cancel = new QPushButton(FscText::tr("Close"));
  QLabel * status = new QLabel;
  bool working = false, stop = false;

  void reject() override {
    if (working) stop = true;
    else QDialog::reject();
  }
  void reset() {
    rows->setRowCount(0);
    apply->setEnabled(false);
    status->clear();
  }
  void busy(bool value) {
    working = value;
    stop = false;
    for (auto * w : QList<QWidget *>{rows,direction,remove,compare,exclude,profiles,filters}) w->setEnabled(!value);
    cancel->setText(value ? FscText::tr("Stop") : FscText::tr("Close"));
    apply->setEnabled(false);
  }
  void preview() {
    reset();
    busy(true);
    const bool ok = plan.compare(direction->currentIndex(),remove->isChecked(),current());
    busy(false);
    if (!ok) {
      status->setText(FscText::tr("Incomplete comparison. No changes allowed."));
      return;
    }
    for (const auto & change : plan.changes) {
      const int r = rows->rowCount();
      rows->insertRow(r);
      auto * name = new QTableWidgetItem(change.path);
      name->setCheckState(change.action == Ignore ? Qt::Unchecked : Qt::Checked);
      rows->setItem(r,0,name);
      const auto & a = change.values[0];
      const auto & b = change.values[1];
      rows->setItem(r,1,new QTableWidgetItem(change.conflict ? FscText::tr("Conflict") :
          a.isEmpty() ? FscText::tr("Right only") : b.isEmpty() ? FscText::tr("Left only") : FscText::tr("Different")));
      auto * choices = new QComboBox;
      choices->addItem(FscText::tr("Skip"),Ignore);
      if (!a.isEmpty() && (b.isEmpty() || (a == "dir") == (b == "dir"))) choices->addItem(FscText::tr("Copy → right"),ToRight);
      if (!b.isEmpty() && (a.isEmpty() || (a == "dir") == (b == "dir"))) choices->addItem(FscText::tr("Copy ← left"),ToLeft);
      if (remove->isChecked() && b.isEmpty()) choices->addItem(FscText::tr("DELETE left"),DeleteLeft);
      if (remove->isChecked() && a.isEmpty()) choices->addItem(FscText::tr("DELETE right"),DeleteRight);
      choices->setCurrentIndex(choices->findData(change.action));
      connect(choices,&QComboBox::currentIndexChanged,this,[name,choices] {
        name->setCheckState(choices->currentIndex() ? Qt::Checked : Qt::Unchecked);
      });
      rows->setCellWidget(r,2,choices);
      rows->setItem(r,3,new QTableWidgetItem(FscText::tr("Pending")));
    }
    status->setText(rows->rowCount() ? FscText::tr("Review the selected actions.") : FscText::tr("Folders match."));
    apply->setEnabled(rows->rowCount() > 0);
  }
  bool handedOff=false;
  void execute() {
    QList<int> selected;
    int deletes = 0;
    for (int r=0; r<rows->rowCount(); ++r) {
      auto & c = plan.changes[r];
      c.action = Action(static_cast<QComboBox *>(rows->cellWidget(r,2))->currentData().toInt());
      if (rows->item(r,0)->checkState() != Qt::Checked || c.action == Ignore) continue;
      selected.append(r);
      if (c.action == DeleteLeft || c.action == DeleteRight) ++deletes;
    }
    if (selected.isEmpty()) return;
    if (deletes && (!remove->isChecked() || QMessageBox::question(this,windowTitle(),
        FscText::tr("Permanently delete %1 selected entries?").arg(deletes),
        QMessageBox::Yes | QMessageBox::Cancel,QMessageBox::Cancel) != QMessageBox::Yes)) return;
    if (!deletionReview::approve(this,plan.deletions(selected),FscText::tr("Permanent deletion"))) return;
    handedOff=true;
    busy(true);
    syncLog::Run record(syncLog::Manual,pair.left,pair.right,direction->currentIndex(),pair.name);
    for (int i=0;i<plan.changes.size();++i) {
      const auto &c=plan.changes[i];
      if (!selected.contains(i)) record.add(c.path,loggedAction(c.action),c.conflict?syncLog::Conflict:syncLog::Skipped);
    }
    int completed = 0;
    for (int r : selected) {
      if (plan.cancelled()) break;
      if (!plan.apply(plan.changes[r])) {
        rows->item(r,3)->setText(stop ? FscText::tr("Stopped") : FscText::tr("Review again"));
        break;
      }
      record.add(plan.changes[r].path,loggedAction(plan.changes[r].action),syncLog::Done);
      rows->item(r,3)->setText(FscText::tr("Done"));
      ++completed;
    }
    for (int i=completed;i<selected.size();++i) {
      const auto &c=plan.changes[selected[i]];
      record.add(c.path,loggedAction(c.action),stop?syncLog::Cancelled:i==completed?syncLog::Failed:syncLog::Skipped);
    }
    record.save();
    busy(false);
    status->setText(completed == selected.size() ? FscText::tr("Selected actions completed. Compare again to refresh.") :
        FscText::tr("Stopped or changed since preview. Compare again and confirm remaining actions."));
  }

public:
  bool submitted() const { return handedOff; }
  void selectProfile(const directorySync::NamedPair &p) {
    if (p.valid() && p.refs==pair.refs) {
      profiles->load(p);
      profiles->setEnabled(false);
    }
  }
  Preview(QWidget * parent, const Remote & left, const Remote & right) : QDialog(parent), plan(left,right) {
    setObjectName("serverSync");
    setWindowTitle(FscText::tr("Synchronize servers"));
    resize(910,530);
    auto * layout = new QVBoxLayout(this);
    pair={left.root,right.root,{left.siteId+"@"+left.identity,right.siteId+"@"+right.identity},{},{},{}};
    auto *targets=new QLabel;
    targets->setTextFormat(Qt::PlainText);
    targets->setWordWrap(true);
    auto describe=[this,targets,a=left.label,b=right.label] {
      targets->setText(FscText::tr("Left")+" · "+a+" · "+pair.left+"\n"+
                       FscText::tr("Right")+" · "+b+" · "+pair.right);
    };
    describe();
    layout->addWidget(targets);
    exclude->setObjectName("serverExclusions");
    exclude->setPlaceholderText(FscText::tr("No exclusions"));
    layout->addWidget(exclude);
    connect(exclude,&QLineEdit::textChanged,this,&Preview::reset);
    profiles=new directorySync::ProfileBar(this);
    filters=new directorySync::FilterButton(exclude,profiles,left.session,right.session);
    filters->invalidate=[this] { reset(); };
    layout->addWidget(filters);
    profiles->current=[this] { return current(); };
    profiles->load=[this,describe](const directorySync::NamedPair &p) {
      reset();
      pair=p;
      describe();
      direction->setCurrentIndex(int(p.options.direction));
      remove->setChecked(p.options.deleteOneWay);
      exclude->setText(p.options.exclusions.join("; "));
      filters->restore(p);
    };
    layout->addWidget(profiles);
    auto * options = new QHBoxLayout;
    direction->setObjectName("direction");
    direction->addItems({FscText::tr("Left to right"), FscText::tr("Right to left"), FscText::tr("Both directions")});
    direction->setCurrentIndex(2);
    for (auto * w : QList<QWidget *>{direction,remove,compare}) options->addWidget(w);
    layout->addLayout(options);
    rows->setColumnCount(4);
    rows->setHorizontalHeaderLabels({FscText::tr("Relative path"),FscText::tr("Difference"),FscText::tr("Action"),FscText::tr("Status")});
    rows->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rows->horizontalHeader()->setSectionResizeMode(0,QHeaderView::Stretch);
    rows->setColumnWidth(2,185);
    rows->setColumnWidth(3,140);
    layout->addWidget(rows);
    layout->addWidget(status);
    auto * actions = new QHBoxLayout;
    layout->addLayout(actions);
    actions->addStretch();
    actions->addWidget(apply);
    actions->addWidget(cancel);
    for (auto * b : {apply,compare,cancel}) b->setAutoDefault(false);
    compare->setObjectName("compare");
    apply->setObjectName("apply");
    cancel->setObjectName("stop");
    connect(direction,&QComboBox::currentIndexChanged,this,&Preview::reset);
    connect(remove,&QCheckBox::toggled,this,&Preview::reset);
    connect(compare,&QPushButton::clicked,this,&Preview::preview);
    connect(apply,&QPushButton::clicked,this,&Preview::execute);
    connect(cancel,&QPushButton::clicked,this,&Preview::reject);
    plan.cancelled = [this] { QApplication::processEvents(QEventLoop::AllEvents,10); return stop; };
    reset();
  }
};
} // namespace serverSync
