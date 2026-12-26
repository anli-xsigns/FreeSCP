#import <AppKit/AppKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>

// Each provider grants temporary access only while its callback runs.
@interface FreeSCPShareController : NSViewController
@end
@implementation FreeSCPShareController {
  NSArray<NSItemProvider *> *_providers;
  NSUInteger _index;
  NSURL *_stage;
  bool _finished,_ready;
  NSInteger _failure;
}
- (void)loadView {
  self.view=[[NSView alloc] initWithFrame:NSMakeRect(0,0,340,110)];
  NSTextField *label=[NSTextField labelWithString:@"FreeSCP"];
  label.frame=NSMakeRect(20,65,300,24);
  [self.view addSubview:label];
  NSButton *cancel=[NSButton buttonWithTitle:[NSLocale.preferredLanguages.firstObject hasPrefix:@"de"] ? @"Abbrechen" : @"Cancel" target:self action:@selector(cancel:)];
  cancel.frame=NSMakeRect(200,16,120,30);
  [self.view addSubview:cancel];
}
- (void)finish:(BOOL)ok {
  if (_finished) return;
  _finished=true;
  if (!ok && _stage) [NSFileManager.defaultManager removeItemAtURL:_stage error:nil];
  if (ok) [self.extensionContext completeRequestReturningItems:@[] completionHandler:nil];
  else [self.extensionContext cancelRequestWithError:[NSError errorWithDomain:NSCocoaErrorDomain
    code:_failure ?: NSUserCancelledError userInfo:nil]];
}
- (void)cancel:(id)sender { [self finish:NO]; }
- (void)deliver {
  NSURL *app=NSBundle.mainBundle.bundleURL;
  for (int i=0;i<3;i++) app=app.URLByDeletingLastPathComponent;
  if (![app.pathExtension isEqual:@"app"]) { _failure=NSFileNoSuchFileError; [self finish:NO]; return; }
  NSURL *package=_stage;
  NSURL *owner=[NSWorkspace.sharedWorkspace URLForApplicationToOpenURL:package];
  if (![owner.URLByResolvingSymlinksInPath.path isEqualToString:app.URLByResolvingSymlinksInPath.path]) {
    _failure=NSFileReadNoPermissionError;
    [self finish:NO];
    return;
  }
  _ready=YES;
  [self finish:YES];
}
- (void)viewDidDisappear {
  [super viewDidDisappear];
  // Opening the container too early can terminate the extension before
  // ShareKit acknowledges completion. The sender may quit immediately.
  if (!_ready) { [self finish:NO]; return; }
  _ready=NO;
  NSURL *package=_stage;
  if (![NSWorkspace.sharedWorkspace openURL:package])
    [NSFileManager.defaultManager removeItemAtURL:package error:nil];
}
- (void)nextFile {
  if (_finished) return;
  if (_index==_providers.count) { [self deliver]; return; }
  NSItemProvider *provider=_providers[_index];
  NSURL *stage=_stage;
  [provider loadItemForTypeIdentifier:UTTypeFileURL.identifier options:nil
    completionHandler:^(id<NSSecureCoding> value,NSError *error) {
      NSURL *url=nil;
      if ([(id)value isKindOfClass:NSURL.class]) url=(NSURL*)value;
      else if ([(id)value isKindOfClass:NSData.class])
        url=[NSURL URLWithDataRepresentation:(NSData*)value relativeToURL:nil];
      NSNumber *regular=nil,*link=nil;
      if (url.fileURL && !error) {
        [url getResourceValue:&regular forKey:NSURLIsRegularFileKey error:nil];
        [url getResourceValue:&link forKey:NSURLIsSymbolicLinkKey error:nil];
      }
      BOOL copied=regular.boolValue && link && !link.boolValue &&
        [NSFileManager.defaultManager copyItemAtURL:url
          toURL:[stage URLByAppendingPathComponent:url.lastPathComponent] error:nil];
      dispatch_async(dispatch_get_main_queue(),^{
        if (!copied) { self->_failure=NSFileReadUnknownError; [self finish:NO]; return; }
        ++self->_index;
        [self nextFile];
      });
    }];
}
- (void)viewDidAppear {
  [super viewDidAppear];
  if (_providers) return;
  NSMutableArray *all=[NSMutableArray array];
  for (NSExtensionItem *item in self.extensionContext.inputItems)
    for (NSItemProvider *file in item.attachments) {
      if (![file hasItemConformingToTypeIdentifier:UTTypeFileURL.identifier]) { _failure=NSFileReadUnsupportedSchemeError; [self finish:NO]; return; }
      [all addObject:file];
    }
  if (!all.count || all.count>32) { _failure=NSFileReadCorruptFileError; [self finish:NO]; return; }
  _providers=all;
  NSString *ticket=NSUUID.UUID.UUIDString;
  _stage=[[NSURL fileURLWithPath:NSTemporaryDirectory() isDirectory:YES]
    URLByAppendingPathComponent:[ticket stringByAppendingPathExtension:@"freescpshare"] isDirectory:YES];
  if (![NSFileManager.defaultManager createDirectoryAtURL:_stage withIntermediateDirectories:NO
    attributes:@{NSFilePosixPermissions:@0700} error:nil]) { _stage=nil; _failure=NSFileWriteNoPermissionError; [self finish:NO]; return; }
  [self nextFile];
}
@end
