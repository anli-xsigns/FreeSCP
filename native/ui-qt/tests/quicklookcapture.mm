#import <ScreenCaptureKit/ScreenCaptureKit.h>
#import <AppKit/AppKit.h>
#include "../quicklook.h"

// Capture only the test application's own panel in the disposable guest.
// Report the dominant color of the center, never record desktop images.
void captureQuickLook(int window, std::function<void(int)> result) {
  auto finish = ^(int value){ dispatch_async(dispatch_get_main_queue(),^{ result(value); }); };
  if (@available(macOS 14.0,*)) {
    [SCShareableContent getShareableContentExcludingDesktopWindows:YES onScreenWindowsOnly:YES
        completionHandler:^(SCShareableContent *content, NSError *error) {
      for (SCWindow *item in content.windows) {
        if (item.windowID!=window || item.owningApplication.processID!=NSProcessInfo.processInfo.processIdentifier) continue;
        SCContentFilter *filter = [[SCContentFilter alloc] initWithDesktopIndependentWindow:item];
        SCStreamConfiguration *options = [SCStreamConfiguration new];
        options.width=360;
        options.height=280;
        options.showsCursor=NO;
        [SCScreenshotManager captureImageWithFilter:filter configuration:options
            completionHandler:^(CGImageRef image, NSError *failure) {
          if (!image) { finish(-2); return; }
          NSBitmapImageRep *pixels = [[NSBitmapImageRep alloc] initWithCGImage:image];
          int red=0,blue=0,green=0;
          for (int y=105;y<175;y+=4) for (int x=145;x<215;x+=4) {
            NSColor *c = [[pixels colorAtX:x y:y] colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
            if (c.redComponent>0.7 && c.greenComponent<0.3 && c.blueComponent<0.3) ++red;
            if (c.blueComponent>0.7 && c.redComponent<0.3 && c.greenComponent<0.3) ++blue;
            if (c.greenComponent>0.7 && c.blueComponent<0.3 && c.redComponent<0.3) ++green;
          }
          finish(red>230 ? 1 : blue>230 ? 2 : green>230 ? 3 : 0);
        }];
        return;
      }
      finish(-1);
    }];
  } else finish(-3);
}

// The guest launches the signed bundle from a non-interactive child process.
void activateQuickLookFixture() {
  [NSApp activateIgnoringOtherApps:YES];
}
