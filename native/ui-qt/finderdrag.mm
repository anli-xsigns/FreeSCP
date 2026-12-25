#import <AppKit/AppKit.h>
#include "finderdrag.h"
#include <QWidget>

// The pasteboard retains each provider. Its delegate and session source must
// also survive until the receiver requests the write, even after mouse-up.
@interface FSCSource : NSObject <NSDraggingSource, NSFilePromiseProviderDelegate> {
@public
  finder::Receive receive;
  std::function<void()> ended;
}
@end

@interface FSCProvider : NSFilePromiseProvider
@property(nonatomic, strong) FSCSource *owner;
@end

@implementation FSCProvider
@end

@implementation FSCSource
- (NSDragOperation)draggingSession:(NSDraggingSession *)session
    sourceOperationMaskForDraggingContext:(NSDraggingContext)context {
  return NSDragOperationCopy;
}
- (void)draggingSession:(NSDraggingSession *)session endedAtPoint:(NSPoint)point
    operation:(NSDragOperation)operation {
  if (ended) ended();
  ended = {};
}
- (NSString *)filePromiseProvider:(NSFilePromiseProvider *)provider fileNameForType:(NSString *)type {
  return provider.userInfo;
}
- (NSOperationQueue *)operationQueueForFilePromiseProvider:(NSFilePromiseProvider *)provider {
  return NSOperationQueue.mainQueue;
}
- (void)filePromiseProvider:(NSFilePromiseProvider *)provider writePromiseToURL:(NSURL *)url
          completionHandler:(void (^)(NSError *))completion {
  receive(QString::fromNSString(provider.userInfo), QString::fromNSString(url.path), [completion](bool ok) {
    completion(ok ? nil : [NSError errorWithDomain:NSCocoaErrorDomain code:NSFileWriteUnknownError userInfo:nil]);
  });
}
@end

bool finder::drag(QWidget * view, const QStringList & names, const QSet<QString> & folders,
                  Receive receive, std::function<void()> ended)
{
  NSView *native = (__bridge NSView *)(void *)view->window()->winId();
  NSEvent *event = NSApp.currentEvent;
  if (!event || event.window != native.window || event.type != NSEventTypeLeftMouseDragged) return false;
  FSCSource *source = [FSCSource new];
  source->receive = std::move(receive);
  source->ended = std::move(ended);
  NSMutableArray *items = [NSMutableArray array];
  NSPoint point = [native convertPoint:event.locationInWindow fromView:nil];
  for (const auto & name : names) {
    const bool folder = folders.contains(name);
    FSCProvider *provider = [[FSCProvider alloc] initWithFileType:folder ? @"public.folder" : @"public.data"
                                                        delegate:source];
    provider.owner = source;
    provider.userInfo = name.toNSString();
    NSDraggingItem *item = [[NSDraggingItem alloc] initWithPasteboardWriter:provider];
    NSImage *icon = [NSImage imageNamed:folder ? NSImageNameFolder : NSImageNameMultipleDocuments];
    [item setDraggingFrame:NSMakeRect(point.x-16,point.y-16,32,32) contents:icon];
    [items addObject:item];
    point.x += 4;
  }
  return [native beginDraggingSessionWithItems:items event:event source:source] != nil;
}
