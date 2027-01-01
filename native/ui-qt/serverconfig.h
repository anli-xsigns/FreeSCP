#pragma once
#include "servercompare.h"
#include "serverinspector.h"
#include <future>
#include <QPlainTextEdit>

namespace serverConfig {
enum State { Same, Different, Missing, Unreadable, Offline };
inline QString label(State s) {
  switch (s) {
    case Same:return FscText::tr("Identical");
    case Different:return FscText::tr("Different");
    case Missing:return FscText::tr("Missing");
    case Offline:return FscText::tr("Unreachable");
    default:return FscText::tr("Unreadable");
  }
}
inline bool allowed(QString path) {
  static const QRegularExpression key(R"((?:^|/)(?:\.ssh|\.gnupg|\.pki|private|id_[^/]+|[^/]*private[-_]?key[^/]*|ssh_host_[^/]+)(?:/|$)|\.(?:pem|ppk|key|p12|pfx|kdbx|jks|der|openssh|keystore)(?:$|[.~]))",
      QRegularExpression::CaseInsensitiveOption);
  return path.startsWith('/') && path!="/" && path.size()<=1024 && QDir::cleanPath(path)==path &&
    !path.contains(QRegularExpression("[\\x00-\\x1f\\x7f]")) && !path.contains(key);
}
inline bool sensitive(const QString &line) {
  static const QRegularExpression secret(
    R"(pass(?:word|wd|phrase)?|pwd|secret|token|credential|key|bearer|authoriz|cookie|session|signature|://[^/ ]+@|(?:gh[pousr]_|github_pat_|AKIA|sk-)[A-Za-z0-9_]+|[A-Za-z0-9_+/=-]{32,})",
    QRegularExpression::CaseInsensitiveOption);
  return line.contains(secret);
}
inline QString mask(const QString &line) {
  return sensitive(line)?QStringLiteral("••••"):line;
}
// A multi-line credential may contain otherwise innocent-looking lines.
inline bool multiline(const QStringList &lines) {
  static const QRegularExpression open(R"([:=]\s*(?:[|>][-+]?|[\[{]|['"]{1,3})?\s*$)");
  for (auto &line:lines) if (sensitive(line) && line.contains(open)) return true;
  return false;
}
struct Value {
  State state=Offline;
  QString text;
};
struct Snapshot {
  QMap<QString,Value> files;
  Value os,services;
  QMap<QString,QString> units;
};
struct Target {
  QString name;
  engine::SearchProbe files;
  engine::ResourceProbe os,services;
};
inline Target target(const serverResources::Source &source,bool os,bool services,std::atomic<bool> &stop) {
  Target t;
  t.name=source.label+" · "+source.address+" #"+QString::number(source.id);
  if (!source.online) return t;
  auto done=[&stop]{return stop.load() || engine::credentialsLocked;};
  t.files=engine::searchProbe(source.id);
  if (os) t.os=engine::readServer(source.id,engine::ResourceView::OsVersion,done);
  if (services) t.services=engine::readServer(source.id,engine::ResourceView::Services,done);
  return t;
}
inline Value file(QString path,const engine::StorageList &list,const engine::SearchRead &read,std::atomic<bool> &stop) {
  const Value blocked{Unreadable,{}};
  if (!allowed(path)) return blocked;
  QString dir="/";
  auto parts=path.mid(1).split('/');
  for (int i=0;i<parts.size();++i) {
    if (stop || engine::credentialsLocked) return {};
    std::string error;
    auto rows=list(dir.toStdString(),&error);
    if (!error.empty()) return blocked;
    const auto name=parts[i].toStdString();
    auto it=std::find_if(rows.begin(),rows.end(),[&](const auto &e){return e.name==name;});
    if (it==rows.end()) return {Missing,{}};
    if (it->isLink) return blocked;
    if (i+1<parts.size()) {
      if (!it->isDir) return blocked;
      dir=QDir(dir).filePath(parts[i]);
      continue;
    }
    if (it->isDir || it->size<=0 || it->size>262144) return blocked;
    QByteArray bytes;
    if (!read(path.toStdString(),it->size,[&](const char *data,std::size_t n) {
          if (!stop && n<=std::size_t(262144-bytes.size())) bytes.append(data,qsizetype(n));
        }) || bytes.size()!=it->size || bytes.contains('\0')) return blocked;
    auto text=QString::fromUtf8(bytes);
    if (text.toUtf8()!=bytes || text.contains("PRIVATE KEY",Qt::CaseInsensitive) ||
        text.contains("PuTTY-User-Key-File",Qt::CaseInsensitive) || text.contains("Private-Lines:",Qt::CaseInsensitive) ||
        text.contains("OPENSSH-KEY",Qt::CaseInsensitive)) return blocked;
    return {Same,text};
  }
  return blocked;
}
inline Snapshot collect(const Target &t,const QStringList &paths,std::atomic<bool> &stop) {
  Snapshot s;
  if (t.files && !paths.isEmpty() && !stop) {
    if (!t.files("/",false,stop,{},[&](const engine::StorageList &list,const engine::SearchRead &read){
      for (auto path:paths) {
        if (stop || engine::credentialsLocked) break;
        s.files[path]=file(path,list,read,stop);
      }
    })) s.files.clear();
  }
  if (!stop && t.os) {
    auto lines=t.os();
    if (!lines.empty()) s.os.state=Unreadable;
    if (lines.size()>1 && lines.back()=="FSC_END") {
      QStringList values;
      for (auto &line:lines) if (line!="FSC_END") values<<QString::fromStdString(line);
      s.os={Same,values.join(" · ")};
    }
  }
  if (!stop && t.services) {
    auto lines=t.services();
    if (!lines.empty() || s.os.state==Same || !s.files.isEmpty()) s.services.state=Unreadable;
    if (!lines.empty() && lines.back()=="FSC_END" && std::find(lines.begin(),lines.end(),"FSC_UNITS")!=lines.end()) {
      s.services.state=Same;
      for (const auto &unit:serverResources::serviceList(lines))
        s.units[unit.name]=(unit.state+" "+unit.sub+" "+unit.autostart).simplified();
    }
  }
  return s;
}
struct Row {QString server,item; State state; QString details;};
inline Row compare(QString name,QString path,const Value &a,const Value &b,bool lines=false) {
  Row row{name,path,Same,{}};
  if (a.state!=Same || b.state!=Same) {
    row.state=b.state==Same?a.state:b.state;
    row.details=(a.state==Same?FscText::tr("Readable"):label(a.state))+" → "+
                (b.state==Same?FscText::tr("Readable"):label(b.state));
  } else if (a.text!=b.text) {
    row.state=Different;
    if (!lines) row.details=mask(a.text)+" → "+mask(b.text);
    else {
      auto left=a.text.split('\n'),right=b.text.split('\n');
      const bool hide=multiline(left) || multiline(right);
      for (int i=0;i<std::max(left.size(),right.size());++i) {
        if (i<left.size() && i<right.size() && left[i]==right[i]) continue;
        if (row.details.size()>64000) {row.details+="…";break;}
        const auto n=QString::number(i+1);
        const bool masked=hide || sensitive(left.value(i)) || sensitive(right.value(i));
        auto display=[masked](const QString &line) {
          if (masked) return QStringLiteral("••••");
          return line.size()>1024?line.left(1024)+"…":line;
        };
        if (i<left.size()) row.details+="- "+n+"  "+display(left[i])+"\n";
        if (i<right.size()) row.details+="+ "+n+"  "+display(right[i])+"\n";
      }
    }
  }
  return row;
}
inline QList<Row> run(const QList<Target> &targets,const QStringList &paths,bool os,bool services,std::atomic<bool> &stop) {
  QList<Row> rows;
  Snapshot ref;
  for (int i=0;i<targets.size();++i) {
    if (stop || engine::credentialsLocked) return {};
    auto s=collect(targets[i],paths,stop);
    if (!i) {ref=std::move(s);continue;}
    auto name=targets[i].name;
    if (os) rows.append(compare(name,FscText::tr("Operating system"),ref.os,s.os));
    if (services) {
      auto title=FscText::tr("Services");
      if (s.services.state!=Same || ref.services.state!=Same || (s.units.isEmpty() && ref.units.isEmpty()))
        rows.append(compare(name,title,ref.services,s.services));
      else {
        auto units=ref.units;
        units.insert(s.units);
        auto unit=[](const Snapshot &v,QString key) {return Value{v.units.contains(key)?Same:Missing,v.units.value(key)};};
        for (auto it=units.cbegin();it!=units.cend();++it)
          rows.append(compare(name,title+" · "+it.key(),unit(ref,it.key()),unit(s,it.key())));
      }
    }
    for (auto path:paths) rows.append(compare(name,path,ref.files.value(path),s.files.value(path),true));
  }
  return stop || engine::credentialsLocked?QList<Row>{}:rows;
}
inline void show(QWidget *parent,const QList<serverResources::Source> &sources,int active) {
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Compare server configurations"));
  QVBoxLayout layout(&dlg);
  QComboBox ref;
  QListWidget others;
  layout.addWidget(new QLabel(FscText::tr("Reference server")));
  layout.addWidget(&ref);
  layout.addWidget(new QLabel(FscText::tr("Comparison servers")));
  layout.addWidget(&others);
  for (auto &s:sources) {
    auto name=s.label+" · "+s.address+" #"+QString::number(s.id);
    ref.addItem(name);
    if (s.id==active) ref.setCurrentIndex(ref.count()-1);
    auto *item=new QListWidgetItem(name,&others);
    item->setCheckState(Qt::Unchecked);
  }
  auto changed=[&] {
    for (int i=0;i<others.count();++i) {
      others.item(i)->setHidden(i==ref.currentIndex());
      if (i==ref.currentIndex()) others.item(i)->setCheckState(Qt::Unchecked);
    }
  };
  changed();
  QObject::connect(&ref,&QComboBox::currentIndexChanged,changed);
  QPlainTextEdit paths,details;
  paths.setObjectName("configPaths");
  details.setObjectName("configDetails");
  paths.setPlaceholderText(FscText::tr("One absolute path per line. Up to 16 nonempty UTF-8 files, 256 KiB each. No links or private keys."));
  paths.setMaximumHeight(88);
  layout.addWidget(&paths);
  QHBoxLayout form;
  layout.addLayout(&form);
  QCheckBox os(FscText::tr("Operating system")),services(FscText::tr("Services"));
  QPushButton start(FscText::tr("Compare")),cancel(FscText::tr("Cancel"));
  form.addWidget(&os);
  form.addWidget(&services);
  form.addWidget(&start);
  form.addWidget(&cancel);
  cancel.setEnabled(false);
  QTreeWidget results;
  results.setHeaderLabels({FscText::tr("Server"),FscText::tr("Path or feature"),FscText::tr("Status")});
  layout.addWidget(&results,2);
  details.setReadOnly(true);
  layout.addWidget(&details,1);
  std::atomic<bool> stop{false};
  std::future<QList<Row>> task;
  QTimer timer;
  QString reference;
  auto clear=[&]{results.clear();details.clear();};
  QObject::connect(&ref,&QComboBox::currentIndexChanged,clear);
  QObject::connect(&others,&QListWidget::itemChanged,clear);
  QObject::connect(&paths,&QPlainTextEdit::textChanged,clear);
  QObject::connect(&os,&QCheckBox::toggled,clear);
  QObject::connect(&services,&QCheckBox::toggled,clear);
  auto enable=[&](bool on){
    start.setEnabled(on);
    cancel.setEnabled(!on);
    ref.setEnabled(on);
    others.setEnabled(on);
    paths.setEnabled(on);
    services.setEnabled(on);
    os.setEnabled(on);
  };
  QObject::connect(&results,&QTreeWidget::currentItemChanged,[&](QTreeWidgetItem *row){
    if (row) details.setPlainText(reference+" → "+row->text(0)+"\n"+row->text(1)+" · "+row->text(2)+"\n"+row->data(0,Qt::UserRole).toString());
  });
  QObject::connect(&cancel,&QPushButton::clicked,[&]{engine::interruptStorage(stop);clear();});
  QObject::connect(&start,&QPushButton::clicked,[&]{
    clear();
    if (task.valid() || engine::credentialsLocked) return;
    stop=false;
    const bool system=os.isChecked(),units=services.isChecked();
    auto files=paths.toPlainText().split('\n',Qt::SkipEmptyParts);
    files.removeDuplicates();
    if (files.size()>16 || !std::all_of(files.begin(),files.end(),allowed)) {
      details.setPlainText(paths.placeholderText());
      return;
    }
    QList<Target> selected;
    reference=ref.currentText();
    if (ref.currentIndex()>=0) selected.append(target(sources[ref.currentIndex()],system,units,stop));
    for (int i=0;i<others.count();++i) if (others.item(i)->checkState()==Qt::Checked)
      selected.append(target(sources[i],system,units,stop));
    if (selected.size()<2 || (files.isEmpty() && !system && !units)) {
      details.setPlainText(FscText::tr("Select two or more SFTP sessions and at least one file or feature."));
      return;
    }
    enable(false);
    details.setPlainText(FscText::tr("Comparing…"));
    task=std::async(std::launch::async,[selected,files,system,units,&stop]{
      return run(selected,files,system,units,stop);
    });
  });
  QObject::connect(&timer,&QTimer::timeout,[&]{
    if (engine::credentialsLocked) {
      if (!stop) engine::interruptStorage(stop);
      clear();
    }
    if (!task.valid() || task.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
    enable(true);
    QList<Row> rows;
    try { rows=task.get(); } catch (...) {details.setPlainText(label(Offline));return;}
    clear();
    if (stop || engine::credentialsLocked) return;
    for (auto &r:rows) {
      auto *item=new QTreeWidgetItem(&results,{r.server,r.item,label(r.state)});
      item->setData(0,Qt::UserRole,r.details);
    }
    results.resizeColumnToContents(0);
    results.resizeColumnToContents(1);
    results.setCurrentItem(results.topLevelItem(0));
  });
  timer.start(120);
  dlg.resize(940,720);
  dlg.exec();
  timer.stop();
  if (task.valid()) engine::interruptStorage(stop);
  clear();
}
}
