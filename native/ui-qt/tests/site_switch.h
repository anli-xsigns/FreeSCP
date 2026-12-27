// Exercise the visible Qt controls even when Cocoa would translate standard buttons itself.
static void checkSwitch(bool german) {
  auto *dlg=qobject_cast<QDialog*>(QApplication::activeModalWidget());
  CHECK(dlg);
  auto *tree=dlg->findChild<QTreeWidget*>();
  auto *host=dlg->findChild<QLineEdit*>("loginHost");
  auto select=[&](QString name){
    auto found=tree->findItems(name,Qt::MatchExactly|Qt::MatchRecursive);
    CHECK(!found.isEmpty());
    tree->setCurrentItem(found.first(),0,QItemSelectionModel::ClearAndSelect);
  };
  auto answer=[&](QString choice){
    QTimer::singleShot(60,[=]{
      auto *box=qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
      CHECK(box && box->isVisible() && box->defaultButton()==box->button(QMessageBox::Cancel));
      QStringList actual;
      for(auto *b:box->buttons()) {
        CHECK(b->isVisible() && b->width()>0 && b->height()>0);
        actual.append(b->text().remove('&'));
      }
      QStringList expected=german?QStringList{"Abbrechen","Speichern","Verwerfen"}:
                                  QStringList{"Cancel","Save","Discard"};
      if(choice=="keep") expected.append(german?"Entwurf behalten":"Keep draft");
      actual.sort();expected.sort();
      qInfo()<<"BUTTONS"<<actual;
      CHECK(actual==expected);
      auto path=qEnvironmentVariable("TEST_SITE_SHOTS");
      if(!path.isEmpty()) CHECK(box->grab().save(path+"-"+choice+".png"));
      if(choice=="escape") QTest::keyClick(box,Qt::Key_Escape);
      else if(choice=="keep") {
        for(auto *b:box->buttons()) if(box->buttonRole(b)==QMessageBox::ActionRole) {b->click();return;}
        CHECK(false);
      } else {
        if(choice=="save") QTimer::singleShot(50,[]{
          auto *prompt=qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
          CHECK(prompt);prompt->accept();
        });
        box->button(choice=="discard"?QMessageBox::Discard:choice=="save"?QMessageBox::Save:QMessageBox::Cancel)->click();
      }
    });
  };
  select("Visible");host->setText("edited.invalid");
  for(auto action:{"cancel","escape"}) {
    answer(action);select("Single");
    CHECK(tree->currentItem()->text(0)=="Visible" && host->text()=="edited.invalid");
  }
  answer("discard");select("Single");
  CHECK(tree->currentItem()->text(0)=="Single" && QSettings().value("sites/Visible/host")=="test.invalid");
  host->setText("saved.invalid");answer("save");select("Visible");QApplication::processEvents();
  CHECK(QSettings().value("sites/Single/host")=="saved.invalid");
  tree->setCurrentItem(tree->topLevelItem(0),0,QItemSelectionModel::ClearAndSelect);
  host->setText("draft.invalid");answer("keep");select("A");
  CHECK(host->text()=="draft.invalid");
  qInfo()<<"PASS switch"<<german<<QApplication::platformName();
  dlg->reject();
}
