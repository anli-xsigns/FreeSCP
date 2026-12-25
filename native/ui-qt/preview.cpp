#include "preview.h"
#include "translations.h"
#include <QFileInfo>
#include <QImageReader>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScopeGuard>
#include <QStringConverter>
#include <QVBoxLayout>
#include <cmath>
#include <memory>
#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#else
#include <poppler-document.h>
#include <poppler-page.h>
#include <poppler-page-renderer.h>
#endif

PreviewDialog::PreviewDialog(QWidget *parent) : QDialog(parent) {
  setObjectName("preview");
  resize(820,640);
  auto layout = new QVBoxLayout(this);
  auto bar = new QHBoxLayout;
  layout->addLayout(bar);
  auto button = [&](const QString &caption, const QString &name, auto fn) {
    auto b = new QPushButton(caption);
    b->setObjectName(name);
    b->setAutoDefault(false);
    bar->addWidget(b);
    connect(b,&QPushButton::clicked,this,fn);
    return b;
  };
  auto turn = [this](int i) {
    if (!render(i)) position->setText(FscText::tr("Cannot display page"));
  };
  previous = button(FscText::tr("Previous"),"previous",[=]{ turn(page-1); });
  position = new QLabel;
  position->setObjectName("page");
  bar->addWidget(position);
  next = button(FscText::tr("Next"),"next",[=]{ turn(page+1); });
  bar->addStretch();
  minus = button("−","minus",[this]{ zoom /= 1.25; display(); });
  plus = button("+","plus",[this]{ zoom *= 1.25; display(); });
  button(FscText::tr("Close"),"close", [this]{ reject(); });
  canvas = new QLabel;
  canvas->setScaledContents(true);
  scroll = new QScrollArea;
  scroll->setAlignment(Qt::AlignCenter);
  scroll->setWidget(canvas);
  layout->addWidget(scroll);
  text = new QPlainTextEdit;
  text->setReadOnly(true);
  layout->addWidget(text);
}

void PreviewDialog::display() {
  previous->setVisible(pages>0);
  next->setVisible(pages>0);
  previous->setEnabled(page>0);
  next->setEnabled(page+1<pages);
  position->setText(pages ? QString("%1 / %2").arg(page+1).arg(pages) : QString());
  const bool visual = !image.isNull();
  text->setVisible(!visual);
  scroll->setVisible(visual);
  plus->setVisible(visual);
  minus->setVisible(visual);
  if (!visual) return;
  zoom = qBound(0.05,zoom,8.0);
  plus->setEnabled(zoom<8);
  minus->setEnabled(zoom>0.05);
  canvas->setPixmap(QPixmap::fromImage(image));
  canvas->resize((image.size()*zoom).expandedTo(QSize(1,1)));
}

bool PreviewDialog::render(int index) {
  if (index<0 || (index && index>=pages)) return false;
  QImage frame;
#ifdef __APPLE__
  auto provider = CGDataProviderCreateWithData(nullptr,pdf.constData(),pdf.size(),nullptr);
  if (!provider) return false;
  auto doc = CGPDFDocumentCreateWithProvider(provider);
  CGDataProviderRelease(provider);
  if (!doc) return false;
  auto cleanup = qScopeGuard([&]{ CGPDFDocumentRelease(doc); });
  if (!CGPDFDocumentIsUnlocked(doc)) return false;
  pages = int(CGPDFDocumentGetNumberOfPages(doc));
  auto sheet = CGPDFDocumentGetPage(doc,index+1);
  if (!sheet) return false;
  auto size = CGPDFPageGetBoxRect(sheet,kCGPDFCropBox).size;
  if (CGPDFPageGetRotationAngle(sheet)%180) std::swap(size.width,size.height);
  if (!(size.width>0 && size.height>0 && size.width<=4096 && size.height<=4096)) return false;
  frame = QImage(int(std::ceil(size.width*1.5)),int(std::ceil(size.height*1.5)),QImage::Format_ARGB32_Premultiplied);
  if (frame.isNull()) return false;
  frame.fill(Qt::white);
  auto space = CGColorSpaceCreateDeviceRGB();
  auto context = CGBitmapContextCreate(frame.bits(),frame.width(),frame.height(),8,frame.bytesPerLine(),
      space,kCGImageAlphaPremultipliedFirst | kCGBitmapByteOrder32Host);
  CGColorSpaceRelease(space);
  if (!context) return false;
  CGContextConcatCTM(context,CGPDFPageGetDrawingTransform(sheet,kCGPDFCropBox,
      CGRectMake(0,0,frame.width(),frame.height()),0,true));
  CGContextDrawPDFPage(context,sheet);
  CGContextRelease(context);
#else
  std::unique_ptr<poppler::document> doc(poppler::document::load_from_raw_data(pdf.constData(),int(pdf.size())));
  if (!doc || doc->is_locked()) return false;
  pages = doc->pages();
  std::unique_ptr<poppler::page> sheet(doc->create_page(index));
  if (!sheet) return false;
  const auto rect = sheet->page_rect();
  if (!(rect.width()>0 && rect.height()>0 && rect.width()<=4096 && rect.height()<=4096)) return false;
  poppler::page_renderer renderer;
  renderer.set_image_format(poppler::image::format_argb32);
  auto bitmap = renderer.render_page(sheet.get(),108,108);
  if (!bitmap.is_valid()) return false;
  frame = QImage(reinterpret_cast<const uchar*>(bitmap.data()),bitmap.width(),bitmap.height(),
                 bitmap.bytes_per_row(),QImage::Format_ARGB32).copy();
#endif
  if (frame.isNull()) return false;
  image = frame;
  page = index;
  display();
  return true;
}

bool PreviewDialog::load(const QString &path) {
  QFile file(path);
  if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly) || file.size()>64*1024*1024) return false;
  setWindowTitle(FscText::tr("Preview")+" — "+QFileInfo(path).fileName());
  const auto ext = QFileInfo(path).suffix().toLower();
  const auto header = file.peek(8);
  if (header.startsWith("%PDF-")) {
    pdf = file.read(64*1024*1024);
    return render(0);
  }
  // Limit decoding to supported raster formats. Do not load a format plugin
  // based solely on an untrusted extension.
  const QByteArray format = header.startsWith("\x89PNG\r\n\x1a\n") ? "png" :
                            header.startsWith("\xff\xd8") ? "jpeg" : "";
  QImageReader reader(&file,format);
  reader.setAutoDetectImageFormat(false);
  if (format=="png" || format=="jpeg") {
    const auto size = reader.size();
    if (size.isEmpty() || qint64(size.width())*size.height()>25000000) return false;
    reader.setAutoTransform(true);
    image = reader.read();
    if (image.isNull()) return false;
    zoom = qMin(1.,760./image.width());
  } else {
    if (ext=="pdf" || ext=="png" || ext=="jpg" || ext=="jpeg" || !format.isEmpty() ||
        !file.seek(0) || file.size()>4*1024*1024) return false;
    auto raw = file.read(4*1024*1024);
    if (raw.contains('\0') || file.error()!=QFileDevice::NoError) return false;
    QStringDecoder decoder(QStringDecoder::Utf8,QStringConverter::Flag::Stateless);
    QString decoded = decoder(raw);
    if (decoder.hasError()) return false;
    text->setPlainText(decoded);
  }
  display();
  return true;
}
