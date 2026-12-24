#include "syncpreviewmodel.h"
#include "syncdialog.h"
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
  QMessageBox confirm(QMessageBox::Question, "Reset sync history",
    QString("Reset sync history for %1?\n\nFiles and settings will be kept. The next two-way sync will start without a previous baseline. Files present on only one side may be copied back.").arg(scope),
    QMessageBox::Cancel, parent);
  confirm.setTextFormat(Qt::PlainText);
  auto * reset = confirm.addButton("Reset history", QMessageBox::DestructiveRole);
  confirm.setDefaultButton(QMessageBox::Cancel);
  confirm.exec();
  if (confirm.clickedButton() != reset) return false;
  if (!Profile::clearHistory(key)) {
    appMessage(parent, "Reset sync history", "Could not reset the synchronization history.");
    return false;
  }
  return true;
}

void showDialog(QWidget * parent, const QString & leftPath, const QString & rightPath,
                bool local, const Profile & profile, const QString & label)
{
  QDialog dlg(parent);
  dlg.setWindowTitle("Synchronize");
  dlg.resize(600, 420);
  const auto & key = profile.key;
  const auto pairKey = key.isEmpty() ? QString() : profile.historyKey(leftPath, rightPath);
  auto remote = local ? nullptr : engineBackend(pairKey);
  auto store = settingsStore(pairKey);
  DialogModel model(loadOptions(key), local, store != nullptr);
  const auto & options = model.options();
  Session session(leftPath, rightPath, remote.get(), store.get(), [&](const QString & title, Session::Task task) {
    QProgressDialog progress(title, QString(), 0, 0, &dlg);
    progress.setCancelButton(nullptr);
    progress.setWindowModality(Qt::ApplicationModal);
    progress.setMinimumDuration(0);
    auto work = std::async(std::launch::async, std::move(task));
    progress.show();
    while (work.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready)
      QApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
    work.get();
  });

  auto * v = new QVBoxLayout(&dlg);
  auto * form = new QFormLayout;
  form->addRow(local ? "Left:" : "Local:", new QLabel(leftPath));
  form->addRow(local ? "Right:" : "Remote:", new QLabel(rightPath));
  auto * dir = new QComboBox; dir->addItems({ "Local \xE2\x86\x92 Remote (upload)", "Remote \xE2\x86\x92 Local (download)", "Both directions" });
  if (local) {
    dir->setItemText(0, "Left → Right");
    dir->setItemText(1, "Right → Left");
  }
  dir->setCurrentIndex(int(options.direction));
  form->addRow("Direction:", dir);
  auto * exclude = new QLineEdit(options.exclusions.join("; "));
  exclude->setClearButtonEnabled(true);
  exclude->setPlaceholderText("No exclusions");
  form->addRow("&Exclude:", exclude);
  auto * hint = new QLabel("Names at any depth, separated by ;  —  .DS_Store; *.tmp; node_modules/");
  hint->setWordWrap(true);
  form->addRow("", hint);
  auto * cbDel = new QCheckBox("Delete files missing on the source");
  form->addRow("", cbDel);
  auto * track = new QCheckBox("Track file and folder deletions using sync history");
  track->setChecked(options.trackDeletes);
  track->setEnabled(model.canTrack());
  form->addRow("", track);
  auto * bothHint = new QLabel;
  bothHint->setWordWrap(true);
  form->addRow("", bothHint);
  auto * deletionHint = new QLabel("With exclusions, remote sync keeps entire target-only folders to protect their contents.");
  deletionHint->setWordWrap(true);
  form->addRow("", deletionHint);
  auto updateControls = [&] {
    const QSignalBlocker block(cbDel);
    cbDel->setEnabled(!model.both());
    cbDel->setChecked(options.mirrorDeletes());
    track->setVisible(model.both());
    bothHint->setVisible(model.both());
    deletionHint->setVisible(model.showFolderWarning());
    if (!model.both()) return;
    switch (model.hint(store && store->contains())) {
      case DialogModel::Hint::CopyMissing:
        bothHint->setText("One-sided files are copied to the other side, including previously deleted files.");
        break;
      case DialogModel::Hint::FirstSync:
        bothHint->setText("First sync for this folder pair saves a baseline. No files will be deleted.");
        break;
      case DialogModel::Hint::TrackChanges:
        bothHint->setText("Deleted files and folders are removed on the other side only if unchanged. New or changed contents restore the folder. Excluded items are kept.");
        break;
    }
  };
  updateControls();
  v->addLayout(form);
  auto * list = new QTableView;
  auto * previewModel = new PreviewModel(local, [](std::int64_t size) {
    return u8(engine::formatSize(size));
  }, list);
  list->setModel(previewModel);
  list->setEditTriggers(QAbstractItemView::NoEditTriggers); list->verticalHeader()->setVisible(false);
  list->horizontalHeader()->setStretchLastSection(true); list->setColumnWidth(1, 320);
  v->addWidget(list, 1);
  auto * bb = new QDialogButtonBox; auto * bCompare = bb->addButton("Compare", QDialogButtonBox::ActionRole);
  auto * bReset = bb->addButton("Reset sync history…", QDialogButtonBox::ResetRole);
  bReset->setEnabled(Profile::hasHistory(key));
  bReset->setAutoDefault(false);
  auto * bApply = bb->addButton("Synchronize", QDialogButtonBox::AcceptRole); bApply->setEnabled(false);
  bb->addButton(QDialogButtonBox::Close);
  v->addWidget(bb);
  QObject::connect(bb, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
  auto resetPreview = [&] {
    session.discard();
    bApply->setText("Synchronize");
    bApply->setEnabled(false);
    previewModel->setPreview({});
    dlg.setWindowTitle("Synchronize");
  };
  QObject::connect(bReset, &QPushButton::clicked, &dlg, [&] {
    const auto scope = local ? QString("this local folder pair") :
      QString("all folder pairs of “%1”").arg(label);
    if (!confirmReset(&dlg, key, scope)) return;
    resetPreview();
    updateControls();
    bReset->setEnabled(false);
  });
  auto optionsChanged = [&] {
    resetPreview();
    updateControls();
  };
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
    resetPreview();
    deletionHint->setVisible(model.showFolderWarning());
  });

  QObject::connect(bCompare, &QPushButton::clicked, &dlg, [&] {
    resetPreview();
    if (!model.valid()) {
      appMessage(&dlg, "Synchronize", "Enter names or patterns with * and ?. Use a trailing / for folders only.");
      return;
    }
    try {
      const auto preview = session.compare(options);
      previewModel->setPreview(preview);
      saveOptions(key, options);
      const auto button = DialogModel::button(*preview);
      if (button == DialogModel::Button::SaveHistory) bApply->setText("Save sync history");
      bApply->setEnabled(button != DialogModel::Button::Disabled);
      dlg.setWindowTitle(QString("Synchronize \xE2\x80\x94 %1 change(s)").arg(previewModel->rowCount()));
    } catch (const std::exception & error) {
      resetPreview();
      appMessage(&dlg, "Synchronize", QString::fromUtf8(error.what()));
    }
  });
  QObject::connect(bApply, &QPushButton::clicked, &dlg, [&] {
    try {
      const auto preview = previewModel->preview();
      if (!preview) return;
      const auto confirmation = DialogModel::confirmation(*preview);
      if (confirmation == DialogModel::Confirmation::History && QMessageBox::question(&dlg, "Synchronize",
          QString("Permanently delete %1 item(s) listed in the preview and apply the other changes?")
            .arg(preview->historyDeletions), QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
      if (confirmation == DialogModel::Confirmation::Mirror && QMessageBox::question(&dlg, "Synchronize",
          "Apply the preview with deletion enabled?", QMessageBox::Yes | QMessageBox::Cancel,
          QMessageBox::Cancel) != QMessageBox::Yes) return;
      session.apply(preview);
      dlg.accept();
    } catch (const HistoryUpdateError & error) {
      const bool historyOnly = previewModel->rowCount() == 0;
      resetPreview();
      const auto message = historyOnly
        ? QStringLiteral("No file changes were needed. Sync history could not be saved.")
        : QStringLiteral("File synchronization finished, but sync history could not be updated.");
      appMessage(&dlg, "Sync history", message + "\n\n" + QString::fromUtf8(error.what()));
      dlg.accept();
    } catch (const std::exception & error) {
      resetPreview();
      updateControls();
      bReset->setEnabled(Profile::hasHistory(key));
      appMessage(&dlg, "Synchronize", QString::fromUtf8(error.what()));
    }
  });
  dlg.exec();
  if (model.valid()) saveOptions(key, options);
}
} // namespace directorySync
