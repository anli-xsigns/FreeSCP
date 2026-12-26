//---------------------------------------------------------------------------
// keychain.cpp — see keychain.h.
//
// macOS: generic password items (class kSecClassGenericPassword) in the file-based login keychain.
// Each item's access list names the application that created it, so FreeSCP reads it without a
// question; another program gets the system's "wants to use your confidential information" prompt.
// (A signed release keeps that identity across updates; a binary that is rebuilt and not signed
// with the same identity is asked once per item - "Always Allow".)
//---------------------------------------------------------------------------
#ifdef __linux__
#include <libsecret/secret.h>
#endif
#include "keychain.h"
#include "translations.h"

#include <QtGlobal>
#include <QSettings>
#include "uicommon.h"

#ifdef Q_OS_MACOS
#include <Security/Security.h>
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace {

enum class Backend { None, Default, File, SecretService };
#ifdef Q_OS_LINUX
const SecretSchema schema={"org.freescp.Password",SECRET_SCHEMA_NONE,{
  {"service",SECRET_SCHEMA_ATTRIBUTE_STRING},
  {"account",SECRET_SCHEMA_ATTRIBUTE_STRING},
  {nullptr,SECRET_SCHEMA_ATTRIBUTE_STRING}
}};

void serviceFailure(GError *problem,QString *error)
{
  if (error) *error=FscText::tr("The Secret Service is unavailable or locked. Unlock it and retry.");
  g_clear_error(&problem); // never include backend-provided text in logs
}
#endif
Backend backend(QString * file)
{
#ifdef Q_OS_MACOS
  const QString env = qEnvironmentVariable("FREESCP_KEYCHAIN");
  if (env == "off") return Backend::None;
  if (env == "default") return Backend::Default;     // the login keychain also in a scripted run (manual checks)
  if (!env.isEmpty()) { if (file) *file = env; return Backend::File; }
  return uiScripted() ? Backend::None : Backend::Default;
#elif defined(Q_OS_LINUX)
  Q_UNUSED(file);
  const QString env=qEnvironmentVariable("FREESCP_KEYCHAIN");
  if (env=="off" || (env!="default" && uiScripted())) return Backend::None;
  // Policy remains active when the bus is down. A failed write must not
  // redirect credentials to the profile.
  return Backend::SecretService;
#else
  Q_UNUSED(file);
  return Backend::None;
#endif
}

#ifdef Q_OS_MACOS
QString statusText(OSStatus status)
{
  // what the user did, not the Security framework's "The user name or passphrase you entered is not
  // correct" for an access that was denied
  if (status == errSecAuthFailed || status == errSecInteractionNotAllowed || status == errSecUserCanceled)
    return QString("access to the keychain item was not allowed (%1)").arg(status);
  QString text;
  if (CFStringRef msg = SecCopyErrorMessageString(status, nullptr))
  {
    char buf[512];
    if (CFStringGetCString(msg, buf, sizeof(buf), kCFStringEncodingUTF8)) text = QString::fromUtf8(buf);
    CFRelease(msg);
  }
  return text.isEmpty() ? QString("error %1").arg(status) : QString("%1 (%2)").arg(text).arg(status);
}

CFStringRef cfString(const QString & s)
{
  const QByteArray u = s.toUtf8();
  return CFStringCreateWithBytes(kCFAllocatorDefault, reinterpret_cast<const UInt8 *>(u.constData()), u.size(), kCFStringEncodingUTF8, false);
}

// The test keychain named by FREESCP_KEYCHAIN (the SecKeychain API is deprecated, but it is the
// only way to address a keychain file; the login keychain needs none of it).
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
SecKeychainRef openFile(const QString & path, QString * error)
{
  SecKeychainRef ref = nullptr;
  const OSStatus st = SecKeychainOpen(path.toUtf8().constData(), &ref);
  if (st != errSecSuccess) { if (error) *error = statusText(st); return nullptr; }
  return ref;
}
#pragma clang diagnostic pop

// Scripted runs never show the system's "unlock the keychain" / "allow access" dialogs: a locked
// keychain then answers errSecInteractionNotAllowed (the tests check that path this way).
void noUiWhenScripted()
{
  static bool done = false;
  if (done) return;
  done = true;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
  if (uiScripted()) SecKeychainSetUserInteractionAllowed(false);
#pragma clang diagnostic pop
}

// A query for `item`, with the test keychain added where needed. Caller releases.
CFMutableDictionaryRef query(const keychain::Item & item, bool forAdd, QString * error, bool * failed)
{
  *failed = false;
  noUiWhenScripted();
  CFMutableDictionaryRef q = CFDictionaryCreateMutable(kCFAllocatorDefault, 0, &kCFTypeDictionaryKeyCallBacks, &kCFTypeDictionaryValueCallBacks);
  CFDictionarySetValue(q, kSecClass, kSecClassGenericPassword);
  CFStringRef service = cfString(item.service), acct = cfString(item.account);
  CFDictionarySetValue(q, kSecAttrService, service);
  CFDictionarySetValue(q, kSecAttrAccount, acct);
  CFRelease(service); CFRelease(acct);
  QString file;
  const Backend currentBackend = backend(&file);
  if (currentBackend == Backend::File)
  {
    SecKeychainRef kc = openFile(file, error);
    if (kc == nullptr) { *failed = true; return q; }
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    if (forAdd) CFDictionarySetValue(q, kSecUseKeychain, kc);
    else
    {
      const void * items[] = { kc };
      CFArrayRef list = CFArrayCreate(kCFAllocatorDefault, items, 1, &kCFTypeArrayCallBacks);
      CFDictionarySetValue(q, kSecMatchSearchList, list);
      CFRelease(list);
    }
#pragma clang diagnostic pop
    CFRelease(kc);
  }
  return q;
}

void setShown(CFMutableDictionaryRef d, const keychain::Item & item)
{
  CFStringRef label = cfString(item.label), desc = cfString(item.description);
  CFDictionarySetValue(d, kSecAttrLabel, label);
  CFDictionarySetValue(d, kSecAttrDescription, desc);
  CFRelease(label); CFRelease(desc);
}
#endif

} // namespace

namespace keychain {

bool available() { return backend(nullptr) != Backend::None; }
bool biometricAvailable() {
#ifdef Q_OS_MACOS
  return available();
#else
  return false;
#endif
}
bool biometricWanted() { return biometricAvailable() && QSettings().value("security/touchId", false).toBool(); }

static bool authorized = false;
static bool authenticating = false;
void lockSession() { authorized = false; }
bool sessionLocked() { return biometricWanted() && !authorized; }
bool authorize(QString *error, bool force)
{
  if (authorized || (!force && !biometricWanted())) return true;
#ifdef Q_OS_MACOS
  if (authenticating) return false;
  authenticating = true;
  authorized = authenticate(error);
  authenticating = false;
  if (uiScripted()) fprintf(stderr, "[touch-id] biometric authorization=%d\n", int(authorized));
  return authorized;
#else
  Q_UNUSED(error);
  return false;
#endif
}

QString describe()
{
  QString file;
  switch (backend(&file))
  {
    case Backend::SecretService: return FscText::tr("the Linux Secret Service");
    case Backend::Default: return "the macOS Keychain";
    case Backend::File: return "the keychain " + file;
    default: return QString();
  }
}

Result read(const Item & item, QByteArray & secret, QString * error)
{
  secret.clear();
#ifdef Q_OS_MACOS
  if (!available()) { if (error) *error = "No keychain is in use."; return Result::Failed; }
  if (!authorize(error)) return Result::Failed;
  auto readFrom = [&]() -> Result {
    bool failed = false;
    CFMutableDictionaryRef q = query(item, false, error, &failed);
    if (failed) { CFRelease(q); return Result::Failed; }
    if (item.service=="FreeSCP webhook")
      CFDictionarySetValue(q,kSecUseAuthenticationUI,kSecUseAuthenticationUIFail);
    CFDictionarySetValue(q, kSecReturnData, kCFBooleanTrue);
    CFDictionarySetValue(q, kSecMatchLimit, kSecMatchLimitOne);
    CFTypeRef data = nullptr;
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    Boolean allowed = false;
    const bool quiet = biometricWanted() && SecKeychainGetUserInteractionAllowed(&allowed) == errSecSuccess && allowed;
    if (quiet) SecKeychainSetUserInteractionAllowed(false);
    const OSStatus st = SecItemCopyMatching(q, &data);
    if (quiet) SecKeychainSetUserInteractionAllowed(true);
#pragma clang diagnostic pop
    CFRelease(q);
    if (st == errSecItemNotFound) return Result::NotFound;
    if (st != errSecSuccess || data == nullptr) { if (error) *error = statusText(st); return Result::Failed; }
    CFDataRef d = static_cast<CFDataRef>(data);
    secret = QByteArray(reinterpret_cast<const char *>(CFDataGetBytePtr(d)), static_cast<int>(CFDataGetLength(d)));
    CFRelease(data);
    return Result::Found;
  };
  return readFrom();
#elif defined(Q_OS_LINUX)
  if (!available()) return Result::Failed;
  GError *problem=nullptr;
  if (item.service=="FreeSCP webhook") {
    // Omit SECRET_SEARCH_UNLOCK. A scheduled notification cannot request a prompt.
    auto *attributes=secret_attributes_build(&schema,"service",qUtf8Printable(item.service),
                                            "account",qUtf8Printable(item.account),nullptr);
    GList *items=secret_service_search_sync(nullptr,&schema,attributes,SECRET_SEARCH_LOAD_SECRETS,nullptr,&problem);
    g_hash_table_unref(attributes);
    auto *value=items ? secret_item_get_secret(SECRET_ITEM(items->data)) : nullptr;
    if (value) {
      gsize length=0;
      const auto *raw=secret_value_get(value,&length);
      secret=QByteArray(raw,int(length));
      secret_value_unref(value);
    }
    g_list_free_full(items,g_object_unref);
    if (problem || secret.isEmpty()) {serviceFailure(problem,error); return Result::Failed;}
    return Result::Found;
  }
  gchar *value=secret_password_lookup_sync(&schema,nullptr,&problem,
    "service",qUtf8Printable(item.service),"account",qUtf8Printable(item.account),nullptr);
  if (!value) {
    const auto result=problem ? Result::Failed : Result::NotFound;
    serviceFailure(problem,error);
    return result;
  }
  secret=QByteArray(value);
  secret_password_free(value);
  return Result::Found;
#else
  Q_UNUSED(item);
  if (error) *error = "No keychain is in use.";
  return Result::Failed;
#endif
}

bool write(const Item & item, const QByteArray & secret, QString * error)
{
#ifdef Q_OS_MACOS
  if (!authorize(error)) return false;
  if (!available()) { if (error) *error = "No keychain is in use."; return false; }
  bool failed = false;
  CFDataRef data = CFDataCreate(kCFAllocatorDefault, reinterpret_cast<const UInt8 *>(secret.constData()), secret.size());
  // Update an existing item in place. Deleting and recreating it changes the Keychain item's
  // owner/access-list metadata and macOS rejects that with errSecInvalidOwnerEdit (-25244),
  // especially for items that already have an access-control object. Access control is therefore
  // applied when a new item is created; an existing item keeps its current access policy.
  CFMutableDictionaryRef match = query(item, false, error, &failed);
  if (failed)
  {
    CFRelease(match); CFRelease(data); return false;
  }
  CFMutableDictionaryRef values = CFDictionaryCreateMutable(kCFAllocatorDefault, 0,
                                                              &kCFTypeDictionaryKeyCallBacks,
                                                              &kCFTypeDictionaryValueCallBacks);
  CFDictionarySetValue(values, kSecValueData, data);
  const OSStatus updated = SecItemUpdate(match, values);
  CFRelease(values);
  CFRelease(match);
  if (updated == errSecSuccess)
  {
    CFRelease(data);
    return true;
  }
  if (updated != errSecItemNotFound)
  {
    CFRelease(data);
    if (error) *error = statusText(updated);
    return false;
  }

  OSStatus st = errSecItemNotFound;
  {
    CFMutableDictionaryRef add = query(item, true, error, &failed);
    if (!failed)
    {
      CFDictionarySetValue(add, kSecValueData, data);
      setShown(add, item);
      st = SecItemAdd(add, nullptr);
    }
    CFRelease(add);
    if (failed) { CFRelease(data); return false; }
  }
  CFRelease(data);
  if (st != errSecSuccess) { if (error) *error = statusText(st); return false; }
  return true;
#elif defined(Q_OS_LINUX)
  if (!available() || secret.contains(char(0))) return false;
  GError *problem=nullptr;
  if (!secret_password_store_sync(&schema,SECRET_COLLECTION_DEFAULT,qUtf8Printable(item.label),
        secret.constData(),nullptr,&problem,"service",qUtf8Printable(item.service),
        "account",qUtf8Printable(item.account),nullptr)) {
    serviceFailure(problem,error);
    return false;
  }
  QByteArray check;
  const bool verified=read(item,check,error)==Result::Found && check==secret;
  check.fill(0);
  if (!verified) serviceFailure(nullptr,error);
  return verified;
#else
  Q_UNUSED(item); Q_UNUSED(secret);
  if (error) *error = "No keychain is in use.";
  return false;
#endif
}

bool remove(const Item & item, QString * error)
{
#ifdef Q_OS_MACOS
  if (!available()) return true;
  bool failed = false;
  CFMutableDictionaryRef q = query(item, false, error, &failed);
  if (failed) { CFRelease(q); return false; }
  const OSStatus st = SecItemDelete(q);
  CFRelease(q);
  if (st == errSecSuccess || st == errSecItemNotFound) return true;
  if (error) *error = statusText(st);
  return false;
#elif defined(Q_OS_LINUX)
  if (!available()) return false;
  GError *problem=nullptr;
  secret_password_clear_sync(&schema,nullptr,&problem,"service",qUtf8Printable(item.service),
                              "account",qUtf8Printable(item.account),nullptr);
  if (problem) { serviceFailure(problem,error); return false; }
  return true;
#else
  Q_UNUSED(item); Q_UNUSED(error);
  return true;
#endif
}

} // namespace keychain
