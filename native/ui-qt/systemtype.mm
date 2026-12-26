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
