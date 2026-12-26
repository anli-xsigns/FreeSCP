#import <AppKit/AppKit.h>
#include "macservices.h"

@interface FreeSCPServices : NSObject {
@public
  macServices::Receive receive;
}
@end

@implementation FreeSCPServices
- (void)uploadSelection:(NSPasteboard *)board userData:(NSString *)data error:(NSString **)error {
  [self accept:board action:macServices::Action::Upload error:error];
}
- (void)openFolder:(NSPasteboard *)board userData:(NSString *)data error:(NSString **)error {
  [self accept:board action:macServices::Action::OpenFolder error:error];
}
- (void)accept:(NSPasteboard *)board action:(macServices::Action)action error:(NSString **)error {
  QStringList paths;
  NSArray *files=[board readObjectsForClasses:@[[NSURL class]]
    options:@{NSPasteboardURLReadingFileURLsOnlyKey:@YES}];
  for (NSURL *file in files) {
    if (!file.fileURL || (file.host.length && ![file.host isEqualToString:@"localhost"])) continue;
    if (file.path.isAbsolutePath) paths.append(QString::fromNSString(file.path));
  }
  if (paths.isEmpty()) {
    id names=[board propertyListForType:@"NSFilenamesPboardType"];
    if ([names isKindOfClass:[NSArray class]])
      for (id path in names)
        if ([path isKindOfClass:[NSString class]] && [path isAbsolutePath])
          paths.append(QString::fromNSString(path));
  }
  paths.removeDuplicates();
  if (paths.isEmpty()) {
    if (error) *error=@"FreeSCP: No local files.";
    return;
  }
  receive(action,paths);
}
@end

void macServices::install(QObject *owner,Receive receive) {
  auto provider=[FreeSCPServices new];
  provider->receive=std::move(receive);
  NSApp.servicesProvider=provider;
  QObject::connect(owner,&QObject::destroyed,[provider]{
    if (NSApp.servicesProvider==provider) NSApp.servicesProvider=nil;
  });
}
