#import <UserNotifications/UserNotifications.h>
#include "transfernotifications.h"

@interface FSCTransferDelegate : NSObject <UNUserNotificationCenterDelegate>
@property(copy) void (^openQueue)(void);
@end

@implementation FSCTransferDelegate
- (void)userNotificationCenter:(UNUserNotificationCenter *)center
    didReceiveNotificationResponse:(UNNotificationResponse *)response
    withCompletionHandler:(void (^)(void))completion {
  if ([response.actionIdentifier isEqualToString:UNNotificationDefaultActionIdentifier] &&
      [response.notification.request.identifier hasPrefix:@"freescp.queue."])
    dispatch_async(dispatch_get_main_queue(), self.openQueue);
  completion();
}
@end

namespace notices {
static UNUserNotificationCenter * center() {
  // CLI regression executables have no bundle. The native API requires one.
  if (![NSBundle.mainBundle.bundleIdentifier isEqualToString:@"org.freescp.app"]) return nil;
  return UNUserNotificationCenter.currentNotificationCenter;
}

void install(std::function<void()> open) {
  static FSCTransferDelegate * delegate; // macOS keeps a weak reference
  if (!center()) return;
  delegate = [FSCTransferDelegate new];
  delegate.openQueue = ^{ open(); };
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

bool checkRequest() {
  auto * request = makeRequest({2, 1});
  return center().delegate && [request.identifier hasPrefix:@"freescp.queue."] &&
         request.content.userInfo.count == 0 && request.content.attachments.count == 0 &&
         [request.content.body isEqualToString:Summary{2, 1}.body().toNSString()];
}
}
