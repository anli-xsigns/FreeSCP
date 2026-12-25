#include "../preview.h"
#include <QApplication>
#include <QFile>
#include <QLabel>
#include <QPainter>
#include <QPdfWriter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTemporaryDir>

int main(int argc,char **argv) {
  QApplication app(argc,argv);
  QTemporaryDir dir;
  if (!dir.isValid()) return 1;
  const auto pdf = dir.filePath("test.pdf");
  {
    QPdfWriter writer(pdf);
    QPainter painter(&writer);
    painter.fillRect(writer.pageLayout().paintRectPixels(writer.resolution()),Qt::red);
    writer.newPage();
    painter.fillRect(writer.pageLayout().paintRectPixels(writer.resolution()),Qt::blue);
  }
  PreviewDialog pages(nullptr);
  if (!pages.load(pdf)) return 2;
  auto color = [&] {
    auto label = static_cast<QLabel*>(pages.findChild<QScrollArea*>()->widget());
    auto image = label->pixmap(Qt::ReturnByValue).toImage();
    return image.pixelColor(image.width()/2,image.height()/2);
  };
  if (color().red()<200 || color().blue()>60) return 3;
  pages.findChild<QPushButton*>("next")->click();
  if (color().blue()<200 || color().red()>60) return 4;
  pages.findChild<QPushButton*>("previous")->click();
  if (color().blue()>60) return 5;
  for (QString ext : {"jpg","png"}) {
    auto path = dir.filePath("test."+ext);
    QImage image(200,150,QImage::Format_RGB32);
    image.fill(Qt::green);
    PreviewDialog dialog(nullptr);
    if (!image.save(path) || !dialog.load(path)) return 6;
    dialog.findChild<QPushButton*>("plus")->click();
    if (dialog.findChild<QScrollArea*>()->widget()->width()<=200) return 7;
  }
  for (QString ext : {"txt","png","pdf","jpg","bin"}) {
    QFile f(dir.filePath("bad."+ext));
    if (!f.open(QIODevice::WriteOnly)) return 8;
    f.write(ext=="bin" ? "\xff" : "München");
    f.close();
    PreviewDialog dialog(nullptr);
    if (dialog.load(f.fileName()) != (ext=="txt")) return 9;
    auto text = dialog.findChild<QPlainTextEdit*>();
    if (!text->isReadOnly() || (ext=="txt" && text->toPlainText()!="München")) return 10;
  }
  qInfo("PASS PDF page colors, PNG, JPEG, zoom, read-only UTF-8 and invalid formats");
}
