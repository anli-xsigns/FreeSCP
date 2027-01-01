#import <UserNotifications/UserNotifications.h>
#include "transfernotifications.h"

@interface FSCTransferDelegate : NSObject <UNUserNotificationCenterDelegate>
@property(copy) void (^openQueue)(void);
@property(copy) void (^openSync)(NSString *);
@end

@implementation FSCTransferDelegate
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
    didReceiveNotificationResponse:(UNNotificationResponse *)response
    withCompletionHandler:(void (^)(void))completion {
  if ([response.actionIdentifier isEqualToString:UNNotificationDefaultActionIdentifier] &&
      [response.notification.request.identifier hasPrefix:@"freescp.queue."])
    dispatch_async(dispatch_get_main_queue(), self.openQueue);
  NSString *key=response.notification.request.identifier;
  if ([response.actionIdentifier isEqualToString:UNNotificationDefaultActionIdentifier] &&
      [key hasPrefix:@"freescp.sync."])
    dispatch_async(dispatch_get_main_queue(), ^{ self.openSync([key substringFromIndex:[@"freescp.sync." length]]); });
  completion();
}
@end

namespace notices {
static UNUserNotificationCenter * center() {
  // CLI regression executables have no bundle. The native API requires one.
  if (![NSBundle.mainBundle.bundleIdentifier isEqualToString:@"org.freescp.app"]) return nil;
  return UNUserNotificationCenter.currentNotificationCenter;
}

void install(std::function<void()> open,std::function<void(QString)> sync) {
  static FSCTransferDelegate * delegate; // macOS keeps a weak reference
  if (!center()) return;
  delegate = [FSCTransferDelegate new];
  delegate.openQueue = ^{ open(); };
  delegate.openSync = ^(NSString *key){ sync(QString::fromNSString(key)); };
  center().delegate = delegate;
}

void permission(bool request, std::function<void(Permission)> reply) {
  auto * service = center();
  if (!service) { reply(Permission::Unavailable); return; }
  if (request) {
    [service requestAuthorizationWithOptions:UNAuthorizationOptionAlert
                          completionHandler:^(BOOL, NSError * error) {
      QMetaObject::invokeMethod(qApp, [error, reply] {
        if (error) reply(Permission::Unavailable);
        else permission(false, reply);
      }, Qt::QueuedConnection);
    }];
    return;
  }
  [service getNotificationSettingsWithCompletionHandler:^(UNNotificationSettings * settings) {
    Permission state = Permission::Unavailable;
    if (settings.authorizationStatus == UNAuthorizationStatusNotDetermined) state = Permission::Undecided;
    else if (settings.authorizationStatus == UNAuthorizationStatusDenied) state = Permission::Denied;
    else if (settings.authorizationStatus == UNAuthorizationStatusAuthorized)
      state = settings.alertSetting == UNNotificationSettingEnabled ? Permission::Allowed : Permission::Quiet;
    QMetaObject::invokeMethod(qApp, [reply, state] { reply(state); }, Qt::QueuedConnection);
  }];
}

static UNNotificationRequest * makeRequest(const Summary & result) {
  auto * content = [UNMutableNotificationContent new];
  content.title = result.title().toNSString();
  content.body = result.body().toNSString();
  auto * key = [@"freescp.queue." stringByAppendingString:NSUUID.UUID.UUIDString];
  return [UNNotificationRequest requestWithIdentifier:key content:content trigger:nil];
}

void post(const Summary & result) {
  [center() addNotificationRequest:makeRequest(result) withCompletionHandler:^(NSError * error) {
    if (error) NSLog(@"FreeSCP notification failed (%ld)", (long)error.code);
  }];
}

static UNNotificationRequest * syncRequest(QString id,QString title,QString body) {
  auto *content=[UNMutableNotificationContent new];
  content.title=title.toNSString();
  content.body=body.toNSString();
  NSString *key=[@"freescp.sync." stringByAppendingString:id.toNSString()];
  return [UNNotificationRequest requestWithIdentifier:key content:content trigger:nil];
}

void postServer(QString title,QString body,std::function<void(bool)> done) {
  if (!center()) { done(false);return; }
  auto *content=[UNMutableNotificationContent new];
  content.title=title.toNSString();
  content.body=body.toNSString();
  auto *request=[UNNotificationRequest requestWithIdentifier:NSUUID.UUID.UUIDString content:content trigger:nil];
  [center() addNotificationRequest:request withCompletionHandler:^(NSError *error) {
    dispatch_async(dispatch_get_main_queue(), ^{done(error==nil);});
  }];
}

void postSync(QString id,QString title,QString body) {
  auto *request=syncRequest(id,title,body);
  [center() addNotificationRequest:request withCompletionHandler:nil];
}

bool checkSyncRequest(QString id,QString title,QString body) {
  auto *request=syncRequest(id,title,body);
  return [request.identifier isEqualToString:[@"freescp.sync." stringByAppendingString:id.toNSString()]] &&
         [request.content.title isEqualToString:title.toNSString()] && [request.content.body isEqualToString:body.toNSString()] &&
         !request.content.userInfo.count && !request.content.attachments.count;
}

bool checkRequest() {
  auto * request = makeRequest({2, 1});
  return center().delegate && [request.identifier hasPrefix:@"freescp.queue."] &&
         request.content.userInfo.count == 0 && request.content.attachments.count == 0 &&
         [request.content.body isEqualToString:Summary{2, 1}.body().toNSString()];
}
}
