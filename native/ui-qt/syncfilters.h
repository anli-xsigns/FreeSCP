#pragma once
#include "syncprofiles.h"
#include "syncexclusions.h"
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QPlainTextEdit>
#include <QLabel>
#include <QScopeGuard>
#include <QVBoxLayout>

namespace directorySync {
inline QStringList affectedProfiles(const QString &id) {
  QStringList names;
  if (!id.isEmpty())
    for (const auto &p : namedPairs()) if (p.filterId==id) names<<p.name;
  return names;
}

// Profiles retain an independent copy on unlink. A new revision also prevents
// a rule change followed by an undo from reviving old deletion proposals.
inline void bindFilter(QSettings &s,const QString &profile,const QString &id,
                       const QStringList &rules,const QString &revision) {
  if (QUuid(profile).isNull()) return;
  const auto prefix="syncProfiles/"+profile+"/";
  if (!s.contains(prefix+"name")) return;
  s.setValue(prefix+"filterId",id);
  s.setValue(prefix+"ruleRevision",revision);
  s.setValue(prefix+"exclude",rules.join("; "));
}

inline QString filterExamples(const NamedPair &pair, const Options &rules, int first, int second) {
  if (!QDir::isAbsolutePath(pair.left) || !QDir::isAbsolutePath(pair.right))
    return FscText::tr("Check both folder paths first.");
  const int active=engine::activeSessionId();
  const auto restore=qScopeGuard([&] {
    const int old=engine::sessionIndex(active);
    if (old>=0) engine::switchSession(old);
  });
  Exclusions exclusions(rules.exclusions);
  QStringList lines;
  for (int side : {0,1}) {
    const int id=side ? second : first;
    const auto root=side ? pair.right : pair.left;
    const auto label=side ? FscText::tr("Right") : FscText::tr("Left");
    if (id) {
      const int slot=engine::sessionIndex(id);
      if (slot<0 || !engine::connectedSession(slot)) return FscText::tr("Connection lost");
      engine::switchSession(slot);
    }
    QStringList folders{QString()};
    int remaining=1000, shown=0, directories=0;
    while (!folders.isEmpty() && remaining>0 && shown<30 && directories++<50) {
      const auto prefix=folders.takeFirst();
      const auto full=QDir(root).filePath(prefix);
      auto inspect=[&](const QString &name,bool dir,bool link) {
        if (name=="." || name==".." || name.isEmpty() || name.contains('/')) return;
        --remaining;
        const auto relative=prefix+name;
        const auto match=exclusions.rule(relative,dir);
        if (!match.isEmpty()) {
          lines<<label+" · "+relative+(dir?"/":"")+"  ←  "+match;
          ++shown;
        } else if (dir && !link) folders<<relative+"/";
      };
      if (id) {
        std::string error;
        const auto items=engine::listRemoteDir(full.toStdString(),&error,true);
        if (!error.empty()) return FscText::tr("Could not read all folders for the sample.");
        for (const auto &e : items) {
          if (remaining<=0 || shown>=30) break;
          if (!e.isParent) inspect(QString::fromStdString(e.name),e.isDir,e.isLink);
        }
      } else {
        QDir dir(full);
        if (!dir.isReadable()) return FscText::tr("Could not read all folders for the sample.");
        for (const auto &e : dir.entryInfoList(QDir::AllEntries|QDir::Hidden|QDir::NoDotAndDotDot)) {
          if (remaining<=0 || shown>=30) break;
          inspect(e.fileName(),e.isDir(),e.isSymLink());
        }
      }
    }
  }
  return lines.isEmpty() ? FscText::tr("No matching examples in the sample.") : lines.join("\n");
}

class FilterButton final : public QPushButton {
  QLineEdit *field;
  ProfileBar *profiles;
  int leftId,rightId;
  QString id,revision;
public:
  std::function<void()> invalidate;
  FilterButton(QLineEdit *edit,ProfileBar *bar,int left,int right)
    : QPushButton(FscText::tr("Filter sets…")),field(edit),profiles(bar),leftId(left),rightId(right) {
    setObjectName("syncFilters");
    setAutoDefault(false);
    connect(field,&QLineEdit::textChanged,this,[this]{ id.clear(); revision.clear(); });
    connect(this,&QPushButton::clicked,this,[this]{ manage(); });
  }
  void restore(const NamedPair &p) { id=p.filterId; revision=p.revision; }
  NamedPair snapshot(NamedPair p) const {
    p.filterId=id;
    p.revision=revision;
    return p;
  }
  void manage() {
    const auto current=profiles->current();
    QDialog d(this);
    d.setWindowTitle(FscText::tr("Filter sets"));
    d.resize(570,490);
    QSettings settings;
    auto *layout=new QVBoxLayout(&d);
    auto *list=new QComboBox;
    list->setObjectName("filterList");
    list->addItem(FscText::tr("New filter set"));
    settings.beginGroup("syncFilters");
    for (const auto &key : settings.childGroups())
      if (!QUuid(key).isNull()) list->addItem(settings.value(key+"/name").toString(),key);
    settings.endGroup();
    layout->addWidget(list);
    auto *name=new QLineEdit;
    name->setObjectName("filterName");
    name->setPlaceholderText(FscText::tr("Filter set name"));
    layout->addWidget(name);
    auto *hint=new QLabel(FscText::tr("One rule per line. Use *.log for names, node_modules/ for folders and ./src/cache/ for a relative path."));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto *masks=new QPlainTextEdit;
    masks->setObjectName("filterRules");
    layout->addWidget(masks);
    auto *usage=new QLabel;
    usage->setTextFormat(Qt::PlainText);
    usage->setWordWrap(true);
    layout->addWidget(usage);
    auto *result=new QPlainTextEdit;
    result->setReadOnly(true);
    result->setObjectName("filterResult");
    layout->addWidget(result);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Cancel);
    layout->addWidget(buttons);
    auto action=[&](QString title,QString key) {
      auto *b=buttons->addButton(title,QDialogButtonBox::ActionRole);
      b->setObjectName("filter-"+key);
      b->setAutoDefault(false);
      return b;
    };
    auto *preview=action(FscText::tr("Examples"),"sample");
    auto *copy=action(FscText::tr("Duplicate"),"copy");
    auto *remove=action(FscText::tr("Delete"),"delete");
    auto *save=action(FscText::tr("Save and use"),"save");
    connect(buttons,&QDialogButtonBox::rejected,&d,&QDialog::reject);
    auto select=[&] {
      const auto key=list->currentData().toString();
      name->setText(key.isEmpty()?QString():list->currentText());
      masks->setPlainText(key.isEmpty()?field->text().split(';').join("\n"):
          settings.value("syncFilters/"+key+"/rules").toStringList().join("\n"));
      const auto used=affectedProfiles(key);
      usage->setText(used.isEmpty()?QString():FscText::tr("Used by %1").arg(used.join(", ")));
      copy->setEnabled(!key.isEmpty());
      remove->setEnabled(!key.isEmpty());
      result->clear();
    };
    list->setCurrentIndex(qMax(0,list->findData(id)));
    connect(list,&QComboBox::currentIndexChanged,&d,select);
    select();
    connect(copy,&QPushButton::clicked,&d,[&] {
      const auto text=masks->toPlainText();
      list->setCurrentIndex(0);
      masks->setPlainText(text);
      name->setFocus();
    });
    auto parse=[&](Options &o) {
      int line=0;
      for (const auto &rule : masks->toPlainText().split('\n')) {
        ++line;
        Options temp;
        if (rule.contains(';') || !temp.setExclusions(rule)) {
          result->setPlainText(FscText::tr("Line %1: invalid rule “%2”. Use one name per line or start a relative path with ./ and avoid .. and wildcards in parent folders.").arg(line).arg(rule));
          return false;
        }
        o.exclusions.append(temp.exclusions);
      }
      return true;
    };
    connect(masks,&QPlainTextEdit::textChanged,result,&QPlainTextEdit::clear);
    connect(preview,&QPushButton::clicked,&d,[&] {
      Options rules;
      if (!parse(rules)) return;
      result->setPlainText(filterExamples(current,rules,leftId,rightId));
    });
    auto commit=[&](bool erase) {
      auto key=list->currentData().toString();
      auto title=name->text().trimmed();
      const auto prefix="syncFilters/";
      Options rules;
      if (erase) rules.exclusions=settings.value(prefix+key+"/rules").toStringList();
      else {
        if (!parse(rules)) return;
        bool conflict=title.isEmpty();
        for (int i=1;i<list->count();++i)
          if (list->itemData(i).toString()!=key && list->itemText(i).compare(title,Qt::CaseInsensitive)==0) conflict=true;
        if (conflict) { result->setPlainText(FscText::tr("Choose a unique filter set name.")); return; }
      }
      auto users=affectedProfiles(key);
      auto changed=erase || key.isEmpty() || title!=list->currentText() ||
                   rules.exclusions!=settings.value(prefix+key+"/rules").toStringList();
      if (!erase && !QUuid(current.id).isNull() && key!=id) {
        const auto target=settings.value("syncProfiles/"+current.id+"/name").toString();
        if (!target.isEmpty() && !users.contains(target)) users<<target;
      }
      if (erase || (!users.isEmpty() && (changed || key!=id))) {
        const auto message=erase ? FscText::tr("Remove this set? Profiles keep copies of its rules."):
                                   FscText::tr("Save these rules for the listed profiles?");
        QMessageBox box(QMessageBox::Question,d.windowTitle(),message,QMessageBox::Yes|QMessageBox::Cancel,&d);
        box.setInformativeText(users.join("\n"));
        box.setTextFormat(Qt::PlainText);
        box.setDefaultButton(QMessageBox::Cancel);
        if (box.exec()!=QMessageBox::Yes) return;
      }
      if (key.isEmpty()) key=QUuid::createUuid().toString(QUuid::WithoutBraces);
      const auto version=changed ? QUuid::createUuid().toString(QUuid::WithoutBraces) :
          settings.value(prefix+key+"/version").toString();
      const auto linked=erase?QString():key;
      if (changed) {
        for (const auto &p : namedPairs()) if (p.filterId==key)
          bindFilter(settings,p.id,linked,rules.exclusions,version);
        if (erase) settings.remove(prefix+key);
        else {
          settings.setValue(prefix+key+"/name",title);
          settings.setValue(prefix+key+"/rules",rules.exclusions);
          settings.setValue(prefix+key+"/version",version);
        }
      }
      if (!erase) bindFilter(settings,current.id,key,rules.exclusions,version);
      settings.sync();
      if (settings.status()!=QSettings::NoError) {
        result->setPlainText(FscText::tr("Could not save the filter set."));
        return;
      }
      if (!erase || key==id) {
        field->setText(rules.exclusions.join("; "));
        id=linked;
        revision=version;
        if (invalidate) invalidate();
      }
      d.accept();
    };
    connect(remove,&QPushButton::clicked,&d,[&]{ commit(true); });
    connect(save,&QPushButton::clicked,&d,[&]{ commit(false); });
    d.exec();
  }
};
} // namespace directorySync
