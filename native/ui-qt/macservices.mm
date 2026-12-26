#import <AppKit/AppKit.h>
#include "macservices.h"
#include <QPointer>

@interface FreeSCPServices : NSObject {
@public
  macServices::Receive upload;
}
@end

@implementation FreeSCPServices
- (void)uploadSelection:(NSPasteboard *)board userData:(NSString *)data error:(NSString **)error {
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
  upload(paths);
}
@end

void macServices::install(QObject *owner,Receive upload) {
  auto provider=[FreeSCPServices new];
  provider->upload=std::move(upload);
  NSApp.servicesProvider=provider;
  QObject::connect(owner,&QObject::destroyed,[provider]{
    if (NSApp.servicesProvider==provider) NSApp.servicesProvider=nil;
  });
}
