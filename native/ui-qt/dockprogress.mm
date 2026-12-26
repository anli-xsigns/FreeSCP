#import <AppKit/AppKit.h>
#include "dockprogress.h"

namespace dockProgress {
void display(bool visible,int running,int percent,bool paused) {
  // Called on the GUI thread. Avoid redisplaying on every byte callback.
  static NSImageView *view;
  static int count=-1,progress=-1;
  static bool stopped=false;
  NSDockTile *dock=NSApp.dockTile;
  if (!visible) {
    if (!view) return;
    dock.badgeLabel=nil;
    dock.contentView=nil;
    view=nil;
    [dock display];
    return;
  }
  if (view && count==running && progress==percent && stopped==paused) return;
  if (!view) {
    view=[[NSImageView alloc] initWithFrame:NSMakeRect(0,0,dock.size.width,dock.size.height)];
    view.identifier=@"FreeSCP.queueProgress";
    view.imageScaling=NSImageScaleProportionallyUpOrDown;
    dock.contentView=view;
  }
  count=running;
  progress=percent;
  stopped=paused;
  dock.badgeLabel=running>0 ? [NSString stringWithFormat:@"%d",running] : nil;
  NSImage *base=NSApp.applicationIconImage;
  view.image=[NSImage imageWithSize:NSMakeSize(128,128) flipped:NO drawingHandler:^BOOL(NSRect bounds){
    [base drawInRect:bounds];
    [[NSColor colorWithWhite:0.12 alpha:0.96] setFill];
    [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(8,8,112,22) xRadius:10 yRadius:10] fill];
    [(paused ? NSColor.systemOrangeColor : NSColor.systemTealColor) setFill];
    if (percent<0) {
      for (int x=42;x<=78;x+=18)
        [[NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x,15,8,8)] fill];
    } else if (percent>0) {
      const CGFloat w=percent;
      [[NSBezierPath bezierPathWithRoundedRect:NSMakeRect(14,13,w,12)
        xRadius:MIN(6,w/2) yRadius:6] fill];
    }
    if (paused) {
      [NSColor.whiteColor setFill];
      NSRectFill(NSMakeRect(49,44,10,34));
      NSRectFill(NSMakeRect(69,44,10,34));
    }
    return YES;
  }];
  [dock display];
}
}
