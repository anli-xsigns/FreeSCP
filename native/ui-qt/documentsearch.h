#pragma once
#include "contentreader.h"
#include "matchplan.h"
#include "editortabs.h"
#include "fileversions.h"
#include <QDialogButtonBox>
#include <QComboBox>
#include <QProgressDialog>
#include <QTreeWidget>
#include <QTemporaryFile>
#include <future>

namespace documentSearch {
constexpr qint64 budget=64*1024*1024;
constexpr int maxRows=5000;
struct Source {
  QString path,origin,text,reason;
  QByteArray bytes;
  QPointer<EditorWindow> editor;
  bool remote=false,open=false;
};
struct Hit {int offset,length;QString replacement;QTreeWidgetItem *item;};
struct Document {Source source;QList<Hit> hits;QTreeWidgetItem *item;};

class Review final : public QDialog {
  EditorTabs *tabs;
  QString remoteLabel,site,endpoint;
  int session;
  bool running=false;
  bool current() const {return session && engine::activeSessionId()==session && engine::remoteConnected();}
  bool matches(EditorWindow *ed,bool remote) const {
    auto key=ed->property("documentIdentity").toStringList();
    if (!remote) return key.value(0)=="local";
    return key.value(0)=="remote" && key.value(1)==(site.isEmpty()?QString::number(session):site) &&
           key.value(2)==endpoint;
  }
  void invalidate() {apply->setEnabled(false);results->clear();docs.clear();summary->clear();}
  void reject() override {if (!running) QDialog::reject();}
  QTreeWidgetItem *row(QString path,QString origin,QString message) {
    const QString shown=scope->currentIndex()?QDir(folder->text()).relativeFilePath(path):path;
    auto *item=new QTreeWidgetItem(results,{shown,origin,message});
    item->setToolTip(1,Qt::convertFromPlainText(origin));
    item->setToolTip(0,Qt::convertFromPlainText(path));
    return item;
  }
  bool write(const Source &s,const QByteArray &bytes) {
    if (s.remote && (!current() || !engine::editorSftp())) return false;
    const auto expected=editguard::digest(s.bytes);
    if (!writeGuard::allow(s.remote,s.path.toStdString()) ||
        !versions::safeDir(QFileInfo(s.path).path(),s.remote) ||
        editguard::version(s.path,s.remote)!=expected) return false;
    versions::Backup backup(s.remote);
    if (!backup.take(s.path,expected)) return false;
    if (s.remote) {
      QTemporaryFile file;
      std::string error;
      if (!file.open() || file.write(bytes)!=bytes.size() || !file.flush() || !current()) return false;
      file.close();
      if (!editguard::upload(file.fileName(),s.path,expected,error)) return false;
    } else {
      QSaveFile file(s.path);
      if (!file.open(QIODevice::WriteOnly) || file.write(bytes)!=bytes.size() ||
          !writeGuard::allow(false,s.path.toStdString()) || editguard::version(s.path,false)!=expected ||
          !file.commit()) return false;
    }
    backup.finish();return true;
  }
  bool replace(Document &d) {
    auto &s=d.source;
    std::unique_ptr<EditorWindow> staged;
    auto *editor=s.editor.data();
    if (s.open) {
      if (!editor || !tabs->contains(editor) || editor->text()!=s.text) return false;
    } else {
      for (int i=0;i<tabs->count();++i) {
        auto *other=tabs->page(i);
        if (matches(other,s.remote) && other->property("documentPath").toString()==s.path) return false;
      }
      QString refusal;
      staged.reset(EditorWindow::create(nullptr,s.path,s.bytes,&refusal));
      editor=staged.get();
      if (!editor || !editor->roundTrips(s.bytes) || editor->text()!=s.text) return false;
      editor->onSave=[&](const QByteArray &data){return write(s,data);};
    }
    auto *edit=editor->findChild<QPlainTextEdit*>();
    if (!edit || edit->isReadOnly()) return false;
    qint64 size=s.text.size();
    for (const auto &h:d.hits) if (h.item->checkState(0)==Qt::Checked) {
      size+=h.replacement.size()-h.length;
      if (size>budget/2 || (editor->kind().encoding==editorlogic::Encoding::Latin1 &&
          QString::fromLatin1(h.replacement.toLatin1())!=h.replacement)) return false;
    }
    QTextCursor cursor(edit->document());
    cursor.beginEditBlock();
    for (auto i=d.hits.crbegin();i!=d.hits.crend();++i) if (i->item->checkState(0)==Qt::Checked) {
      cursor.setPosition(i->offset);
      cursor.setPosition(i->offset+i->length,QTextCursor::KeepAnchor);
      cursor.insertText(i->replacement);
    }
    cursor.endEditBlock();
    return s.open || editor->save();
  }
public:
  QCheckBox *mode=new QCheckBox(FscText::tr("Regular expression ($1 for groups, $$ for a dollar)"));
  QCheckBox *sensitive=new QCheckBox(FscText::tr("&Case sensitive"));
  QCheckBox *backward=new QCheckBox(FscText::tr("Backwards"));
  QComboBox *scope=new QComboBox;
  QLineEdit *folder=new QLineEdit,*needle=new QLineEdit,*replacement=new QLineEdit,*exclude=new QLineEdit;
  QSpinBox *limit=new QSpinBox;
  QPushButton *scan=new QPushButton(FscText::tr("Search")), *apply=new QPushButton(FscText::tr("Replace selected"));
  QTreeWidget *results=new QTreeWidget;
  QLabel *summary=new QLabel;
  QList<Document> docs;
  std::function<void(const Source&,int)> jump;
  Review(QWidget *owner,EditorTabs *editors,QString local,QString remote,int id,QString label,QString profile,QString fingerprint)
    :QDialog(owner),tabs(editors),remoteLabel(label),site(profile),endpoint(fingerprint),session(id) {
    setWindowTitle(FscText::tr("Search across files"));resize(920,580);
    auto *box=new QVBoxLayout(this);
    auto *form=new QFormLayout;
    scope->addItems({FscText::tr("Open documents"),FscText::tr("Local folder")});
    if (session) scope->addItem(FscText::tr("Remote folder")+" · "+label);
    form->addRow(FscText::tr("Search in"),scope);
    form->addRow(FscText::tr("Folder"),folder);
    form->addRow(FscText::tr("Exclude names (wildcards separated by commas)"),exclude);
    limit->setRange(1,16);limit->setValue(16);
    form->addRow(FscText::tr("Maximum MiB per file"),limit);
    form->addRow(FscText::tr("Find"),needle);
    form->addRow(FscText::tr("Replace with"),replacement);
    box->addLayout(form);
    auto *flags=new QHBoxLayout;
    for (auto *flag:{mode,sensitive,backward}) {
      flags->addWidget(flag);
      connect(flag,&QCheckBox::toggled,this,[this]{invalidate();});
    }
    box->addLayout(flags);
    results->setColumnCount(4);results->setTextElideMode(Qt::ElideMiddle);
    results->setHeaderLabels({FscText::tr("Path / line"),FscText::tr("Connection"),FscText::tr("Before"),FscText::tr("After")});
    results->setColumnWidth(0,205);results->setColumnWidth(1,120);results->setColumnWidth(2,165);
    box->addWidget(results);box->addWidget(summary);
    auto *buttons=new QDialogButtonBox(QDialogButtonBox::Close);
    buttons->addButton(scan,QDialogButtonBox::ActionRole);buttons->addButton(apply,QDialogButtonBox::ActionRole);
    box->addWidget(buttons);
    connect(buttons,&QDialogButtonBox::rejected,this,&Review::reject);
    needle->setMaxLength(1024);replacement->setMaxLength(4096);
    auto change=[=](int i){folder->setText(i==2?remote:i==1?local:QString());
      folder->setEnabled(i!=0);limit->setEnabled(i!=0);invalidate();};
    connect(scope,&QComboBox::currentIndexChanged,this,change);
    change(0);
    for (auto *field:{folder,needle,replacement,exclude}) connect(field,&QLineEdit::textChanged,this,[this]{invalidate();});
    connect(limit,&QSpinBox::valueChanged,this,[this]{invalidate();});
    connect(scan,&QPushButton::clicked,this,[this]{search();});
    connect(apply,&QPushButton::clicked,this,[this]{commit();});
    connect(results,&QTreeWidget::itemDoubleClicked,this,[this](QTreeWidgetItem *item,int){
      if (!jump || running) return;
      for (const auto &doc:docs) for (const auto &hit:doc.hits) if (item==hit.item && (!doc.source.remote || doc.source.open || current())) {
        auto source=doc.source;auto offset=hit.offset;
        accept();jump(source,offset);return;
      }
    });
    scan->setDefault(true);needle->setFocus();
  }
  void search() {
    if (running || gTransferRunning.load() || engine::insideEngine()) return;
    invalidate();
    const bool tree=scope->currentIndex()!=0,remote=scope->currentIndex()==2;
    const QString root=QDir::cleanPath(folder->text()),term=needle->text(),value=replacement->text();
    if (term.isEmpty() || (tree && !root.startsWith('/')) || (remote && !current())) {
      summary->setText(FscText::tr("Check the search text, folder and connection."));return;
    }
    matchPlan::Pattern pattern(term,value,mode->isChecked(),sensitive->isChecked());
    if (!pattern.error.isEmpty()) {summary->setText(pattern.error);return;}
    if (remote && QMessageBox::question(this,windowTitle(),
        FscText::tr("Download matching files up to %1 MiB each (64 MiB total)?").arg(limit->value()),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QScopedValueRollback<bool> lock(running,true);
    if (gTransferRunning.exchange(true)) return;
    auto release=qScopeGuard([]{gTransferRunning=false;});
    auto masks=exclude->text().split(',',Qt::SkipEmptyParts);
    for (auto &m:masks) m=m.trimmed();
    auto excluded=[masks](QString path){
      if (masks.isEmpty()) return false;
      for (const auto &part:path.split('/',Qt::SkipEmptyParts)) if (QDir::match(masks,part)) return true;
      return false;
    };
    QList<Source> sources;
    QSet<QString> seen;
    for (int i=0;i<tabs->count();++i) {
      auto *ed=tabs->page(i);
      const auto path=ed->property("documentPath").toString();
      if (tree && (!matches(ed,remote) || !path.startsWith(root=="/"?root:root+"/"))) continue;
      seen.insert(path);
      Source s;
      s.editor=ed;s.open=true;s.path=path;s.origin=ed->property("documentOrigin").toString();
      s.remote=ed->property("documentIdentity").toStringList().value(0)=="remote";
      if (!s.remote) s.origin=FscText::tr("Local");
      if (excluded(path)) s.reason=FscText::tr("Excluded");
      else s.text=ed->text();
      sources.append(s);
    }
    QProgressDialog progress(windowTitle(),FscText::tr("Cancel"),0,0,this);
    progress.setWindowModality(Qt::ApplicationModal);progress.setMinimumDuration(0);progress.show();
    std::atomic<bool> stop{false};
    std::string error;
    bool incomplete=false;
    const qint64 cap=qint64(limit->value())<<20;
    if (tree) {
      auto task=std::async(std::launch::async,[&]{
        std::vector<engine::FoundFile> files;
        auto found=[&](const engine::FoundFile &f){
          if (files.size()>=maxRows) {incomplete=true;return true;}
          if (!f.isDir) files.push_back(f);
          return stop.load();
        };
        auto dir=[&](const std::string &){return stop.load();};
        (remote?engine::remoteFind:engine::localFind)(root.toStdString(),"*",found,dir,&error);
        qint64 remaining=budget;
        for (const auto &file:files) {
          if (stop) break;
          Source s;s.path=QString::fromStdString(file.path);s.remote=remote;
          if (seen.contains(s.path)) continue;
          seen.insert(s.path);
          s.origin=remote?remoteLabel:FscText::tr("Local");
          if (file.link || excluded(s.path)) s.reason=FscText::tr("Excluded");
          else if (file.size<0 || file.size>cap || file.size>remaining) s.reason=FscText::tr("Size limit");
          else {
            remaining-=file.size;
            if (!content::read(s.path,remote,file.size,[&](qint64){return stop.load();},
                  [&](const QByteArray &block){s.bytes+=block;return true;})) s.reason=FscText::tr("Unreadable");
          }
          sources.append(s);
        }
      });
      while (task.wait_for(std::chrono::milliseconds(25))!=std::future_status::ready) {
        QApplication::processEvents();
        if (progress.wasCanceled()) stop=true;
      }
      try {task.get();} catch (...) {incomplete=true;}
    }
    if (backward->isChecked()) std::reverse(sources.begin(),sources.end());
    int total=0;
    for (auto &s:sources) {
      QApplication::processEvents();
      if (stop || progress.wasCanceled() || total>=maxRows) {incomplete=true;break;}
      if (s.reason.isEmpty() && !s.open) {
        const auto decoded=EditorWindow::decodeText(s.bytes);
        if (!decoded) s.reason=FscText::tr("Binary or unsupported");
        else s.text=*decoded;
      }
      if (!s.reason.isEmpty()) {row(s.path,s.origin,s.reason);continue;}
      auto plan=pattern.run(s.text,maxRows-total,progress);
      if (plan.cancelled || !plan.error.isEmpty()) {
        invalidate();summary->setText(plan.cancelled?FscText::tr("Cancelled"):plan.error);return;
      }
      if (plan.hits.isEmpty()) continue;
      auto *parent=row(s.path,s.origin,s.open?FscText::tr("Open document"):FscText::tr("Closed file"));
      parent->setFlags(parent->flags()|Qt::ItemIsAutoTristate|Qt::ItemIsUserCheckable);
      Document doc{s,{},parent};
      int line=1,previous=0;
      for (const auto &hit:plan.hits) {
        int at=hit.start;
        line+=s.text.mid(previous,at-previous).count('\n');
        int start=qMax(0,at-38);
        QString prefix=s.text.mid(start,at-start).section('\n',-1);
        QString suffix=s.text.mid(at+hit.length,38).section('\n',0,0);
        auto before=prefix+s.text.mid(at,hit.length)+suffix,after=prefix+hit.value+suffix;
        auto *item=new QTreeWidgetItem(QStringList{QString::number(line),{},before,after});
        parent->insertChild(backward->isChecked()?0:parent->childCount(),item);
        item->setCheckState(0,Qt::Checked);
        item->setToolTip(2,Qt::convertFromPlainText(before));item->setToolTip(3,Qt::convertFromPlainText(after));
        doc.hits.append({at,hit.length,hit.value,item});
        ++total;previous=at;
      }
      parent->setExpanded(true);docs.append(doc);
    }
    if (progress.wasCanceled() || stop) {invalidate();summary->setText(FscText::tr("Cancelled"));return;}
    progress.hide();
    summary->setText(FscText::tr("%1 matches").arg(total)+
      (incomplete || stop || !error.empty()?" · "+FscText::tr("Incomplete search"):QString()));
    apply->setEnabled(total && !stop && !progress.wasCanceled());
  }
  void commit() {
    if (running || !apply->isEnabled() || gTransferRunning.load() || engine::insideEngine()) return;
    bool closed=false;
    for (const auto &d:docs) if (!d.source.open && d.item->checkState(0)!=Qt::Unchecked) closed=true;
    if (closed && QMessageBox::question(this,windowTitle(),FscText::tr("Write the selected changes to closed files? Open documents stay unsaved."),
        QMessageBox::Yes|QMessageBox::Cancel,QMessageBox::Cancel)!=QMessageBox::Yes) return;
    QScopedValueRollback<bool> lock(running,true);
    if (gTransferRunning.exchange(true)) return;
    auto release=qScopeGuard([]{gTransferRunning=false;});
    apply->setEnabled(false);
    int changed=0,skipped=0,pending=0;
    QProgressDialog progress(windowTitle(),FscText::tr("Cancel"),0,docs.size(),this);
    progress.setWindowModality(Qt::ApplicationModal);progress.setMinimumDuration(0);
    for (int i=0;i<docs.size();++i) {
      progress.setValue(i);QApplication::processEvents();
      auto &d=docs[i];
      if (progress.wasCanceled()) {d.item->setText(2,FscText::tr("Pending"));++pending;continue;}
      if (d.item->checkState(0)==Qt::Unchecked || !replace(d)) {d.item->setText(2,FscText::tr("Skipped"));++skipped;continue;}
      d.item->setText(2,d.source.open?FscText::tr("Modified in editor"):FscText::tr("Written"));++changed;
    }
    summary->setText(FscText::tr("%1 changed · %2 skipped · %3 pending").arg(changed).arg(skipped).arg(pending));
  }
};
}
