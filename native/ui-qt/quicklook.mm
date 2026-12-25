#import <Quartz/Quartz.h>
#include "quicklook.h"

// A nonactivating panel leaves navigation and text input with the Qt responder.
@interface FSCQuickPanel : NSPanel <NSWindowDelegate>
@property(nonatomic,copy) void (^closed)(void);
@end
@implementation FSCQuickPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (void)windowWillClose:(NSNotification *)notification {
  auto callback = self.closed;
  self.closed = nil;
  if (callback) callback();
}
@end

bool QuickLook::show(const QString &path, std::function<void()> closed) {
  close();
  if (![QLPreviewView class]) return false;
  NSRect rect = NSMakeRect(0,0,720,560);
  FSCQuickPanel *panel = [[FSCQuickPanel alloc] initWithContentRect:rect
      styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable | NSWindowStyleMaskResizable |
                NSWindowStyleMaskNonactivatingPanel backing:NSBackingStoreBuffered defer:NO];
  QLPreviewView *view = [[QLPreviewView alloc] initWithFrame:rect style:QLPreviewViewStyleNormal];
  if (!panel || !view) return false;
  panel.releasedWhenClosed = NO;
  panel.floatingPanel = YES;
  panel.delegate = panel;
  panel.contentView = view;
  NSURL *file = [NSURL fileURLWithPath:path.toNSString()];
  panel.title = file.lastPathComponent;
  view.shouldCloseWithWindow = YES;
  view.autostarts = NO;
  view.previewItem = file;
  panel.closed = ^{ closed(); };
  state = (__bridge_retained void *)panel;
  [panel center];
  [panel orderFront:nil];
  return true;
}
void QuickLook::close() {
  if (!state) return;
  FSCQuickPanel *panel = (__bridge_transfer FSCQuickPanel *)state;
  state = nullptr;
  const bool closing = panel.closed == nil;
  panel.closed = nil;
  panel.delegate = nil;
  if (!closing) [panel close];
}
int QuickLook::windowNumber() const {
  return int([(__bridge FSCQuickPanel *)state windowNumber]);
}
