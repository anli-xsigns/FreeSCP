#import <LocalAuthentication/LocalAuthentication.h>
#include <QEventLoop>
#include <QTimer>
#include <atomic>
#include <memory>
#include "keychain.h"

namespace keychain {
bool authenticate(QString *error)
{
  @autoreleasepool {
    LAContext *context = [[LAContext alloc] init];
    context.localizedFallbackTitle = @"";
    NSError *why = nil;
    const auto policy = LAPolicyDeviceOwnerAuthenticationWithBiometrics;
    if (![context canEvaluatePolicy:policy error:&why]) {
      if (error) *error = QString::fromNSString(why.localizedDescription);
      return false;
    }
    // LocalAuthentication replies on a private queue. Keep Cocoa responsive
    // without allowing a second login or a settings change during the prompt.
    auto result = std::make_shared<std::atomic<int>>(0);
    [context evaluatePolicy:policy
            localizedReason:@"Unlock FreeSCP saved passwords for this session"
                      reply:^(BOOL success, NSError *) {
      result->store(success ? 1 : -1);
    }];
    QEventLoop loop;
    QTimer poll;
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
      if (result->load()) loop.quit();
    });
    poll.start(30);
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    [context invalidate];
    if (result->load() == 1) return true;
    if (error) *error = "Touch ID was cancelled or failed. Saved passwords remain locked.";
    return false;
  }
}
}

#include "screenlock.h"
#include <QPointer>
void watchScreenLock(QObject *owner,std::function<void()> notify)
{
  auto center=[NSDistributedNotificationCenter defaultCenter];
  QPointer<QObject> guard(owner);
  id token=[center addObserverForName:@"com.apple.screenIsLocked" object:nil
    queue:[NSOperationQueue mainQueue] usingBlock:^(NSNotification *) {
      if (guard) notify();
    }];
  QObject::connect(owner,&QObject::destroyed,[center,token]{ [center removeObserver:token]; });
}
