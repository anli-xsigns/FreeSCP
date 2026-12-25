#pragma once
#include <QDialog>
#include <QImage>

class QLabel;
class QPushButton;
class QScrollArea;
class QPlainTextEdit;

class PreviewDialog : public QDialog {
  QLabel *canvas, *position;
  QScrollArea *scroll;
  QPlainTextEdit *text;
  QPushButton *previous, *next, *plus, *minus;
  QImage image;
  QByteArray pdf;
  int page = 0, pages = 0;
  double zoom = 1;
  bool render(int index);
  void display();
public:
  explicit PreviewDialog(QWidget *parent);
  bool load(const QString &path);
};
