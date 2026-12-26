//---------------------------------------------------------------------------
// secrets.cpp — see secrets.h.
//---------------------------------------------------------------------------
#include "portable.h"
#include "translations.h"
#include "secrets.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QInputDialog>
#include <QHash>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

#include "enginebridge.h"
#include "keychain.h"
#include "uicommon.h"

namespace {

QString gMaster;            // the master password given in this run
bool gHaveMaster = false;
bool gDeclined = false;     // the user cancelled the prompt: do not ask again until askAgain()
bool gKeychainFailed = false;  // the keychain refused in this run: not tried again until askAgain()
bool gKeychainWarned = false;  // ...and the user was told once
bool gKeychainLost = false;    // a password could not be read in this run (until one is read again):
                               // a form filled now lacks it - saving it must not delete the item
QHash<QString, QString> gKeychainCache; // one successful User Presence unlock serves this app run

const char * const kVerifierKey = "security/masterVerifier";
const char * const kUseKeychainKey = "security/useKeychain";
const char * const kKeychainMarker = "keychain:";
const QStringList kPasswordKeys = { "pass", "proxyPass", "tunnelPass" };

QString verifier() { return QSettings().value(kVerifierKey).toString(); }

// Older builds used a different service while Touch ID was enabled.
// Pin that choice once so toggling startup authentication cannot switch
// a site back to an obsolete copy of its password.
bool useTouchService() { return QSettings().value("security/legacyTouchService", false).toBool(); }

//--- keychain items ------------------------------------------------------------
// One item per stored password. The service names the field (and the settings store, when it is
// not the user's normal one - the tests' stores never share the user's items); the account is the
// site's name.
QString keychainService(const QString & key, bool touchId = false)
{
  QString service = "FreeSCP";
  if (key == "proxyPass") service += " proxy";
  else if (key == "tunnelPass") service += " tunnel";
  const QString org = QCoreApplication::organizationName();
  if (org != "WinSCP-native-port") service += " [" + org + "]";
  if (touchId) service += " Touch ID";
  return service;
}

keychain::Item keychainItem(const QString & site, const QString & key, const QString & who, bool touchId = false)
{
  keychain::Item item;
  item.service = keychainService(key, touchId);
  item.account = site;
  const QString what = (key == "proxyPass") ? " - proxy" : (key == "tunnelPass") ? " - SSH tunnel" : "";
  item.label = "FreeSCP: " + site + what + (who.isEmpty() ? QString() : " (" + who + ")");
  item.description = "FreeSCP saved site password";
  return item;
}

keychain::Item legacyKeychainItem(const QString & site, const QString & key, const QString & who)
{
  return keychainItem(site, key, who, false);
}

QString cacheKey(const QString & site, const QString & key)
{
  return site + QChar(0x1f) + key;
}

// "user@host" of a stored site's field, for the item's label.
QString storedWho(const QSettings & s, const QString & site, const QString & key)
{
  const QString prefix = (key == "proxyPass") ? "proxy" : (key == "tunnelPass") ? "tunnel" : "";
  const QString user = s.value(site + "/" + (prefix.isEmpty() ? QString("user") : prefix + "User")).toString();
  const QString host = s.value(site + "/" + (prefix.isEmpty() ? QString("host") : prefix + "Host")).toString();
  if (host.isEmpty()) return user;
  return user.isEmpty() ? host : user + "@" + host;
}

void keychainRefused(const QString & error, QWidget * parent)
{
  gKeychainFailed = true;
  gKeychainLost = true;
  fprintf(stderr, "[keychain] %s\n", error.toUtf8().constData());
  if (!gKeychainWarned && !uiScripted() && !(parent && parent->property("secretLogin").toBool()))
    appMessage(parent, FscText::tr("Saved passwords"), FscText::tr("The saved password could not be read from ") + keychain::describe()
               + ". Type the password when you connect.\n\n" + error);
  gKeychainWarned = true;
}

//--- stored forms -----------------------------------------------------------------
enum class Form { Plain, Master, Keychain };
Form formOf(const QString & stored)
{
  if (stored.startsWith("enc:")) return Form::Master;
  if (stored == kKeychainMarker) return Form::Keychain;
  return Form::Plain;
}

QString escapePlain(const QString & plain)
{
  if (plain.isEmpty()) return QString();
  const bool looksTagged = plain.startsWith("enc:") || plain.startsWith(kKeychainMarker) || plain.startsWith("plain:");
  return looksTagged ? "plain:" + plain : plain;
}
QString unescapePlain(const QString & stored) { return stored.startsWith("plain:") ? stored.mid(6) : stored; }

//--- moving every stored password to another form ------------------------------------
// Target `to` (with `newMaster` for Form::Master); values already in the target form are left alone
// unless `all` (a new master password re-encrypts everything). Reads with the master password
// `oldMaster` if `haveOld`. All or nothing: the settings change only when every value was read and
// every keychain item written; the old keychain items are deleted last.
bool recodeAll(Form to, const QString & newMaster, bool haveOld, const QString & oldMaster, bool all, QString * error)
{
  if (portable::active() && to==Form::Plain) { if (error) *error=FscText::tr("Portable profiles require encrypted passwords."); return false; }
  struct Change { QString site, key, path, plain, who; Form from; };
  QSettings s;
  s.beginGroup("sites");
  QList<Change> changes;
  for (const QString & site : s.childGroups())
    for (const QString & key : kPasswordKeys)
    {
      const QString path = site + "/" + key;
      const QString stored = s.value(path).toString();
      if (stored.isEmpty()) continue;
      const Form from = formOf(stored);
      if ((from == to) && !all) continue;
      Change c{ site, key, path, QString(), storedWho(s, site, key), from };
      if (from == Form::Plain) c.plain = unescapePlain(stored);
      else if (from == Form::Master)
      {
        std::string plain;
        if (!haveOld || !engine::unprotectSecret(s8(stored.mid(4)), s8(oldMaster), plain))
        {
          if (error) *error = QString("The password stored for the site \"%1\" cannot be decrypted with the current master password. Nothing was changed.").arg(site);
          return false;
        }
        c.plain = u8(plain);
      }
      else
      {
        QByteArray secret; QString err;
        const keychain::Item current = keychainItem(site, key, c.who, useTouchService());
        keychain::Result r = keychain::read(current, secret, &err);
        if (r == keychain::Result::NotFound && useTouchService())
          r = keychain::read(legacyKeychainItem(site, key, c.who), secret, &err);
        if (r == keychain::Result::Failed
#ifdef Q_OS_LINUX
            || r == keychain::Result::NotFound
#endif
           )
        {
          if (error) *error = QString("The password of the site \"%1\" cannot be read from %2: %3. Nothing was changed.").arg(site, keychain::describe(), err);
          return false;
        }
        c.plain = QString::fromUtf8(secret);   // an item that is gone: no password (as it already was)
      }
      changes.append(c);
    }
  // the new keychain items first: if one cannot be written, nothing has changed yet
  QList<keychain::Item> written;
  QList<QPair<QString, QString>> values;
  for (const Change & c : changes)
  {
    QString value;
    if (c.plain.isEmpty()) value = QString();
    else if (to == Form::Master) value = "enc:" + u8(engine::protectSecret(s8(c.plain), s8(newMaster)));
    else if (to == Form::Plain) value = escapePlain(c.plain);
    else
    {
      const keychain::Item item = keychainItem(c.site, c.key, c.who, useTouchService());
      QString err;
      if (!keychain::write(item, c.plain.toUtf8(), &err))
      {
        for (const keychain::Item & w : written) keychain::remove(w, nullptr);
        if (error) *error = QString("The password of the site \"%1\" cannot be stored in %2: %3. Nothing was changed.").arg(c.site, keychain::describe(), err);
        return false;
      }
      written.append(item);
      value = kKeychainMarker;
    }
    values.append(qMakePair(c.path, value));
  }
  for (const auto & v : values)
  {
    if (v.second.isEmpty()) s.remove(v.first); else s.setValue(v.first, v.second);
  }
  s.endGroup();
  s.sync();
  if (s.status()!=QSettings::NoError) {
    if (error) *error=FscText::tr("Cannot update profile references. Check storage and retry.");
    return false;
  }
  if (to != Form::Keychain)
    for (const Change & c : changes)
      if (c.from == Form::Keychain)
      {
        keychain::remove(keychainItem(c.site, c.key, QString(), useTouchService()), nullptr);
        keychain::remove(legacyKeychainItem(c.site, c.key, QString()), nullptr);
      }
  return true;
}

bool anyStoredAs(Form form)
{
  QSettings s;
  s.beginGroup("sites");
  for (const QString & site : s.childGroups())
    for (const QString & key : kPasswordKeys)
    {
      const QString stored = s.value(site + "/" + key).toString();
      if (!stored.isEmpty() && formOf(stored) == form) return true;
    }
  return false;
}

} // namespace

namespace secrets {

bool masterEnabled() { return !verifier().isEmpty(); }
int plainPasswordCount()
{
  QSettings s;
  s.beginGroup("sites");
  int count=0;
  for (const auto &site : s.childGroups())
    for (const auto &key : kPasswordKeys) {
      const auto stored=s.value(site+"/"+key).toString();
      if (!stored.isEmpty() && formOf(stored)==Form::Plain) ++count;
    }
  return count;
}

bool keychainAvailable() { return keychain::available(); }
bool keychainWanted() { return keychain::available() && QSettings().value(kUseKeychainKey, true).toBool(); }
bool keychainEnabled() { return keychainWanted() && !masterEnabled(); }
QString keychainName() { return keychain::describe(); }
bool touchIdAvailable() { return keychain::biometricAvailable(); }
bool touchIdWanted() { return keychain::biometricWanted(); }
bool unlocked() { return !engine::credentialsLocked && (!masterEnabled() || gHaveMaster) && !gKeychainLost && !keychain::sessionLocked(); }
void lock() { gMaster.clear(); gHaveMaster = false; gDeclined = false; gKeychainCache.clear(); keychain::lockSession(); }
static unsigned generation=0;
void expire() {
  ++generation;
  engine::credentialsLocked=true;
  QSettings().setValue("security/locked",true);
  lock();
}
bool resume(const QString &password) {
  if (!engine::credentialsLocked) return true;
  const auto before=generation;
  const bool master=masterEnabled();
  const QString check=master ? verifier() : QSettings().value("security/idleVerifier").toString();
  if (password.isEmpty() || check.isEmpty() || !engine::masterVerify(s8(password),s8(check))) return false;
  QString error;
  if ((!master && touchIdWanted() && !keychain::authorize(&error)) || before!=generation) {
    lock();
    return false;
  }
  if (master) { gMaster=password; gHaveMaster=true; }
  askAgain();
  QSettings().remove("security/locked");
  engine::credentialsLocked=false;
  return true;
}
void askAgain() { gDeclined = false; gKeychainFailed = false; gKeychainLost = false; gKeychainWarned = false; }
bool isProtected(const QString & stored) { return formOf(stored) != Form::Plain; }
bool isInKeychain(const QString & stored) { return formOf(stored) == Form::Keychain; }

QString stateText()
{
  if (masterEnabled()) return FscText::tr("A master password is set: the saved passwords are stored encrypted with it.");
#ifdef Q_OS_LINUX
  if (keychainWanted()) return FscText::tr("New passwords use the Linux Secret Service. Unprotected entries: %1.").arg(plainPasswordCount());
#endif
  if (keychainWanted()) return FscText::tr("The saved passwords are kept in ") + keychain::describe() + FscText::tr(", one item per site (see Keychain Access).");
  return FscText::tr("No master password is set: the saved passwords are stored unprotected, as typed.");
}

QString fromStored(const QString & site, const QString & key, const QString & stored, QWidget * parent, bool * ok);

void startup(QWidget *)
{
  if (keychain::available())
  {
    QSettings s;
    if (!s.contains("security/legacyTouchService"))
      s.setValue("security/legacyTouchService", touchIdWanted());
    QString error;
    if (keychainEnabled() && !keychain::authorize(&error))
    {
      fprintf(stderr, "[touch-id] %s\n", error.toUtf8().constData());
      return;
    }
  }
#ifdef Q_OS_LINUX
  // Migrate only on explicit confirmation in Security, never at launch.
  return;
#endif
  // Passwords saved as typed (an older version, or with the keychain turned off before): into the
  // keychain, once.
  if (keychainEnabled() && anyStoredAs(Form::Plain))
  {
    QString error;
    if (recodeAll(Form::Keychain, QString(), false, QString(), false, &error))
      fprintf(stderr, "[keychain] the saved passwords were moved to %s\n", keychain::describe().toUtf8().constData());
    else
    {
      fprintf(stderr, "[keychain] the saved passwords stay as they were: %s\n", error.toUtf8().constData());
      // Startup must remain usable even when the user cancels the Keychain prompt. The next
      // explicit connection attempt can ask again through the normal login flow.
    }
  }

  // Never probe a stored credential just to open the application.
}

bool unlock(QWidget * parent)
{
  if (engine::credentialsLocked) return false;
  if (!masterEnabled() || gHaveMaster) return true;
  const QString v = verifier();
  if (!qEnvironmentVariableIsEmpty("WINSCP_MASTER_PASSWORD"))      // scripted runs
  {
    const QString given = qEnvironmentVariable("WINSCP_MASTER_PASSWORD");
    if (engine::masterVerify(s8(given), s8(v))) { gMaster = given; gHaveMaster = true; return true; }
    fprintf(stderr, "[master] the master password given is wrong\n");
    return false;
  }
  if (uiScripted()) { fprintf(stderr, "[master] the master password is needed and was not given\n"); return false; }
  if (gDeclined) return false;
  for (int attempt = 0; attempt < 3; ++attempt)
  {
    bool okIn = false;
    const QString given = QInputDialog::getText(parent, "Master password",
      attempt == 0 ? QString("The passwords of the saved sites are protected.\n\n&Master password:")
                   : QString("That is not the master password.\n\n&Master password:"),
      QLineEdit::Password, QString(), &okIn);
    if (engine::credentialsLocked) return false;
    if (!okIn) { gDeclined = true; return false; }
    if (engine::masterVerify(s8(given), s8(v))) { gMaster = given; gHaveMaster = true; return true; }
  }
  appMessage(parent, FscText::tr("Master password"), FscText::tr("The master password was wrong three times."));
  gDeclined = true;
  return false;
}

QString toStored(const QString & site, const QString & key, const QString & plain, const QString & who,
                 QWidget * parent, bool * ok)
{
  if (engine::credentialsLocked) { if (ok) *ok=false; return {}; }
  if (ok) *ok = true;
  if (portable::active() && !masterEnabled()) return {};
  if (masterEnabled())
  {
    if (plain.isEmpty()) return QString();
    if (!unlock(parent)) { if (ok) *ok = false; return QString(); }
    return "enc:" + u8(engine::protectSecret(s8(plain), s8(gMaster)));
  }
  if (keychainWanted())
  {
    const keychain::Item item = keychainItem(site, key, who, useTouchService());
    QString error;
    if (plain.isEmpty())
    {
#ifdef Q_OS_LINUX
      if (isInKeychain(QSettings().value("sites/"+site+"/"+key).toString()) &&
          !keychain::remove(item,&error)) { if (ok) *ok=false; return QString(); }
#else
      keychain::remove(item, nullptr);
      keychain::remove(legacyKeychainItem(site, key, who), nullptr);
#endif
      gKeychainCache.remove(cacheKey(site, key));
      return QString();
    }
    if (keychain::write(item, plain.toUtf8(), &error))
    {
      // A site can be edited while its old password is still cached from the list selection.
      // Replace that value immediately so reopening/selecting the site in this run shows the
      // password that was just saved rather than the stale one.
#ifdef Q_OS_MACOS
      gKeychainCache.insert(cacheKey(site, key), plain);
#endif
      return kKeychainMarker;
    }
    // never as plain text because the keychain refused: the site is not saved
    fprintf(stderr, "[keychain] %s\n", error.toUtf8().constData());
    if (!uiScripted())
      appMessage(parent, FscText::tr("Saved passwords"), FscText::tr("The password could not be stored in ") + keychain::describe()
                 + ", so the site was not saved.\n\n" + error
                 + "\n\nTo store passwords without it, turn it off in Preferences > Security.");
    if (ok) *ok = false;
    return QString();
  }
  return escapePlain(plain);
}

QString fromStored(const QString & site, const QString & key, const QString & stored, QWidget * parent, bool * ok)
{
  if (engine::credentialsLocked) { if (ok) *ok=false; return {}; }
  if (ok) *ok = true;
  if (!stored.isEmpty() && keychainEnabled() && keychain::sessionLocked())
  {
    QString error;
    if (gKeychainFailed || !keychain::authorize(&error))
    {
      gKeychainFailed = true;
      gKeychainLost = true;
      if (ok) *ok = false;
      return QString();
    }
  }
  if (engine::credentialsLocked) { keychain::lockSession(); if (ok) *ok=false; return {}; }
  switch (formOf(stored))
  {
    case Form::Plain: return unescapePlain(stored);
    case Form::Master:
    {
      if (!unlock(parent)) { if (ok) *ok = false; return QString(); }
      std::string plain;
      if (engine::unprotectSecret(s8(stored.mid(4)), s8(gMaster), plain)) return u8(plain);
      if (ok) *ok = false;
      return QString();
    }
    case Form::Keychain:
    default:
    {
#ifdef Q_OS_MACOS
      const QString cachedKey = cacheKey(site, key);
      if (gKeychainCache.contains(cachedKey)) return gKeychainCache.value(cachedKey);
#endif
      if (gKeychainFailed || !keychain::available()) { if (ok) *ok = false; return QString(); }
      QByteArray secret; QString error;
      const keychain::Item currentItem = keychainItem(site, key, QString(), useTouchService());
      keychain::Result result = keychain::read(currentItem, secret, &error);
      if (result == keychain::Result::NotFound && useTouchService())
        result = keychain::read(legacyKeychainItem(site, key, QString()), secret, &error);
      switch (result)
      {
        case keychain::Result::Found:
        {
          gKeychainLost = false;
          const QString value = QString::fromUtf8(secret);
#ifdef Q_OS_MACOS
          gKeychainCache.insert(cachedKey, value);
#endif
          return value;
        }
        case keychain::Result::NotFound:
#ifdef Q_OS_LINUX
          keychainRefused(error,parent);
          if (ok) *ok=false;
          return QString();
#endif
          fprintf(stderr, "[keychain] no item for the site \"%s\" (%s): no password\n", site.toUtf8().constData(), key.toUtf8().constData());
          return QString();
        default:
          keychainRefused(error, parent);
          if (ok) *ok = false;
          return QString();
      }
    }
  }
}

bool canCreateItem(const QString &site,const QString &key)
{
  if (masterEnabled()) return true;
  if (!keychainEnabled()) return false;
  QByteArray value;
  QString error;
  return keychain::read(keychainItem(site,key,{},useTouchService()),value,&error)==keychain::Result::NotFound;
}

bool rollbackItem(const QString &site,const QString &key)
{
  gKeychainCache.remove(cacheKey(site,key));
  QString error;
  return keychain::remove(keychainItem(site,key,{},useTouchService()),&error);
}

void forgetSite(const QString & site)
{
  if (!keychain::available()) return;
  QSettings s;
  for (const QString & key : kPasswordKeys)
    if (isInKeychain(s.value("sites/" + site + "/" + key).toString()))
    {
      keychain::remove(keychainItem(site, key, QString(), useTouchService()), nullptr);
      keychain::remove(legacyKeychainItem(site, key, QString()), nullptr);
      gKeychainCache.remove(cacheKey(site, key));
    }
}

bool setMaster(const QString & current, const QString & newPassword, QString * error)
{
  if (engine::credentialsLocked) { if (error) *error=FscText::tr("Unlock saved passwords first."); return false; }
  if (newPassword.isEmpty()) { if (error) *error = FscText::tr("The master password cannot be empty."); return false; }
  const bool had = masterEnabled();
  if (had && !engine::masterVerify(s8(current), s8(verifier()))) { if (error) *error = FscText::tr("The current master password is wrong."); return false; }
  askAgain();
  if (!recodeAll(Form::Master, newPassword, had, current, true, error)) return false;
  QSettings s; s.setValue(kVerifierKey, u8(engine::masterVerifier(s8(newPassword)))); s.sync();
  gMaster = newPassword; gHaveMaster = true;
  return true;
}

bool removeMaster(const QString & current, QString * error)
{
  if (engine::credentialsLocked) { if (error) *error=FscText::tr("Unlock saved passwords first."); return false; }
  if (!masterEnabled()) return true;
  if (QSettings().value("security/idleMinutes").toInt() || QSettings().value("security/screenLock").toBool()) {
    if (error) *error=FscText::tr("Disable automatic locking before removing the master password.");
    return false;
  }
  if (!engine::masterVerify(s8(current), s8(verifier()))) { if (error) *error = FscText::tr("The current master password is wrong."); return false; }
  if (!recodeAll(keychainWanted() ? Form::Keychain : Form::Plain, QString(), true, current, true, error)) return false;
  QSettings s; s.remove(kVerifierKey); s.sync();
  lock();
  return true;
}

bool setUseKeychain(bool on, QString * error)
{
  if (engine::credentialsLocked) { if (error) *error=FscText::tr("Unlock saved passwords first."); return false; }
  if (!on && touchIdWanted())
  {
    if (error) *error = "Turn off Touch ID before disabling the Keychain.";
    return false;
  }
  if (!keychain::available()) { if (error) *error = "No keychain is available."; return false; }
  askAgain();
  if (!masterEnabled() && !recodeAll(on ? Form::Keychain : Form::Plain, QString(), false, QString(), false, error)) return false;
  QSettings s; s.setValue(kUseKeychainKey, on); s.sync();
  return true;
}

bool setTouchIdWanted(bool on, QString * error)
{
  if (engine::credentialsLocked) { if (error) *error=FscText::tr("Unlock saved passwords first."); return false; }
  if (!touchIdAvailable()) { if (error) *error = "Touch ID protection is only available with the macOS Keychain."; return false; }
  if (!keychain::authorize(error, true)) return false;
  if (masterEnabled()) { if (error) *error = "Disable the master password first to use Touch ID protection."; return false; }
  QSettings s;
  s.setValue("security/touchId", on);
  s.sync();
  gKeychainCache.clear();
  if (!on) keychain::lockSession();
  askAgain();
  return true;
}

bool showMasterPasswordDialog(QWidget * parent)
{
  const bool had = masterEnabled();
  QDialog d(parent);
  d.setWindowTitle(had ? FscText::tr("Change master password") : FscText::tr("Set master password"));
  auto * lay = new QVBoxLayout(&d);
  auto * intro = new QLabel(had
    ? (keychainWanted() ? "Enter the current master password, and a new one - or tick \"Remove\" to keep the passwords in " + keychain::describe() + " again."
                        : "Enter the current master password, and a new one - or tick \"Remove\" to store the passwords unprotected again.")
    : "The passwords of your saved sites (also tunnel and proxy passwords) will be stored encrypted with AES-256, "
      "with a key made from this master password. You are asked for it once each time FreeSCP starts and a saved "
      "password is needed.\n\nThere is no way to recover the saved passwords if you forget it.");
  intro->setWordWrap(true); intro->setMinimumWidth(420);
  lay->addWidget(intro);
  auto * form = new QFormLayout;
  auto * cur = new QLineEdit; cur->setEchoMode(QLineEdit::Password); cur->setObjectName("current");
  auto * pw1 = new QLineEdit; pw1->setEchoMode(QLineEdit::Password); pw1->setObjectName("new");
  auto * pw2 = new QLineEdit; pw2->setEchoMode(QLineEdit::Password); pw2->setObjectName("confirm");
  if (had) form->addRow(FscText::tr("&Current master password:"), cur); else cur->hide();
  form->addRow(FscText::tr("&New master password:"), pw1);
  form->addRow(FscText::tr("&Repeat it:"), pw2);
  lay->addLayout(form);
  auto * remove = new QCheckBox(keychainWanted() ? QString("Re&move the master password (keep the passwords in the keychain instead)")
                                                 : QString("Re&move the master password (store passwords unprotected)")); remove->setObjectName("remove");
  remove->setVisible(had);
  lay->addWidget(remove);
  QObject::connect(remove, &QCheckBox::toggled, &d, [pw1, pw2](bool on) { pw1->setEnabled(!on); pw2->setEnabled(!on); });
  auto * bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  bb->button(QDialogButtonBox::Ok)->setObjectName("dialogOk");
  lay->addWidget(bb);
  bool changed = false;
  QObject::connect(bb, &QDialogButtonBox::rejected, &d, &QDialog::reject);
  QObject::connect(bb, &QDialogButtonBox::accepted, &d, [&] {
    QString error;
    if (had && remove->isChecked())
    {
      if (!removeMaster(cur->text(), &error)) { appMessage(&d, d.windowTitle(), error); return; }
    }
    else
    {
      if (pw1->text().isEmpty()) { appMessage(&d, d.windowTitle(), "Enter the new master password."); pw1->setFocus(); return; }
      if (pw1->text() != pw2->text()) { appMessage(&d, d.windowTitle(), "The two passwords are not the same."); pw2->setFocus(); return; }
      if (!setMaster(cur->text(), pw1->text(), &error)) { appMessage(&d, d.windowTitle(), error); return; }
    }
    changed = true;
    d.accept();
  });
  (had ? cur : pw1)->setFocus();
  execDialog(d, "masterpassword");
  return changed;
}

} // namespace secrets
