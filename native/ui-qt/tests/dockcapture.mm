#import <AppKit/AppKit.h>
#include <QImage>
#include <QString>

// Render just the image handed to the real NSDockTile in the isolated VM.
QImage dockImage(QString &badge) {
  auto dock=NSApp.dockTile;
  badge=QString::fromNSString(dock.badgeLabel ?: @"");
  NSImageView *view=(NSImageView *)dock.contentView;
  if (![view.identifier isEqualToString:@"FreeSCP.queueProgress"]) return {};
  NSBitmapImageRep *bitmap=[[NSBitmapImageRep alloc] initWithBitmapDataPlanes:nil pixelsWide:128
    pixelsHigh:128 bitsPerSample:8 samplesPerPixel:4 hasAlpha:YES isPlanar:NO
    colorSpaceName:NSDeviceRGBColorSpace bytesPerRow:0 bitsPerPixel:0];
  [NSGraphicsContext saveGraphicsState];
  NSGraphicsContext.currentContext=[NSGraphicsContext graphicsContextWithBitmapImageRep:bitmap];
  [view.image drawInRect:NSMakeRect(0,0,128,128)];
  [NSGraphicsContext restoreGraphicsState];
  NSData *png=[bitmap representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
  return QImage::fromData((const uchar *)png.bytes,png.length,"PNG");
}

bool installFixtureIcon(const QString &path) {
  NSImage *custom=[NSImage imageWithSize:NSMakeSize(80,80) flipped:NO drawingHandler:^BOOL(NSRect rect) {
    [NSColor.redColor setFill];
    NSRectFill(rect);
    return YES;
  }];
  return [[NSWorkspace sharedWorkspace] setIcon:custom forFile:path.toNSString() options:0];
}

QString nativeWindowTitle(quintptr view) {
  NSView *content = (__bridge NSView *)(reinterpret_cast<void *>(view));
  return QString::fromNSString(content.window.title ?: @"");
}
