#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include "systemtype.h"
#include <QPixmap>

systemType::Info systemType::apple(const QString &suffix) {
  @autoreleasepool {
    Info result;
    if (@available(macOS 11.0,*)) {
      UTType *type=[UTType typeWithFilenameExtension:suffix.toNSString()];
      if (!type || type.dynamic) return result;
      if (type.localizedDescription) result.label=QString::fromNSString(type.localizedDescription);
      NSImage *image=[[NSWorkspace sharedWorkspace] iconForContentType:type];
      if (!image) return result;
      for (int size:{16,32,64}) {
        NSBitmapImageRep *rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:size
          pixelsHigh:size bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
          colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
        if (!rep) continue;
        [NSGraphicsContext saveGraphicsState];
        [NSGraphicsContext setCurrentContext:[NSGraphicsContext graphicsContextWithBitmapImageRep:rep]];
        [image drawInRect:NSMakeRect(0,0,size,size)];
        [NSGraphicsContext restoreGraphicsState];
        NSData *data=[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
        QPixmap pixmap;
        if (data && pixmap.loadFromData(static_cast<const uchar *>(data.bytes),uint(data.length),"PNG"))
          result.icon.addPixmap(pixmap);
      }
    }
    return result;
  }
}

#include "localartwork.h"
#include <QFileInfo>
#include <unistd.h>
#include <QImageReader>
#include <sys/mount.h>
#include <sys/stat.h>
#include <fcntl.h>

QImage localArtwork::image(const QString &path,bool thumbnail) {
  @autoreleasepool {
    const auto name=QFile::encodeName(path);
    struct stat before{},after{};
    struct statfs volume{};
    if (lstat(name.constData(),&before) || !S_ISREG(before.st_mode) ||
        statfs(name.constData(),&volume) || !(volume.f_flags&MNT_LOCAL)) return {};
#ifdef SF_DATALESS
    if (before.st_flags&SF_DATALESS) return {};
#endif
    QImage result;
    auto format=QFileInfo(path).suffix().toLower().toLatin1();
    if (format=="jpg") format="jpeg";
    if (thumbnail && (format=="png" || format=="jpeg") && before.st_size<=32*1024*1024) {
      QFile file;
      const int fd=open(name.constData(),O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_CLOEXEC);
      if (fd>=0 && file.open(fd,QIODevice::ReadOnly,QFileDevice::AutoCloseHandle)) {
        QImageReader reader(&file,format);
        reader.setAutoDetectImageFormat(false);
        const auto size=reader.size();
        if (!size.isEmpty() && qint64(size.width())*size.height()<=25000000) {
          reader.setScaledSize(size.scaled(80,80,Qt::KeepAspectRatio).expandedTo({1,1}));
          reader.setAutoTransform(true);
          result=reader.read();
        }
      } else if (fd>=0) close(fd);
    }
    if (result.isNull()) {
      NSImage *icon=[[NSWorkspace sharedWorkspace] iconForFile:path.toNSString()];
      if (!icon) return {};
      auto rep=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:80 pixelsHigh:80
        bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO colorSpaceName:NSDeviceRGBColorSpace
        bytesPerRow:0 bitsPerPixel:0];
      if (!rep) return {};
      [NSGraphicsContext saveGraphicsState];
      NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:rep];
      [icon drawInRect:NSMakeRect(0,0,80,80)];
      [NSGraphicsContext restoreGraphicsState];
      NSData *data=[rep representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
      result=QImage::fromData((const uchar*)data.bytes,data.length,"PNG");
    }
    if (lstat(name.constData(),&after) || before.st_ino!=after.st_ino || before.st_dev!=after.st_dev ||
        before.st_ctimespec.tv_sec!=after.st_ctimespec.tv_sec ||
        before.st_ctimespec.tv_nsec!=after.st_ctimespec.tv_nsec) return {};
    return result;
  }
}
