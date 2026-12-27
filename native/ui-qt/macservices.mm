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

#import <ServiceManagement/ServiceManagement.h>
namespace macServices {
bool sidebarCommand(const QString &source,QString key,bool commandOnly,bool repeat) {
  return source=="at.sidebar.Sidebar" && commandOnly && !repeat && key.toLower()=="n";
}
void watchSidebar(QObject *owner,std::function<void()> request) {
  // A local monitor sees only key events already delivered to this process.
  id monitor=[NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown handler:^NSEvent *(NSEvent *event){
    auto flags=event.modifierFlags & (NSEventModifierFlagCommand|NSEventModifierFlagControl|
                                    NSEventModifierFlagOption|NSEventModifierFlagShift);
    if(flags!=NSEventModifierFlagCommand || !event.CGEvent ||
       ![event.charactersIgnoringModifiers.lowercaseString isEqualToString:@"n"]) return event;
    pid_t pid=CGEventGetIntegerValueField(event.CGEvent,kCGEventSourceUnixProcessID);
    if(pid<=0) return event;
    auto app=[NSRunningApplication runningApplicationWithProcessIdentifier:pid];
    if(!app.bundleIdentifier || !sidebarCommand(QString::fromNSString(app.bundleIdentifier),
         QString::fromNSString(event.charactersIgnoringModifiers),true,event.isARepeat)) return event;
    request();
    return nil;
  }];
  QObject::connect(owner,&QObject::destroyed,[monitor]{if(monitor) [NSEvent removeMonitor:monitor];});
}

LoginStatus loginStatus() {
  if (@available(macOS 13.0,*)) {
    NSBundle *app=NSBundle.mainBundle;
    if (![app.bundleIdentifier isEqualToString:@"org.freescp.app"]) return LoginStatus::Unavailable;
    NSString *directory=app.bundlePath.stringByDeletingLastPathComponent;
    if (![directory isEqualToString:@"/Applications"] &&
        ![directory isEqualToString:[NSHomeDirectory() stringByAppendingPathComponent:@"Applications"]])
      return LoginStatus::Unavailable;
    switch (SMAppService.mainAppService.status) {
      case SMAppServiceStatusEnabled: return LoginStatus::On;
      case SMAppServiceStatusNotRegistered:
      case SMAppServiceStatusNotFound: return LoginStatus::Off;
      case SMAppServiceStatusRequiresApproval: return LoginStatus::Approval;
      default: return LoginStatus::Unavailable;
    }
  }
  return LoginStatus::Unavailable;
}

bool setLoginEnabled(bool enable) {
  if (@available(macOS 13.0,*)) {
    auto state=loginStatus();
    if (state==LoginStatus::Unavailable) return false;
    if (enable && state!=LoginStatus::Off) return state==LoginStatus::On;
    if (!enable && state==LoginStatus::Off) return true;
    return enable?[SMAppService.mainAppService registerAndReturnError:nil]:
                  [SMAppService.mainAppService unregisterAndReturnError:nil];
  }
  return false;
}
}
