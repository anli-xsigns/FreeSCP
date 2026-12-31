#include "deletionreview.h"
#include "handbook.h"
#include "synclog.h"
#include "translations.h"
#include "syncpreviewmodel.h"
#include "syncplanner.h"
#include "syncdialog.h"
#include "syncfilters.h"
#include "directorypairsettings.h"
#include "syncdialogmodel.h"
#include <QSignalBlocker>
#include "syncadapters.h"
#include "uicommon.h"
#include <QApplication>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QProgressDialog>
#include <QTableView>
#include <QVBoxLayout>
#include <chrono>
#include <future>

namespace directorySync {
bool confirmReset(QWidget * parent, const QString & key, const QString & scope)
{
  if (!Profile::hasHistory(key)) return false;
  QMessageBox confirm(QMessageBox::Question, FscText::tr("Reset sync history"),
    FscText::tr("Reset sync history for %1?\n\nFiles and settings will be kept. The next two-way sync will start without a previous baseline. Files present on only one side may be copied back.").arg(scope),
    QMessageBox::Cancel, parent);
  confirm.setTextFormat(Qt::PlainText);
  auto * reset = confirm.addButton(FscText::tr("Reset history"), QMessageBox::DestructiveRole);
  confirm.setDefaultButton(QMessageBox::Cancel);
  confirm.exec();
  if (confirm.clickedButton() != reset) return false;
  if (!Profile::clearHistory(key)) {
    appMessage(parent, FscText::tr("Reset sync history"), FscText::tr("Could not reset the synchronization history."));
    return false;
  }
  return true;
}

QString showDialog(QWidget * parent, const QString & leftPath, const QString & rightPath,
                bool local, const Profile & profile, const QString & label, const QString &bookmarks,const NamedPair *fixed,
                const std::function<QStringList(bool)> &selection)
{
  QString evidence;
  QDialog dlg(parent);
  dlg.setWindowTitle(FscText::tr("Synchronize"));
  dlg.resize(600, 420);
  auto key = profile.key;
  const QStringList refs{"local",local ? "local" : profile.key+"@"+profile.endpoint};
  QString first=leftPath, second=rightPath, loaded;
  auto *leftLabel=new QLabel(first);
  auto *rightLabel=new QLabel(second);
  for (auto *l : {leftLabel,rightLabel}) {
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
  }
  const auto pairKey = key.isEmpty() ? QString() : profile.historyKey(leftPath, rightPath);
  std::unique_ptr<RemoteBackend> remote;
  std::unique_ptr<BaselineStore> store;
  DialogModel model(loadOptions(key), local, !pairKey.isEmpty());
  const auto & options = model.options();
  std::unique_ptr<Session> session;
  auto runner = [&](const QString & title, Session::Task task) {
    QProgressDialog progress(title, QString(), 0, 0, &dlg);
    progress.setCancelButton(nullptr);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    auto work = std::async(std::launch::async, std::move(task));
    progress.show();
    while (work.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready)
      QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    work.get();
  };

  auto * v = new QVBoxLayout(&dlg);
  auto * form = new QFormLayout;
  if (!local) {
    auto *connection=new QLabel(label);
    connection->setTextFormat(Qt::PlainText);
    form->addRow(FscText::tr("Connection"),connection);
  }
  form->addRow(local ? FscText::tr("Left:") : FscText::tr("Local:"), leftLabel);
  form->addRow(local ? FscText::tr("Right:") : FscText::tr("Remote:"), rightLabel);
  auto * dir = new QComboBox; dir->addItems({ FscText::tr("Local \xE2\x86\x92 Remote (upload)"), FscText::tr("Remote \xE2\x86\x92 Local (download)"), FscText::tr("Both directions") });
  if (local) {
    dir->setItemText(0, FscText::tr("Left → Right"));
    dir->setItemText(1, FscText::tr("Right → Left"));
  }
  dir->setCurrentIndex(int(options.direction));
  form->addRow(FscText::tr("Direction:"), dir);
  dir->setObjectName("syncDirection");
  auto * exclude = new QLineEdit(options.exclusions.join("; "));
  exclude->setObjectName("syncExclude");
  exclude->setClearButtonEnabled(true);
  exclude->setPlaceholderText(FscText::tr("No exclusions"));
  form->addRow(FscText::tr("&Exclude:"), exclude);
  auto * hint = new QLabel(FscText::tr("Separate rules with ;  —  *.log; node_modules/; ./src/cache/"));
  hint->setWordWrap(true);
  form->addRow("", hint);
  const auto marked=selection?selection(false):QStringList{};
  auto *only=new QCheckBox(FscText::tr("Synchronize selection only"));
  only->setObjectName("syncSelectionOnly");
  only->setEnabled(!marked.isEmpty());
  if (!fixed) form->addRow("",only); else { only->setParent(&dlg); only->hide(); }
  auto checkSelection=[&](bool verify=true){
    if (only->isChecked() && (!selection || marked.isEmpty() || selection(verify)!=marked ||
        first!=leftPath || second!=rightPath))
      throw std::runtime_error(FscText::tr("Selection changed. Reopen synchronization.").toStdString());
  };
  auto * cbDel = new QCheckBox(FscText::tr("Delete files missing on the source"));
  form->addRow("", cbDel);
  auto * track = new QCheckBox(FscText::tr("Track file and folder deletions using sync history"));
  track->setChecked(options.trackDeletes);
  track->setEnabled(model.canTrack());
  form->addRow("", track);
  auto * bothHint = new QLabel;
  bothHint->setWordWrap(true);
  form->addRow("", bothHint);
  auto * deletionHint = new QLabel(FscText::tr("With exclusions, remote sync keeps entire target-only folders to protect their contents."));
  deletionHint->setWordWrap(true);
  form->addRow("", deletionHint);
  auto *profiles=new ProfileBar(&dlg);
  auto *filters=new FilterButton(exclude,profiles,0,local ? 0 : engine::activeSessionId());
  form->addRow("",filters);
  profiles->current=[&] {
    NamedPair p{first,second,refs,options,loaded,{}};
    if (!model.valid()) p.left.clear();
    return filters->snapshot(p);
  };
  auto historyKey=[&] {
    if (loaded.isEmpty()) return pairKey;
    return Profile{key,profile.endpoint+"/"+profiles->current().scope()}.historyKey(first,second);
  };
  auto updateControls = [&] {
    const QSignalBlocker block(cbDel);
    cbDel->setEnabled(!model.both());
    cbDel->setChecked(options.mirrorDeletes());
    track->setVisible(model.both());
    bothHint->setVisible(model.both());
    deletionHint->setVisible(model.showFolderWarning());
    if (!model.both()) return;
    switch (model.hint(!historyKey().isEmpty() && QSettings().contains(historyKey()))) {
      case DialogModel::Hint::CopyMissing:
        bothHint->setText(FscText::tr("One-sided files are copied to the other side, including previously deleted files."));
        break;
      case DialogModel::Hint::FirstSync:
        bothHint->setText(FscText::tr("First sync for this folder pair saves a baseline. No files will be deleted."));
        break;
      case DialogModel::Hint::TrackChanges:
        bothHint->setText(FscText::tr("Deleted files and folders are removed on the other side only if unchanged. New or changed contents restore the folder. Excluded items are kept."));
        break;
    }
  };
  updateControls();
  v->addWidget(profiles);
  v->addLayout(form);
  auto * list = new QTableView;
  auto * previewModel = new PreviewModel(local, [](std::int64_t size) {
    return u8(engine::formatSize(size));
  }, list);
  list->setModel(previewModel);
  list->setEditTriggers(QAbstractItemView::NoEditTriggers); list->verticalHeader()->setVisible(false);
  list->horizontalHeader()->setStretchLastSection(true); list->setColumnWidth(1, 320);
  v->addWidget(list, 1);
  auto *moves=new QComboBox(&dlg);
  moves->setObjectName("syncMoves");
  moves->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
  moves->hide();
  v->addWidget(moves);
  std::vector<MovePair> choices;
  auto showMoves=[&] {
    moves->clear();
    const auto snapshot=previewModel->preview();
    if (!snapshot || fixed || local || !snapshot->mirrorDeletes || !engine::exclusiveRenameSupported()) {
      moves->hide();
      return;
    }
    choices=moveCandidates(snapshot->items);
    moves->setVisible(!choices.empty());
    moves->addItem(FscText::tr("Possible moves – select a pair to replace copying and deletion"));
    for (auto pair:choices) moves->addItem(QString::fromStdString(
      snapshot->items[pair.first].name+" → "+snapshot->items[pair.second].name));
  };
  QObject::connect(moves,&QComboBox::activated,&dlg,[&](int index){
    if (index<=0 || size_t(index)>choices.size()) return;
    const auto pair=choices[index-1];
    const auto snapshot=previewModel->preview();
    const auto text=moves->itemText(index);
    moves->setCurrentIndex(0);
    QMessageBox question(QMessageBox::Question,FscText::tr("Confirm move"),
        FscText::tr("Move this file instead of copying and deleting? Name, size and modification time match. Contents have not been compared.")+"\n"+text,
        QMessageBox::Yes|QMessageBox::Cancel,&dlg);
    question.setTextFormat(Qt::PlainText);
    question.setDefaultButton(QMessageBox::Cancel);
    if (question.exec()!=QMessageBox::Yes || snapshot!=previewModel->preview()) return;
    previewModel->setPreview(session->confirmMove(snapshot,pair.first,pair.second));
    dlg.setWindowTitle(FscText::tr("Synchronize — %1 change(s)").arg(previewModel->rowCount()));
    showMoves();
  });
  auto * bb = new QDialogButtonBox; auto * bCompare = bb->addButton(FscText::tr("Compare"), QDialogButtonBox::ActionRole);
  auto * bReset = bb->addButton(FscText::tr("Reset sync history…"), QDialogButtonBox::ResetRole);
  bReset->setEnabled(Profile::hasHistory(key));
  bReset->setAutoDefault(false);
  auto * bApply = bb->addButton(FscText::tr("Synchronize"), QDialogButtonBox::AcceptRole); bApply->setEnabled(false);
  bb->addButton(handbook::button(&dlg,"sync"),QDialogButtonBox::HelpRole);
  bb->addButton(QDialogButtonBox::Close);
  v->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  auto resetPreview = [&] {
    session.reset();
    bApply->setText(FscText::tr("Synchronize"));
    bApply->setEnabled(false);
    previewModel->setPreview({});
    moves->hide();
    dlg.setWindowTitle(FscText::tr("Synchronize"));
  };
  QObject::connect(bReset, &QPushButton::clicked, &dlg, [&] {
    const auto scope = local ? FscText::tr("this local folder pair") :
      FscText::tr("all folder pairs of “%1”").arg(label);
    if (!confirmReset(&dlg, key, scope)) return;
    resetPreview();
    updateControls();
    bReset->setEnabled(false);
  });
  auto optionsChanged = [&] {
    resetPreview();
    updateControls();
  };
  QObject::connect(only,&QCheckBox::toggled,&dlg,optionsChanged);
  QObject::connect(track, &QCheckBox::toggled, &dlg, [&](bool checked) {
    model.setTrackDeletes(checked);
    optionsChanged();
  });
  QObject::connect(dir, &QComboBox::currentIndexChanged, &dlg, [&](int index) {
    model.setDirection(Direction(index));
    optionsChanged();
  });
  QObject::connect(cbDel, &QCheckBox::toggled, &dlg, [&](bool checked) {
    model.setDeleteOneWay(checked);
    optionsChanged();
  });
  QObject::connect(exclude, &QLineEdit::textChanged, &dlg, [&](const QString & text) {
    model.setExclusions(text);
    optionsChanged();
    deletionHint->setVisible(model.showFolderWarning());
  });

  filters->invalidate=optionsChanged;
  profiles->load=[&](const NamedPair &p) {
    resetPreview();
    loaded=p.id;
    first=p.left;
    second=p.right;
    only->setEnabled(!marked.isEmpty() && first==leftPath && second==rightPath);
    key=local ? Profile::local(first,second).key : profile.key;
    leftLabel->setText(first);
    rightLabel->setText(second);
    dir->setCurrentIndex(int(p.options.direction));
    exclude->setText(p.options.exclusions.join("; "));
    filters->restore(p);
    track->setChecked(p.options.trackDeletes);
    model.setDirection(Direction::Upload);
    model.setDeleteOneWay(p.options.deleteOneWay);
    model.setDirection(p.options.direction);
    model.setTrackDeletes(p.options.trackDeletes);
    model.setExclusions(exclude->text());
    updateControls();
    bReset->setEnabled(Profile::hasHistory(key));
  };
  if (!local && !bookmarks.isEmpty()) {
    const auto entries=directoryPairs::read(bookmarks);
    if (!entries.isEmpty()) {
      auto *pairs=new QComboBox;
      pairs->setObjectName("syncDirectoryPairs");
      pairs->addItem(FscText::tr("Directory pairs"));
      for (const auto &p : entries) pairs->addItem(p.name);
      form->addRow(pairs);
      QObject::connect(pairs,&QComboBox::activated,&dlg,[&,entries,pairs](int i) {
        if (i<=0 || !model.valid()) return;
        const auto &item=entries.at(i-1);
        NamedPair p{item.local,item.remote,refs,options,"bookmark",{}};
        if (p.valid()) { profiles->load(p); profiles->findChild<QComboBox*>("syncProfiles")->setCurrentIndex(0); }
        pairs->setCurrentIndex(0);
      });
    }
  }
  bCompare->setObjectName("syncCompare");
  bApply->setObjectName("syncApply");
  QObject::connect(bCompare, &QPushButton::clicked, &dlg, [&] {
    resetPreview();
    if (!model.valid()) {
      appMessage(&dlg, FscText::tr("Synchronize"), FscText::tr("Enter names or patterns with * and ?. Use a trailing / for folders only."));
      return;
    }
    try {
      const auto history=historyKey();
      remote=local ? nullptr : engineBackend(history);
      store=settingsStore(history);
      session=std::make_unique<Session>(first,second,remote.get(),store.get(),runner);
      checkSelection();
      auto current=options;
      if (only->isChecked()) current.selection=marked;
      const auto preview = session->compare(current);
      previewModel->setPreview(preview);
      showMoves();
      if (loaded.isEmpty()) saveOptions(key, options);
      const auto button = DialogModel::button(*preview);
      if (button == DialogModel::Button::SaveHistory) bApply->setText(FscText::tr("Save sync history"));
      bApply->setEnabled(button != DialogModel::Button::Disabled || fixed);
      if (fixed && !preview->canApply()) bApply->setText(FscText::tr("Continue without changes"));
      dlg.setWindowTitle(FscText::tr("Synchronize \xE2\x80\x94 %1 change(s)").arg(previewModel->rowCount()));
    } catch (const std::exception & error) {
      resetPreview();
      appMessage(&dlg, FscText::tr("Synchronize"), QString::fromUtf8(error.what()));
      if (fixed) dlg.reject();
    }
  });
  QObject::connect(bApply, &QPushButton::clicked, &dlg, [&] {
    try {
      const auto preview = previewModel->preview();
      if (!preview) return;
      checkSelection(false);
      const auto confirmation = DialogModel::confirmation(*preview);
      if (confirmation == DialogModel::Confirmation::History && QMessageBox::question(&dlg, FscText::tr("Synchronize"),
          FscText::tr("Permanently delete %1 item(s) listed in the preview and apply the other changes?")
            .arg(preview->historyDeletions), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
      if (confirmation == DialogModel::Confirmation::Mirror && QMessageBox::question(&dlg, FscText::tr("Synchronize"),
          FscText::tr("Apply the preview with deletion enabled?"), QMessageBox::Yes | QMessageBox::Cancel,
          QMessageBox::Cancel) != QMessageBox::Yes) return;
      if (!deletionReview::approve(&dlg,deletionReview::changes(preview->items,first,second,!local),
                                   FscText::tr("Permanent deletion"),[&]{return previewModel->preview()==preview;})) return;
      syncLog::Run record(syncLog::Manual,first,second,int(options.direction),loaded.isEmpty()?QString():QSettings().value("syncProfiles/"+loaded+"/name").toString());
      try {
        checkSelection();
        if (!fixed || preview->canApply()) session->apply(preview);
        record.batch(preview->items,true);
      } catch (const HistoryUpdateError &) {
        record.batch(preview->items,true);
        record.result=syncLog::History;
        evidence=record.save();
        throw;
      } catch (...) {
        record.batch(preview->items,false);
        evidence=record.save();
        throw;
      }
      evidence=record.save();
      dlg.accept();
    } catch (const HistoryUpdateError & error) {
      const bool historyOnly = previewModel->rowCount() == 0;
      resetPreview();
      const auto message = historyOnly
        ? FscText::tr("No file changes were needed. Sync history could not be saved.")
        : FscText::tr("File synchronization finished, but sync history could not be updated.");
      appMessage(&dlg, FscText::tr("Sync history"), message + "\n\n" + QString::fromUtf8(error.what()));
      dlg.accept();
    } catch (const std::exception & error) {
      resetPreview();
      updateControls();
      bReset->setEnabled(Profile::hasHistory(key));
      appMessage(&dlg, FscText::tr("Synchronize"), QString::fromUtf8(error.what()));
      if (fixed) dlg.reject();
    }
  });
  if (fixed) {
    if (!fixed->valid() || fixed->refs!=refs || fixed->left!=first || fixed->right!=second) return {};
    profiles->load(*fixed);
    profiles->setEnabled(false);
    filters->setEnabled(false);
    for (auto *w:QList<QWidget*>{dir,exclude,cbDel,track,bReset}) w->setEnabled(false);
    dlg.setWindowTitle(FscText::tr("Synchronize")+"  "+fixed->name);
  }
  dlg.exec();
  if (loaded.isEmpty() && model.valid()) saveOptions(key, options);
  return evidence;
}
} // namespace directorySync
