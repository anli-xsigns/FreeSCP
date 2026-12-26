#pragma once
#include "storagehistory.h"
#include <QListWidget>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QSplitter>
#include <QToolTip>
#include <functional>

namespace storage {
struct Tile {
  QString path;
  qint64 bytes;
  bool folder;
  QRectF area;
};
class MapView final: public QWidget {
public:
  QList<Tile> tiles;
  long double sum=0;
  int selected=-1;
  std::function<void(int)> choose;
  std::function<void()> enter,back;
  MapView() {
    setObjectName("storageMap");
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setMinimumSize(240,190);
    setAccessibleName(FscText::tr("Storage map"));
  }
  void setRoot(const Scan &scan,const QString &path) {
    tiles.clear();
    sum=0;
    selected=-1;
    for (auto it=scan.entries.begin();it!=scan.entries.end();++it) {
      if (it.key()==path || parentPath(it.key())!=path) continue;
      const auto value=it->complete && !it->stale?it->total:-1;
      tiles.append(Tile{it.key(),value,it->folder,{}});
      if (value>0) sum+=value;
    }
    std::sort(tiles.begin(),tiles.end(),[](const Tile &a,const Tile &b){
      return a.bytes==b.bytes?a.path<b.path:a.bytes>b.bytes;
    });
    arrange();
    update();
  }
  QString description(int index) const {
    if (index<0 || index>=tiles.size()) return {};
    const auto &tile=tiles[index];
    return tile.path+" · "+(tile.bytes<0?FscText::tr("Incomplete"):
      QString::number(tile.bytes)+" B · "+QString::number(sum?double(100.L*tile.bytes/sum):0,'f',1)+" %");
  }
private:
  static QString parentPath(const QString &path) {return storage::parent(path);}
  void arrange() {
    QRectF rest(rect());
    auto left=sum;
    for (auto &tile:tiles) {
      if (tile.bytes<=0 || left<=0) {tile.area={};continue;}
      tile.area=rest;
      const double fraction=tile.bytes/left;
      if (rest.width()>rest.height()) {
        tile.area.setWidth(rest.width()*fraction);
        rest.setLeft(tile.area.right());
      } else {
        tile.area.setHeight(rest.height()*fraction);
        rest.setTop(tile.area.bottom());
      }
      left-=tile.bytes;
    }
  }
  int hit(const QPointF &point) const {
    for (int i=0;i<tiles.size();++i) if (tiles[i].area.contains(point)) return i;
    return -1;
  }
  void resizeEvent(QResizeEvent *) override {arrange();}
  void mouseMoveEvent(QMouseEvent *event) override {
    QToolTip::showText(event->globalPosition().toPoint(),description(hit(event->position())).toHtmlEscaped(),this);
  }
  void mousePressEvent(QMouseEvent *event) override {
    const auto index=hit(event->position());
    if (index>=0 && choose) choose(index);
  }
  void mouseDoubleClickEvent(QMouseEvent *event) override {
    mousePressEvent(event);
    if (hit(event->position())>=0 && enter) enter();
  }
  void keyPressEvent(QKeyEvent *event) override {
    if (event->key()==Qt::Key_Backspace && back) {back();return;}
    if ((event->key()==Qt::Key_Return || event->key()==Qt::Key_Enter) && enter) {enter();return;}
    const int step=event->key()==Qt::Key_Left || event->key()==Qt::Key_Up?-1:
      event->key()==Qt::Key_Right || event->key()==Qt::Key_Down?1:0;
    if (step && choose && !tiles.isEmpty()) choose(qBound(0,selected+step,int(tiles.size()-1)));
    else QWidget::keyPressEvent(event);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(),palette().base());
    for (int i=0;i<tiles.size();++i) {
      const auto &tile=tiles[i];
      const auto area=tile.area;
      if (area.isEmpty()) continue;
      const QColor shade=tile.folder?QColor("#14675e"):QColor::fromHsl(203+(i%4)*7,130,91+(i%3)*10);
      p.fillRect(area,shade);
      if (area.width()<4 || area.height()<4) continue;
      p.setPen(QPen(i==selected?QColor("#ffca59"):palette().base().color(),i==selected?3:1));
      p.drawRect(area.adjusted(1.5,1.5,-1.5,-1.5));
      if (area.width()<35 || area.height()<28) continue;
      p.setPen(Qt::white);
      const auto name=QFileInfo(tile.path).fileName()+(tile.folder?"/":"");
      auto label=p.fontMetrics().elidedText(name,Qt::ElideMiddle,int(area.width())-16);
      if (area.height()>55) label+="\n"+QString::number(tile.bytes)+" B";
      p.drawText(area.adjusted(8,5,-8,-5),Qt::AlignLeft|Qt::AlignVCenter,label);
    }
  }
};

inline void treeMap(QWidget *parent,const Scan &scan) {
  QDialog dialog(parent);
  dialog.setWindowTitle(FscText::tr("Storage map"));
  QVBoxLayout layout(&dialog);
  QHBoxLayout navigation;
  QPushButton back(FscText::tr("Back"));
  back.setAutoDefault(false);
  QComboBox trail;
  navigation.addWidget(&back);
  navigation.addWidget(&trail,1);
  layout.addLayout(&navigation);
  QLabel state,detail;
  state.setTextFormat(Qt::PlainText);
  detail.setTextFormat(Qt::PlainText);
  detail.setWordWrap(true);
  layout.addWidget(&state);
  QSplitter split;
  auto *view=new MapView;
  auto *list=new QListWidget;
  split.addWidget(view);
  split.addWidget(list);
  split.setStretchFactor(0,3);
  layout.addWidget(&split,1);
  layout.addWidget(&detail);
  QDialogButtonBox buttons(QDialogButtonBox::Close);
  layout.addWidget(&buttons);
  QStringList path{scan.root};
  auto render=[&](const QString &selection) {
    const auto root=path.last();
    QSignalBlocker block(trail);
    trail.clear();
    trail.addItems(path);
    trail.setCurrentIndex(path.size()-1);
    back.setEnabled(path.size()>1);
    view->setRoot(scan,root);
    const auto node=scan.entries.value(root);
    const auto status=node.changed || (node.stale && node.complete)?FscText::tr("Stale or incomplete"):
      !node.complete || scan.cancelled?FscText::tr("Incomplete"):!view->sum?FscText::tr("Empty"):FscText::tr("Measured");
    state.setText(unit(scan.blocks)+" · "+status);
    list->clear();
    int row=0;
    for (int i=0;i<view->tiles.size();++i) {
      const auto &tile=view->tiles[i];
      list->addItem(QFileInfo(tile.path).fileName()+(tile.folder?"/":""));
      if (tile.path==selection) row=i;
    }
    list->setCurrentRow(row);
  };
  auto go=[&](int level) {
    if (level<0 || level>=path.size()-1) return;
    const auto selected=path[level+1];
    path=path.mid(0,level+1);
    render(selected);
  };
  view->choose=[&](int index){list->setCurrentRow(index);};
  view->back=[&]{go(path.size()-2);};
  view->enter=[&]{
    const int i=list->currentRow();
    if (i<0 || !view->tiles[i].folder) return;
    path.append(view->tiles[i].path);
    render({});
  };
  QObject::connect(list,&QListWidget::currentRowChanged,&dialog,[&](int i) {
    view->selected=i;
    detail.setText(view->description(i));
    view->setAccessibleDescription(detail.text());
    view->update();
  });
  QObject::connect(list,&QListWidget::itemActivated,&dialog,view->enter);
  QObject::connect(&trail,&QComboBox::activated,&dialog,go);
  QObject::connect(&back,&QPushButton::clicked,&dialog,view->back);
  QObject::connect(&buttons,&QDialogButtonBox::rejected,&dialog,&QDialog::reject);
  render({});
  dialog.resize(840,530);
  view->setFocus();
  dialog.exec();
}
}
