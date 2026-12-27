#import <Foundation/Foundation.h>
#include <QString>
#ifdef FREESCP_SYNC_TEST
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUuid>
#include <sys/sysctl.h>
#endif

// Keep the exact URL returned by macOS, including any collision suffix.
bool moveToSystemTrash(const QString &path, QString &destination, QString &reason) {
#ifdef FREESCP_SYNC_TEST
  int guest=0;
  size_t size=sizeof guest;
  if (qgetenv("WINSCP_UITEST")!="local-trash-test" || qgetenv("SYNC_ROOT")!="/Users/admin/fsc217" ||
      sysctlbyname("kern.hv_vmm_present",&guest,&size,nullptr,0) || !guest) {
    static QTemporaryDir simulated;
    if (!simulated.isValid()) return false;
    destination=QDir(QDir(simulated.path()).canonicalPath()).filePath(QUuid::createUuid().toString());
    return QDir().rename(path,destination);
  }
#endif
  @autoreleasepool {
    NSURL *result=nil;
    NSError *error=nil;
    NSURL *source=[NSURL fileURLWithPath:path.toNSString() isDirectory:NO];
    if (![NSFileManager.defaultManager trashItemAtURL:source resultingItemURL:&result error:&error]) {
      reason=QString::fromNSString(error.localizedDescription ?: @"");
      return false;
    }
    if (result.isFileURL) destination=QString::fromNSString(result.path);
    return true;
  }
}
