#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#include "historyevents.h"
#include <QDebug>
#include <QApplication>
#include <QNativeGestureEvent>

// AppKit has no public factory for a discrete swipe. Supply its event fields
// to NSApplication, not to the navigation callback.
@interface FSCTestSwipe : NSEvent
@property NSWindow *target;
@property NSPoint point;
@property CGFloat dx,dy;
@end
@implementation FSCTestSwipe
- (id)copyWithZone:(NSZone *)zone { return self; }
- (NSEventType)type { return NSEventTypeSwipe; }
- (NSWindow *)window { return _target; }
- (NSInteger)windowNumber { return _target.windowNumber; }
- (NSPoint)locationInWindow { return _point; }
- (NSEventSubtype)subtype { return (NSEventSubtype)0; }
- (NSUInteger)deviceID { return 0; }
- (NSEventPhase)phase { return NSEventPhaseNone; }
- (NSEventPhase)momentumPhase { return NSEventPhaseNone; }
- (NSTimeInterval)timestamp { return NSProcessInfo.processInfo.systemUptime; }
- (NSEventModifierFlags)modifierFlags { return 0; }
- (CGFloat)deltaZ { return 0; }
- (CGFloat)deltaX { return _dx; }
- (CGFloat)deltaY { return _dy; }
@end

// eventWithCGEvent lacks a window when the event is not posted to the
// system. Keep the native button and attach the target window explicitly.
@interface FSCTestButton : NSEvent
@property NSWindow *target;
@property NSEvent *button;
@property NSPoint point;
@end
@implementation FSCTestButton
- (NSEventType)type { return _button.type; }
- (NSWindow *)window { return _target; }
- (NSInteger)windowNumber { return _target.windowNumber; }
- (NSPoint)locationInWindow { return _point; }
- (NSInteger)buttonNumber { return _button.buttonNumber; }
- (NSInteger)clickCount { return 1; }
- (NSInteger)eventNumber { return 1; }
- (NSTimeInterval)timestamp { return NSProcessInfo.processInfo.systemUptime; }
- (NSEventModifierFlags)modifierFlags { return 0; }
- (CGEventRef)CGEvent { return _button.CGEvent; }
@end

static NSString *translated(bool german,UInt16 code,UInt32 mods) {
  NSDictionary *filter=@{(__bridge NSString *)kTISPropertyInputSourceID:
      german?@"com.apple.keylayout.German":@"com.apple.keylayout.US"};
  NSArray *sources=CFBridgingRelease(TISCreateInputSourceList((__bridge CFDictionaryRef)filter,true));
  if (!sources.count) qFatal("Missing keyboard layout");
  auto data=(CFDataRef)TISGetInputSourceProperty((__bridge TISInputSourceRef)sources.firstObject,kTISPropertyUnicodeKeyLayoutData);
  if (!data) qFatal("Missing keyboard data");
  UniChar chars[8];
  UniCharCount length=0;
  UInt32 dead=0;
  if (UCKeyTranslate((const UCKeyboardLayout*)CFDataGetBytePtr(data),code,kUCKeyActionDown,
        mods,LMGetKbdType(),kUCKeyTranslateNoDeadKeysMask,&dead,8,&length,chars)!=noErr || !length)
    qFatal("Layout translation failed");
  return [NSString stringWithCharacters:chars length:length];
}

void historyTest::send(QWidget *window,QPoint pos,QString kind,int direction) {
  auto view=(__bridge NSView *)(void *)window->winId();
  auto win=view.window;
  auto point=[view convertPoint:NSMakePoint(pos.x(),view.isFlipped?pos.y():view.bounds.size.height-pos.y()) toView:nil];
  const bool forward=direction<0;
  qInfo()<<"AppKit"<<kind<<direction;
  if (kind=="swipe" || kind=="vertical") {
    auto event=[FSCTestSwipe new];
    event.target=win;
    event.point=point;
    event.dx=kind=="swipe"?direction:0;
    event.dy=kind=="vertical"?direction:0;
    // A synthetic swipe has no hardware touch sequence for AppKit's gesture
    // recognizer. Relay unconsumed swipes as Qt events at the end of the local
    // monitor chain, rather than feeding them into the hardware recognizer.
    __block bool forwarded=false;
    id relay=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskSwipe handler:^NSEvent *(NSEvent *e) {
      if (e!=event) return e;
      forwarded=true;
      return nil;
    }];
    [NSApp sendEvent:event];
    [NSEvent removeMonitor:relay];
    // Also echo consumed gestures into Qt to catch accidental double handling.
    qInfo()<<"Qt swipe echo, AppKit consumed"<<!forwarded;
    {
      QWidget *target=window->childAt(pos);
      if (!target) target=window;
      QNativeGestureEvent gesture(Qt::SwipeNativeGesture,QPointingDevice::primaryPointingDevice(),3,
          target->mapFrom(window,pos),pos,window->mapToGlobal(pos),event.deltaX,
          QPointF(event.deltaX,event.deltaY));
      QApplication::sendEvent(target,&gesture);
    }
  } else if (kind=="mouse" || kind=="scroll") {
    const auto global=[win convertPointToScreen:point];
    const auto where=CGPointMake(global.x,NSMaxY(NSScreen.screens.firstObject.frame)-global.y);
    for (auto type:{kCGEventOtherMouseDown,kCGEventOtherMouseUp}) {
      auto cg=kind=="mouse" ? CGEventCreateMouseEvent(nullptr,type,where,CGMouseButton(forward?4:3)) :
                              CGEventCreateScrollWheelEvent(nullptr,kCGScrollEventUnitPixel,2,0,direction);
      CGEventSetLocation(cg,where);
      CGEventSetIntegerValueField(cg,kCGMouseEventWindowUnderMousePointer,win.windowNumber);
      CGEventSetIntegerValueField(cg,kCGMouseEventWindowUnderMousePointerThatCanHandleThisEvent,win.windowNumber);
      auto event=[NSEvent eventWithCGEvent:cg];
      CFRelease(cg);
      if (kind=="mouse") {
        auto button=[FSCTestButton new];
        button.target=win;
        button.button=event;
        button.point=point;
        if (button.buttonNumber!=(forward?4:3)) qFatal("Incorrect button");
        [NSApp sendEvent:button];
      } else [NSApp sendEvent:event];
      if (kind=="scroll") break;
    }
  } else {
    bool german=kind=="DE",arrow=kind=="arrow";
    UInt16 code=arrow?(forward?124:123):german?(forward?22:23):(forward?30:33);
    NSEventModifierFlags flags=arrow?NSEventModifierFlagOption:NSEventModifierFlagCommand;
    if (german) flags|=NSEventModifierFlagOption;
    unichar ch=forward?NSRightArrowFunctionKey:NSLeftArrowFunctionKey;
    NSString *plain=arrow?[NSString stringWithCharacters:&ch length:1]:translated(german,code,0);
    NSString *text=german?translated(true,code,optionKey>>8):plain;
    if (!arrow && ![text isEqual:(forward?@"]":@"[")]) qFatal("Unexpected layout");
    for (auto type:{NSEventTypeKeyDown,NSEventTypeKeyUp})
      [NSApp sendEvent:[NSEvent keyEventWithType:type location:point modifierFlags:flags
          timestamp:NSProcessInfo.processInfo.systemUptime windowNumber:win.windowNumber context:nil
          characters:text charactersIgnoringModifiers:plain isARepeat:NO keyCode:code]];
  }
}
