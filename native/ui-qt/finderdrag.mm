#import <AppKit/AppKit.h>
#import <objc/runtime.h>
#include <QDir>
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
  return context==NSDraggingContextWithinApplication ?
    NSDragOperationCopy | NSDragOperationMove : NSDragOperationCopy;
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
                  Receive receive, std::function<void()> ended, const QString &localDir)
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
    id<NSPasteboardWriting> writer;
    if (localDir.isEmpty()) {
      FSCProvider *provider = [[FSCProvider alloc] initWithFileType:folder ? @"public.folder" : @"public.data"
                                                          delegate:source];
      provider.owner = source;
      provider.userInfo = name.toNSString();
      writer = provider;
    } else {
      writer = [NSURL fileURLWithPath:QDir(localDir).filePath(name).toNSString() isDirectory:folder];
    }
    NSDraggingItem *item = [[NSDraggingItem alloc] initWithPasteboardWriter:writer];
    NSImage *icon = [NSImage imageNamed:folder ? NSImageNameFolder : NSImageNameMultipleDocuments];
    [item setDraggingFrame:NSMakeRect(point.x-16,point.y-16,32,32) contents:icon];
    [items addObject:item];
    point.x += 4;
  }
  NSDraggingSession *session=[native beginDraggingSessionWithItems:items event:event source:source];
  // URL writers, unlike file promises, do not retain our completion delegate.
  static char owner;
  if (session) objc_setAssociatedObject(session,&owner,source,OBJC_ASSOCIATION_RETAIN_NONATOMIC);
  return session != nil;
}
