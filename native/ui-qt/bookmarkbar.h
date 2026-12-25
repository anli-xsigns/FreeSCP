#pragma once
#include <QDir>
#include <QMenu>
#include <QResizeEvent>
#include <QToolButton>
#include <functional>

class BookmarkBar final : public QWidget {
  QToolButton * more = new QToolButton(this);
  QMenu * menu = new QMenu(more);
  QList<QToolButton *> buttons;
  QStringList paths;
  QString current;
  void arrange() {
    menu->clear();
    int x = 0;
    bool overflow = false;
    for (int i=0; i<buttons.size(); ++i) {
      auto * b = buttons[i];
      const int w = b->sizeHint().width();
      if (!overflow && x+w <= width()-(i+1==buttons.size()?0:32)) {
        b->setGeometry(x,0,w,height());
        b->show();
        x+=w;
      } else {
        b->hide();
        overflow = true;
        auto * action=menu->addAction(QString(paths[i]).replace("&","&&"),b,&QToolButton::click);
        action->setData(paths[i]);
      }
    }
    more->setGeometry(x,0,32,height());
    more->setVisible(overflow);
  }
  void resizeEvent(QResizeEvent *) override { arrange(); }
public:
  std::function<void(QString,QString)> visit;
  explicit BookmarkBar(QWidget * parent) : QWidget(parent) {
    setObjectName("bookmarkBar");
    more->setObjectName("moreBookmarks");
    more->setText("…");
    more->setMenu(menu);
    more->setAutoRaise(true);
    more->setPopupMode(QToolButton::InstantPopup);
    setFixedHeight(qMax(26,more->sizeHint().height()));
    setSizePolicy(QSizePolicy::Ignored,QSizePolicy::Fixed);
    hide();
  }
  void populate(const QString & scope, QStringList next) {
    next.removeDuplicates();
    if (scope==current && paths==next) return;
    current=scope;
    paths=next;
    for (auto * b : buttons) { b->hide(); b->deleteLater(); }
    buttons.clear();
    QStringList labels;
    for (const auto & p : paths) labels << (p=="/" ? p : QFileInfo(p).fileName());
    for (int i=0; i<paths.size(); ++i) {
      auto * button = new QToolButton(this);
      buttons << button;
      const auto target = paths[i];
      const auto label = labels.count(labels[i])>1 || labels[i].isEmpty() ? target : labels[i];
      button->setText(QString(label).replace("&","&&"));
      button->setToolTip(target);
      button->setAutoRaise(true);
      connect(button,&QToolButton::clicked,this,[this,target,scope] {
        if (visit && scope==current && paths.contains(target)) visit(target,scope);
      });
    }
    arrange();
  }
};
