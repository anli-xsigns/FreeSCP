#include "../filezilla/compat/transferpause.h"
//---------------------------------------------------------------------------
// enginebridge.cpp — the ONLY UI TU compiled with engine flags (-fshort-wchar -fms-extensions).
// Calls the ported engine/rtlcompat and converts UnicodeString <-> UTF-8 std::string.
//---------------------------------------------------------------------------
#include "jumproute.h"
#include "enginebridge.h"
#include "rclonefs.h"
#include "../rclone/rclonedaemon.h"
#include "writeguard.h"

#include <vcl.h>              // ported RTL + platform layer (rtlcompat): UnicodeString,
                              // FindFirst/TSearchRec, path helpers, GetEnvironmentVariable.
#include "CoreMain.h"         // engine globals (Configuration, ApplicationLog, ...)
#include "PuttyTools.h"       // KeyType/LoadKey/SaveKey (OpenSSH -> .ppk conversion)
#include "Configuration.h"
#include "HierarchicalStorage.h"
extern std::unique_ptr<TCriticalSection> PuttyStorageSection;
#include "SessionData.h"
#include "Terminal.h"
#include <winscp/SyncRetry.h>
#include "CopyParam.h"
#include "Interface.h"
#include "RemoteFiles.h"
#include "FileSystems.h"
#include "S3FileSystem.h"
#include "SftpFileSystem.h"
#include "Exceptions.h"
#include "TextsCore.h"        // TUNNEL_INSTRUCTION2 (recognizing prompts asked by the tunnel)
#include "Cryptography.h"     // AES256EncyptWithMAC & co. (master password)
#include <algorithm>
#include <climits>
#include <cstdio>
#include <ctime>
#include <csignal>

#include <filesystem>
#include <memory>
#include <mutex>
#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>
#include <unistd.h>
#include <sys/stat.h>
#include <fcntl.h>
extern "C" {
// native/putty/src/uxagent.c
void winscp_agent_set_socket(const char * path);
char * winscp_agent_socket(void);       // malloc'ed, or NULL
bool agent_exists(void);
void winscp_forwarding_reply(bool);
bool winscp_forwarding_accepted(void);
bool winscp_agent_keys(void *, void (*)(void *, const char *, const char *, const void *, size_t));
// native/putty/src/uxkeyexport.c
int freescp_ppk_to_openssh(const char * in, const char * out, const char * passphrase);
}

void __fastcall PuttyInitialize();   // one-time PuTTY init (sk_init + appname)
void __fastcall NeonInitialize();    // ne_sock_init (WebDAV/HTTP)
extern void (*FreeSCPGuiPump)();     // native/harness/interface_stub.cpp: called by ::ProcessGUI()

namespace {

std::string ToU8(const UnicodeString & s) { return std::string(UTF8String(s).c_str()); }
UnicodeString FromU8(const std::string & s) { return UTF8ToString(RawByteString(s.c_str())); }

//--- diagnostics log (flushes every line so the last entry survives a crash) -----------------
std::mutex g_logMtx;
FILE * g_logFp = nullptr;
std::function<void(const std::string &)> applicationLog;

// The diagnostics logs live in a private per-user directory, never in the shared /tmp: they carry
// user and host names and server messages, and a fixed name in /tmp can be pre-created or linked by
// another local user (the log used to follow a symbolic link there and append to its target).
// macOS ~/Library/Logs/FreeSCP, else $XDG_STATE_HOME/freescp (~/.local/state/freescp);
// FREESCP_LOG_DIR overrides (tests). The directory is 0700, the files 0600, opened without
// following links.
std::string LogDir()
{
  static const std::string Dir = []
  {
    if (const char * Env = getenv("FREESCP_LOG_DIR"); (Env != nullptr) && (*Env != '\0')) return std::string(Env);
    const char * Home = getenv("HOME");
    std::string Base = ((Home != nullptr) && (*Home != '\0')) ? Home : "/tmp";
#ifdef __APPLE__
    return Base + "/Library/Logs/FreeSCP";
#else
    const char * State = getenv("XDG_STATE_HOME");
    return (((State != nullptr) && (State[0] == '/')) ? std::string(State) : Base + "/.local/state") + "/freescp";
#endif
  }();
  return Dir;
}
// Creates the directory (0700) if needed; false when it is not a private directory of this user.
bool EnsurePrivateLogDir()
{
  const std::string Dir = LogDir();
  std::error_code Ec;
  std::filesystem::create_directories(std::filesystem::path(Dir).parent_path(), Ec);
  mkdir(Dir.c_str(), 0700);
  struct stat St;
  if ((lstat(Dir.c_str(), &St) != 0) || !S_ISDIR(St.st_mode) || (St.st_uid != getuid())) return false;
  if ((St.st_mode & 077) != 0) chmod(Dir.c_str(), 0700);
  return true;
}
const size_t kLogRotateSize = 10 * 1024 * 1024;   // then the log becomes <name>.1 (one generation kept)
FILE * OpenPrivateLog(const std::string & Path)
{
  if (!EnsurePrivateLogDir()) return nullptr;
  struct stat St;
  if ((lstat(Path.c_str(), &St) == 0) && S_ISREG(St.st_mode) && (static_cast<size_t>(St.st_size) > kLogRotateSize))
    rename(Path.c_str(), (Path + ".1").c_str());
  int Fd = open(Path.c_str(), O_WRONLY | O_APPEND | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
  if (Fd < 0) return nullptr;
  if ((fstat(Fd, &St) != 0) || !S_ISREG(St.st_mode) || (St.st_uid != getuid())) { close(Fd); return nullptr; }
  if ((St.st_mode & 077) != 0) fchmod(Fd, 0600);
  FILE * Fp = fdopen(Fd, "a");
  if (Fp == nullptr) close(Fd);
  return Fp;
}
std::string DiagnosticsLogPath() { return LogDir() + "/freescp.log"; }
std::string SessionLogPath() { return LogDir() + "/freescp-session.log"; }

// Worker logins never invoke a GUI callback directly.
thread_local engine::LoginCallbacks * workerLogin = nullptr;
void LogLine(const std::string & s)
{
  if (workerLogin && workerLogin->diagnosticOnly) return;
  std::lock_guard<std::mutex> lk(g_logMtx);
  if (applicationLog) { applicationLog(s); return; }
  if (g_logFp == nullptr) g_logFp = OpenPrivateLog(DiagnosticsLogPath());
  if (g_logFp == nullptr) return;
  char ts[32]; time_t t = time(nullptr); struct tm tm; localtime_r(&t, &tm);
  strftime(ts, sizeof(ts), "%H:%M:%S", &tm);
  fprintf(g_logFp, "%s %s\n", ts, s.c_str());
  fflush(g_logFp);
}

// Only an opt-in, pre-opened private file is touched in a fatal handler.
// No heap, Qt, stdio, stack unwinding or network work here.
static_assert(std::atomic<int>::is_always_lock_free);
std::atomic<int> crashDescriptor{-1};
void CrashHandler(int sig)
{
  const int fd=crashDescriptor.exchange(-1);
  if (fd>=0) {
    const char marker=sig==SIGSEGV?'S':sig==SIGABRT?'A':sig==SIGBUS?'B':'I';
    const auto written=::write(fd,&marker,1);
    (void)written;
  }
  signal(sig,SIG_DFL);
  raise(sig);
}

//--- remote SFTP session state (single session) ---
class BridgeConfiguration : public TConfiguration
{
public:
  __fastcall BridgeConfiguration() : TConfiguration() {}
  virtual UnicodeString TemporaryDir(bool = false) { return UnicodeString(L"/tmp/"); }
};

// Last successful connect options, so we can open additional (parallel) connections to the same server.
// `interactive`: the login needed answers only the user can give (2FA / keyboard-interactive codes) -
// such a session is not silently reconnected for parallel transfers.
struct ConnParams { engine::ConnectOptions o; bool valid = false; bool interactive = false; UnicodeString hostKey, tunnelHostKey; };

// One open session = one tab. The active session's members are reached via the g_terminal/g_sessionData/
// g_lastParams macro below, so the ~70 existing call sites are unchanged. When no session
// is active, AS() returns a static empty Sess (null term) so remoteConnected() is simply false.
struct Sess {
  jumpRoute::Files chain;
  std::unique_ptr<TTerminal> term;
  std::unique_ptr<TSessionData> data;
  ConnParams params;
  std::string label,home;
  std::vector<std::string> tempKeys;   // converted private keys, removed once the session is open
  int autoAnswers = 0;                 // prompts answered without a user (headless), per connect
  bool lostReported = false;           // engine::idle() has reported this session lost
  std::string lostReason;              // ... and why
  int id = 0;                          // see engine::activeSessionId()
};
int g_nextSessionId = 1;
std::vector<std::unique_ptr<Sess>> g_sess;
int g_active = -1;
Sess & AS() { static Sess empty; return (g_active >= 0 && g_active < (int)g_sess.size()) ? *g_sess[g_active] : empty; }
void DropActiveSession() {
  if (g_active < 0 || g_active >= (int)g_sess.size()) return;
  Sess * s = g_sess[g_active].get();
  if (s->term) { try { if (s->term->Active) s->term->Close(); } catch (...) {} }
  g_sess.erase(g_sess.begin() + g_active);
  g_active = g_sess.empty() ? -1 : (g_active >= (int)g_sess.size() ? (int)g_sess.size() - 1 : g_active);
}
#define g_terminal    (AS().term)
#define g_sessionData (AS().data)
#define g_lastParams  (AS().params)

bool g_engineInited = false;
std::function<bool(const engine::TransferProgress &)> g_progressCb;
thread_local bool queueWorker = false;
thread_local std::string plainConfirmation;
struct PlainConfirmation {
  std::string previous;
  explicit PlainConfirmation(const engine::TransferSettings *settings) : previous(std::move(plainConfirmation)) {
    plainConfirmation.clear();
    if (settings && !settings->confirmedPlainPath.empty())
      plainConfirmation="This existing file will remain unencrypted. Overwrite it?\n"+settings->confirmedPlainPath;
  }
  ~PlainConfirmation() { plainConfirmation=std::move(previous); }
};
thread_local const std::atomic<unsigned long> * queueRate = nullptr;
thread_local engine::ScpRetry * activeRetry = nullptr;
std::function<bool()> g_opCancel;   // polled from the progress event of a running size calculation
// Set by OnQueryUser / OnShowExtendedException so an operation can report the engine's message.
// Per thread: the engine calls back on the thread running the operation, and parallel transfers
// run several at once (one shared string was both a data race and a way to blame the wrong file).
thread_local std::string g_lastTransferError;
// An error query that offers "Yes" is a way to recover (e.g. "cannot overwrite: delete the file and
// create it again?"). It is taken - but when the recovery fails too the engine asks the same
// question again, and answering Yes for ever was an endless loop: uploading over a read-only file
// in a read-only directory never returned. The same question three times in a row within a few
// seconds is a failure.
bool RecoverWithYes(const std::string & query)
{
  thread_local std::string last;
  thread_local int repeats = 0;
  thread_local std::chrono::steady_clock::time_point at;
  const auto now = std::chrono::steady_clock::now();
  if (query == last && (now - at) < std::chrono::seconds(5)) ++repeats; else repeats = 0;
  last = query; at = now;
  return repeats < 2;
}
// Questions asked while a session opens (engine::ServerQuery): the server's identity above all.
// Connect runs on the caller (UI) thread, so the GUI can show a modal dialog from here.
thread_local bool scheduledSync=false;
std::function<int(const engine::ServerQuery &)> g_queryCb;
// True while the UI runs inside an engine call on its thread: the GUI pump, a question or an
// authentication prompt the engine asks. Nothing may call the engine then (engine::insideEngine).
thread_local bool g_uiInside = false;
thread_local std::string g_stallReason;             // see AskServerQuery: why a session given up on was lost
std::thread::id g_pumpThread;          // the UI thread (engine::setGuiPump)
std::thread::id g_queryThread;         // the thread that installed the query callback (the user's)
// Set when the user declined an engine question during an operation (No / Cancel to "already
// exists. Overwrite?"): the engine then skips the file without an error, which must not be reported
// as done. Reset by the operations that check it.
bool g_userDeclined = false;
thread_local bool exclusiveNaming = false;
struct UiInside
{
  bool Prev;
  UiInside() : Prev(g_uiInside) { g_uiInside = true; }
  ~UiInside() { g_uiInside = Prev; }
};
thread_local TTerminal * openingTerminal = nullptr;
thread_local bool g_connecting = false;
std::function<bool(const engine::PromptRequest &, std::vector<std::string> &)> g_promptCb;


// The engine's server-identity questions, told apart by their help keywords (HELP_UNKNOWN_KEY,
// HELP_DIFFERENT_KEY, HELP_VERIFY_CERTIFICATE in source/resource/HelpCore.h).
bool IsIdentityQuery(const TQueryParams * Params)
{
  if (Params == nullptr) return false;
  const std::string Keyword = ToU8(Params->HelpKeyword);
  return (Keyword == "message_host_key") || (Keyword == "message_security_breach") || (Keyword == "ftps");
}
std::string WithoutHotkey(const std::string & Label)
{
  std::string Result;
  for (size_t i = 0; i < Label.size(); i++)
  {
    if (Label[i] != '&') Result += Label[i];
    else if ((i + 1 < Label.size()) && (Label[i + 1] == '&')) { Result += '&'; i++; }
  }
  return Result;
}
// Asks the user a question of the engine: the buttons are the answers it offers, labelled with its
// aliases (WinSCP's "Accept", "Connect Once", "Update", "Add", "Reconnect"). The engine's "Copy Key"
// / "Paste Key" buttons of the identity questions (qaRetry / qaIgnore with a handler) are not
// offered. Without a user (Interactive false or no callback) an identity question is refused and a
// timed one is answered as WinSCP does when nobody answers (see NoUserTimedAnswer).
unsigned int NoUserTimedAnswer(unsigned int Answers, const TQueryParams * Params);
unsigned int AskServerQuery(const UnicodeString & Query, TStrings * MoreMessages, unsigned int Answers,
                            const TQueryParams * Params, TQueryType Type, bool Interactive)
{
  if (scheduledSync) {
    if (Answers & qaCancel) return qaCancel;
    if (Answers & qaAbort) return qaAbort;
    if (Answers & qaNo) return qaNo;
    throw Exception(L"Scheduled transfer requires attention");
  }
  const bool Identity = IsIdentityQuery(Params);
  const bool Timed = (Params != nullptr) && ((Params->Timeout > 0) || (Params->TimerEvent != nullptr));
  if (!Interactive || (!workerLogin && !g_queryCb))
  {
    if (Identity && (Answers & qaCancel))
    {
      LogLine("  server identity not verified and no user to ask: refused");
      return qaCancel;
    }
    if (Timed) return NoUserTimedAnswer(Answers, Params);
    return (Answers & qaYes) ? qaYes : ((Answers & qaOK) ? qaOK : Answers);
  }
  engine::ServerQuery Q;
  Q.kind = (Type == qtError) ? engine::ServerQuery::Error : (Type == qtInformation) ? engine::ServerQuery::Information
         : (Type == qtConfirmation) ? engine::ServerQuery::Confirmation : engine::ServerQuery::Warning;
  Q.identity = Identity;
  Q.changed = Identity && (ToU8(Params->HelpKeyword) == "message_security_breach");
  std::string Text = ToU8(Query);
  for (int i = 0; (MoreMessages != nullptr) && (i < MoreMessages->Count); i++)
    Text += (Text.empty() ? "" : "\n") + ToU8(MoreMessages->Strings[i]);
  // "**main instruction**\n\nthe rest" (MainInstructions())
  if ((Text.size() > 4) && (Text.compare(0, 2, "**") == 0))
  {
    const size_t End = Text.find("**", 2);
    if (End != std::string::npos)
    {
      Q.mainInstruction = Text.substr(2, End - 2);
      Text = Text.substr(End + 2);
      while (!Text.empty() && ((Text[0] == '\n') || (Text[0] == '\r'))) Text.erase(0, 1);
    }
  }
  else if (Type == qtError)   // an error's first line is its main instruction
  {
    const size_t Nl = Text.find('\n');
    Q.mainInstruction = Text.substr(0, Nl);
    Text = (Nl == std::string::npos) ? std::string() : Text.substr(Nl + 1);
  }
  Q.message = Text;
  struct TButton { unsigned int Answer; const char * Label; };
  static const TButton IdentityOrder[] = { { qaYes, "Yes" }, { qaNo, "No" }, { qaOK, "OK" }, { qaCancel, "Cancel" } };
  static const TButton Order[] = { { qaRetry, "Retry" }, { qaYes, "Yes" }, { qaNo, "No" }, { qaOK, "OK" },
                                   { qaSkip, "Skip" }, { qaAbort, "Abort" }, { qaCancel, "Cancel" } };
  std::vector<unsigned int> Map;
  for (const TButton & B : (Identity ? std::vector<TButton>(std::begin(IdentityOrder), std::end(IdentityOrder))
                                     : std::vector<TButton>(std::begin(Order), std::end(Order))))
  {
    if ((Answers & B.Answer) == 0) continue;
    std::string Label = B.Label;
    for (unsigned int i = 0; (Params != nullptr) && (i < Params->AliasesCount); i++)
      if ((Params->Aliases[i].Button == B.Answer) && !Params->Aliases[i].Alias.IsEmpty())
        Label = ToU8(Params->Aliases[i].Alias);
    if ((B.Answer == qaCancel) || ((B.Answer == qaAbort) && !(Answers & qaCancel))) Q.cancelIndex = (int)Map.size();
    if (Timed && (Params->Timeout > 0) && (B.Answer == Params->TimeoutAnswer)) Q.timeoutIndex = (int)Map.size();
    Q.buttons.push_back(WithoutHotkey(Label));
    Map.push_back(B.Answer);
  }
  unsigned int Polled = 0;
  if (Timed)
  {
    if (Q.timeoutIndex >= 0) Q.timeoutMs = (int)Params->Timeout;
    if (Params->TimerEvent != nullptr)
    {
      Q.pollMs = (Params->Timer > 0) ? (int)Params->Timer : 500;
      Q.poll = [Params, &Polled]() -> bool { unsigned int R = 0; Params->TimerEvent(R); if (R != 0) { Polled = R; return true; } return false; };
    }
  }
  int Chosen;
  {
    UiInside Inside;
    Chosen = workerLogin ? workerLogin->query(Q) : g_queryCb(Q);
  }
  if (Chosen == -2 && Polled != 0)
  {
    LogLine("  query answered by itself");
    return Polled;
  }
  // The countdown ran out: what WinSCP's dialog returns then is TimeoutResponse, not the button
  // (for "Host is not communicating" qaNo - the engine's timeout error - where the Abort button
  // would read "Terminated by user")
  if ((Chosen == -3) && (Params != nullptr))
  {
    LogLine("  query timed out");
    return (Params->TimeoutResponse != 0) ? Params->TimeoutResponse : Params->TimeoutAnswer;
  }
  const unsigned int Answer = ((Chosen >= 0) && (Chosen < (int)Map.size())) ? Map[Chosen]
                            : ((Answers & qaCancel) ? qaCancel : (Answers & qaAbort) ? qaAbort : Map.empty() ? 0 : Map.back());
  // Giving up on a host that stopped communicating ends the session with the engine's "Terminated
  // by user": the reason worth showing is the silence
  if ((Answer == qaAbort) && (Params != nullptr) && (ToU8(Params->HelpKeyword) == "message_host_is_not_communicating"))
    g_stallReason = Q.mainInstruction.substr(0, Q.mainInstruction.find('\n'));
  LogLine("  query answered: " + ((Chosen >= 0) && (Chosen < (int)Q.buttons.size()) ? Q.buttons[Chosen] : std::string("(closed)")));
  return Answer;
}
// A timed question with no user to answer it (a transfer on a worker thread): what WinSCP's dialog
// does when nobody touches it - wait for its timeout (watching the timer event, e.g. data that
// arrives after all) and give the timeout answer. The automatic reconnect of a transfer
// (Configuration->SessionReopenAuto, the "Reconnect" countdown) is limited: after
// SessionReopenTimeout - or 2 minutes when that is 0 ("unlimited", which suits a user watching,
// not an unattended transfer that would otherwise retry for ever) - it gives up.
unsigned int NoUserTimedAnswer(unsigned int Answers, const TQueryParams * Params)
{
  const unsigned int GiveUp = (Answers & qaAbort) ? qaAbort : (Answers & qaCancel) ? qaCancel : qaNo;
  if (Params->Timeout == 0 || (queueWorker && Params->TimeoutAnswer == qaRetry)) return GiveUp;
  if (Params->TimeoutAnswer == qaRetry)
  {
    thread_local std::chrono::steady_clock::time_point First, Last;
    const auto Now = std::chrono::steady_clock::now();
    if ((First == std::chrono::steady_clock::time_point()) || ((Now - Last) > std::chrono::minutes(5))) First = Now;
    Last = Now;
    const int Limit = (Configuration->SessionReopenTimeout > 0) ? Configuration->SessionReopenTimeout : 120000;
    if (std::chrono::duration_cast<std::chrono::milliseconds>(Now - First).count() > Limit)
    {
      LogLine("  reconnecting for too long without a user: given up");
      return GiveUp;
    }
  }
  const auto Until = std::chrono::steady_clock::now() + std::chrono::milliseconds(Params->Timeout);
  const unsigned int Step = (Params->Timer > 0) ? Params->Timer : 100;
  while (std::chrono::steady_clock::now() < Until)
  {
    std::this_thread::sleep_for(std::chrono::milliseconds(Step));
    if (Params->TimerEvent != nullptr)
    {
      unsigned int R = 0;
      Params->TimerEvent(R);
      if (R != 0) return R;
    }
  }
  LogLine("  timed query: no user, answered by its timeout");
  // as WinSCP's dialog when its time runs out (ConsoleRunner / InitiateDialogTimeout)
  return (Params->TimeoutResponse != 0) ? Params->TimeoutResponse : Params->TimeoutAnswer;
}
// The host key (and certificate) the user verified for a session, so that the connections opened
// for it without a user - parallel transfers, reconnects - accept exactly that server and no other
// (WinSCP: TTerminal::FillSessionDataForCode). Matters for "Connect Once", whose key is not cached.
void PinVerifiedKeys(TSessionData * Data, const ConnParams & Params)
{
  if (!Params.hostKey.IsEmpty()) Data->HostKey = Params.hostKey;
  if (!Params.tunnelHostKey.IsEmpty()) Data->TunnelHostKey = Params.tunnelHostKey;
}
void RememberVerifiedKeys(TTerminal * Terminal, ConnParams & Params)
{
  std::unique_ptr<TSessionData> Verified(new TSessionData(L""));
  Terminal->FillSessionDataForCode(Verified.get());
  Params.hostKey = Verified->HostKey;
  Params.tunnelHostKey = Verified->TunnelHostKey;
  // ... and for the engine's own reconnect of this session (TTerminal::Reopen, "Reconnect")
  PinVerifiedKeys(Terminal->SessionData, Params);
}

// Serializes ALL engine access. The engine + single TTerminal are not thread-safe; the GUI runs
// transfers on a worker thread, so every public entry point takes this (recursive: some call each
// other, e.g. upload -> remoteConnected). Defensive — the GUI also gates remote UI actions while a
// transfer batch runs, but this guarantees no concurrent engine use even if a gate is missed.
std::recursive_mutex g_engineMutex;

// The GUI's pump (engine::setGuiPump): called through ::ProcessGUI() while the engine waits on the UI
// thread, so the windows repaint and the Connecting window's Cancel works. Whatever runs in the pump
// must not call the engine (it is in the middle of something): a call that does is logged as
// "REENTRANT" (the tests look for it) - the GUI defers such work while engine::insideEngine().
std::function<void()> g_pumpCb;
long g_pumpCount = 0;                // for the tests: the pump really runs while the engine waits
std::atomic<bool> g_cancelConnect(false);
thread_local bool g_connectCancelled = false;
std::function<void(const std::string &)> g_informationCb;   // connect steps, UI thread, while g_connecting
struct ReentryCheck
{
  explicit ReentryCheck(const char * Function)
  {
    if (g_uiInside && (std::this_thread::get_id() == g_pumpThread))
      LogLine(std::string("REENTRANT engine call during the GUI pump: ") + Function);
  }
};
#define ENGINE_LOCK std::lock_guard<std::recursive_mutex> _elk(g_engineMutex); ReentryCheck _erc(__func__)

void GuiPump()
{
  if (workerLogin && openingTerminal && !g_connectCancelled && workerLogin->cancelled())
  {
    g_connectCancelled = true;
    openingTerminal->FatalAbort();
  }
  if (!g_pumpCb || g_uiInside || (std::this_thread::get_id() != g_pumpThread)) return;
  ++g_pumpCount;
  {
    UiInside Inside;
    try { g_pumpCb(); } catch (...) {}
  }
  // Cancel of the Connecting window: abort the session being opened, as WinSCP's
  // TTerminalThread::CheckCancel does (FatalAbort throws out of the engine's wait).
  if (g_connecting && g_cancelConnect.exchange(false))
  {
    g_connectCancelled = true;
    LogLine("  connect: cancelled by the user");
    if (openingTerminal) openingTerminal->FatalAbort();
  }
}

void EnsureEngineInited()
{
  if (g_engineInited) return;
  registerRcloneFileSystem([](const char *s){ return std::string(s); });
  ApplicationLog = new TApplicationLog();          // AppLog macro derefs this unguarded
  Configuration = new BridgeConfiguration();
  // Keep the engine's INI (cached host keys, ...) in the per-user config directory. Left to itself
  // the engine prefers "<executable>.ini" whenever the program directory is writable - i.e. inside
  // the .app bundle (breaking its code-signature seal) or next to the AppImage.
  {
    UnicodeString IniName = L"winscp-qt.ini";
    UnicodeString IniPath = IncludeTrailingBackslash(GetShellFolderPath(CSIDL_APPDATA)) + IniName;
    UnicodeString LegacyPath = ChangeFileExt(ParamStr(0), L".ini");   // where earlier builds may have put it
    std::error_code ec;
    // WINSCP_INI=<path>: a private engine INI (test runs: keeps the host keys / certificates of
    // throw-away test servers out of the user's real cache, and makes "first connection" repeatable).
    const char * iniOverride = getenv("WINSCP_INI");
    if (iniOverride != nullptr && *iniOverride != 0) IniPath = FromU8(iniOverride);
    else if (!FileExists(IniPath) && FileExists(LegacyPath))
      std::filesystem::copy_file(ToU8(LegacyPath), ToU8(IniPath), ec);
    Configuration->SetExplicitIniFileStorageName(IniPath);
  }
  Configuration->Default();
  // Test runs: FREESCP_TUNNEL_PORTS=<low>-<high> makes the ports for tunnels scarce, so that tunnels opened at
  // the same time collide if they can.
  if (const char * ports = getenv("FREESCP_TUNNEL_PORTS"))
  {
    int low = 0, high = 0;
    if (sscanf(ports, "%d-%d", &low, &high) == 2 && low > 1024 && high >= low && high < 65536)
    { Configuration->TunnelLocalPortNumberLow = low; Configuration->TunnelLocalPortNumberHigh = high; }
  }
  // CoreInitialize normally creates this; TSessionData::CreateTunnelData reads
  // StoredSessions->DefaultSettings, so an SSH tunnel dereferenced NULL without it.
  if (StoredSessions == nullptr) StoredSessions = new TStoredSessionList();
  PuttyInitialize();
  NeonInitialize();    // ne_sock_init; needed for WebDAV (no-op cost otherwise)
  g_engineInited = true;
}

// Flatten an engine exception (incl. ExtException MoreMessages chain) to a UTF-8 string.
std::string ExceptionToU8(Exception & E)
{
  // the "**main instruction**" markup WinSCP's message dialogs render in bold is removed
  UnicodeString msg = RemoveMainInstructionsTag(E.Message);
  ExtException * Ext = dynamic_cast<ExtException *>(&E);
  if ((Ext != nullptr) && (Ext->MoreMessages != nullptr))
    for (int i = 0; i < Ext->MoreMessages->Count; i++)
      msg += UnicodeString(L"\n") + RemoveMainInstructionsTag(Ext->MoreMessages->Strings[i]);
  return std::string(UTF8String(msg).c_str());
}

// TDateTime (days, local time) -> whole seconds; both panels' timestamps go through this, so they
// compare directly.
std::int64_t SecondsOf(const TDateTime & dt)
{
  return (std::int64_t)std::llround(dt.Val() * 86400.0);
}

void RemoveTempKeys(std::vector<std::string> & temps)
{
  for (const std::string & t : temps) ::remove(t.c_str());   // never leave a converted key on disk
  temps.clear();
}

// PuTTY's authentication only reads .ppk private keys; OpenSSH / ssh.com keys are converted to a
// temporary .ppk (private to the user, removed after the connect). Returns the file to hand to the
// engine; `passphrase` is cleared when the converted copy needs none. Throws on a bad passphrase.
UnicodeString PrepareKey(const std::string & keyFile, UnicodeString & passphrase, std::vector<std::string> & temps)
{
  UnicodeString kf = FromU8(keyFile);
  TKeyType kt = KeyType(kf);
  if (kt == ktOpenSSHPEM || kt == ktOpenSSHNew || kt == ktSSHCom)
  {
    TPrivateKey * pk = LoadKey(kt, kf, passphrase);
    char tmpl[] = "/tmp/.freescp-key-XXXXXX";
    int fd = mkstemp(tmpl);                    // created 0600
    if (fd >= 0) close(fd);
    temps.push_back(tmpl);
    try { SaveKey(ktSSH2, FromU8(tmpl), UnicodeString(), pk); }
    catch (...) { FreeKey(pk); throw; }
    FreeKey(pk);
    ::chmod(tmpl, 0600);
    passphrase = UnicodeString();
    return FromU8(tmpl);
  }
  return kf;
}

// Session settings shared by the primary connection and the parallel-transfer connections.
// Exact, case-insensitive names only. No DNS lookups or implicit suffix matches.
bool directTarget(const engine::ConnectOptions &o)
{
  const auto &host=o.tunnel ? o.tunnelHost : o.host;
  const auto &list=o.proxyExceptions;
  size_t start=0;
  while ((start=list.find_first_not_of(",; \t\r\n",start))!=std::string::npos) {
    const auto end=list.find_first_of(",; \t\r\n",start);
    const auto entry=list.substr(start,end-start);
    if (host.size()==entry.size() && !strncasecmp(host.data(),entry.data(),host.size())) return true;
    start=end;
  }
  return false;
}

void ConfigureSessionData(TSessionData * d, const engine::ConnectOptions & o, std::vector<std::string> & temps,jumpRoute::Files &chain)
{
  using engine::Protocol;
  d->Default();
  d->HostName = FromU8(o.host);
  d->PortNumber = o.port;
  d->UserName = FromU8(o.user);
  switch (o.protocol)
  {
    case Protocol::Scp:    d->FSProtocol = fsSCPonly; break;
    case Protocol::WebDav: d->FSProtocol = fsWebDAV;
                           d->Ftps = o.tls ? ftpsImplicit : ftpsNone; break;
    case Protocol::Rclone: d->FSProtocol = fsRclone; d->PortNumber = 0; break;
    case Protocol::S3:     d->FSProtocol = fsS3;
                           d->Ftps = o.tls ? ftpsImplicit : ftpsNone;
                           if (!engine::validS3Options(o))
                             throw Exception(UnicodeString(L"Invalid S3 endpoint, port, region, addressing or token."));
                           d->S3UrlStyle=o.s3Virtual ? s3usVirtualHost : s3usPath;
                           d->S3DefaultRegion=FromU8(o.s3Region);
                           d->S3SessionToken=FromU8(o.s3Token);
                           break;
    case Protocol::Ftp:    d->FSProtocol = fsFTP;
                           d->Ftps = !o.tls ? ftpsNone : (o.ftpExplicitTls ? ftpsExplicitTls : ftpsImplicit);
                           d->FtpPasvMode = o.ftpPassive; break;
    default:               d->FSProtocol = fsSFTPonly; break;
  }
  if (o.encryptFiles) {
    if (o.protocol!=Protocol::Sftp || !engine::validFileKey(o.fileKey))
      throw Exception(L"SFTP file encryption requires a 64-digit hexadecimal key.");
    d->FSProtocol=fsSFTPonly;
    d->EncryptKey=FromU8(o.fileKey);
    d->UsePosixRename=false;
  }
  // Leave conversion to the protocol parsers. FileZilla excludes UTC
  // timestamps from the correction and SCP adjusts its textual listing.
  if (o.protocol == Protocol::Scp || o.protocol == Protocol::Ftp) {
    d->TimeDifferenceAuto = o.protocol == Protocol::Ftp && o.detectServerOffset;
    d->TimeDifference = TDateTime(std::clamp(o.serverOffsetMinutes, -1439, 1439) / 1440.0);
  }
  if (o.protocol == Protocol::Scp || o.protocol == Protocol::Sftp)
    d->DSTMode = o.adjustDst ? dstmUnix : dstmWin;
  d->Timeout = std::max(5, std::min(6000, o.timeout));
  d->PingType = (o.pingType == 1) ? ptNullPacket : (o.pingType == 2) ? ptDummyCommand : ptOff;
  d->PingInterval = std::max(1, std::min(3600, o.pingInterval));
  d->FtpPingType = (o.ftpPingType == 0) ? fptOff : (o.ftpPingType == 2) ? fptDirectoryListing : fptDummyCommand;
  d->FtpPingInterval = std::max(1, std::min(3600, o.ftpPingInterval));
  const bool ssh = (o.protocol == Protocol::Sftp || o.protocol == Protocol::Scp);
  d->AuthGSSAPI = ssh && o.kerberos;
  d->AuthGSSAPIKEX = false;
  d->GSSAPIFwdTGT = false;
  d->TryAgent = o.useAgent;     // the tunnel's session takes it from here (TSessionData::CreateTunnelData)
  d->AgentFwd = ssh && o.forwardAgent && !o.tunnel;
  if (ssh && o.useAgent && !o.agentIdentity.empty())
  {
    std::vector<engine::AgentKey> keys;
    if (!engine::agentKeys(keys))
      throw Exception(UnicodeString(L"SSH agent unavailable. Check Authentication or cancel."));
    const auto it = std::find_if(keys.begin(),keys.end(),[&](const auto &key){ return key.identity==o.agentIdentity; });
    if (it==keys.end())
      throw Exception(UnicodeString(L"Selected SSH agent key unavailable. Choose a key in Authentication or cancel."));
    // Reuse PuTTY's public-file filter. Only data returned by the agent goes into the file.
    const auto line=it->type+" "+it->identity+"\n";
    char path[]="/tmp/.freescp-agent-XXXXXX";
    const int fd=mkstemp(path);
    if (fd<0) throw Exception(UnicodeString(L"Cannot prepare agent key"));
    temps.push_back(path);
    const auto written=write(fd,line.data(),line.size());
    if (close(fd)!=0 || written!=static_cast<ssize_t>(line.size()))
      throw Exception(UnicodeString(L"Cannot write agent public key"));
    d->PublicKeyFile=FromU8(path);
  }
  else if (ssh && !o.keyFile.empty())   // public-key auth: the password field is the key passphrase
  {
    UnicodeString passphrase = FromU8(o.password);
    d->PublicKeyFile = PrepareKey(o.keyFile, passphrase, temps);
    d->Passphrase = passphrase;
  }
  else
  {
    d->Password = FromU8(o.password);
  }
  if (o.tunnel && !o.tunnelHost.empty())
  {
    d->Tunnel = true;
    d->TunnelHostName = FromU8(o.tunnelHost);
    d->TunnelPortNumber = o.tunnelPort;
    d->TunnelUserName = FromU8(o.tunnelUser);
    if (!o.tunnelKeyFile.empty())
    {
      UnicodeString passphrase = FromU8(o.tunnelPassword);
      d->TunnelPublicKeyFile = PrepareKey(o.tunnelKeyFile, passphrase, temps);
      d->TunnelPassphrase = passphrase;
    }
    else
    {
      d->TunnelPassword = FromU8(o.tunnelPassword);
    }
  }
  if (!o.jumps.empty()) {
    auto problem=chain.prepare(o);
    if (!problem.empty()) throw Exception(FromU8(problem));
    d->ProxyMethod=pmCmd;
    d->ProxyLocalhost=true;
    d->ProxyDNS=asOn;
    d->ProxyLocalCommand=FromU8(chain.program());
  }
  if (o.proxyMethod!=0)
  {
    if (o.proxyMethod<0 || o.proxyMethod>5 || (o.proxyMethod>=4 && (!ssh || o.tunnel)))
      throw Exception(UnicodeString(L"Unsupported proxy configuration. Select a supported proxy."));
    if (o.proxyMethod==5 && (!o.proxyProgramApproved || o.proxyProgram.empty() ||
        o.proxyProgram.front()!='/' || o.proxyProgram.find('\0')!=std::string::npos))
      throw Exception(UnicodeString(L"Choose and approve the local proxy program in Advanced settings."));
    if (o.proxyMethod!=5 && (o.proxyHost.empty() || o.proxyPort<1 || o.proxyPort>65535))
      throw Exception(UnicodeString(L"Invalid proxy address or port."));
    if (o.proxyMethod>=4 && (o.host.find_first_of("\r\n")!=std::string::npos ||
        o.host.find('\0')!=std::string::npos || (o.proxyMethod==4 && o.host.find_first_of(" \t")!=std::string::npos)))
      throw Exception(UnicodeString(L"Invalid proxy target name."));
    if (!engine::proxyBypassed(o)) {
      static const TProxyMethod methods[]={pmNone,pmSocks4,pmSocks5,pmHTTP,pmTelnet,pmCmd};
      d->ProxyMethod=methods[o.proxyMethod];
      d->ProxyLocalhost=o.proxyLocalhost;
      d->ProxyHost=FromU8(o.proxyHost);
      d->ProxyPort=o.proxyPort;
      if (o.proxyMethod<=3) {
        d->ProxyUsername=FromU8(o.proxyUser);
        d->ProxyPassword=FromU8(o.proxyPassword);
      } else {
        d->ProxyDNS=asOn;
        if (o.proxyMethod==5) d->ProxyLocalCommand=FromU8(o.proxyProgram);
        else d->ProxyTelnetCommand=L"connect %host %port\\n";
      }
    }
  }
  if (o.serverCrLf) d->EOLType = eolCRLF;
  if (o.utf8Names == 1) d->NotUtf = asOff;        // "UTF-8 encoding for filenames: On"
  else if (o.utf8Names == 2) d->NotUtf = asOn;    // Off
  d->FingerprintScan = false;
  // Always read fresh listings: with the cache on, a panel refresh after an upload/op could show a
  // stale directory (the uploaded file appeared missing). The GUI re-lists on every navigate anyway.
  d->CacheDirectories = false;
  d->CacheDirectoryChanges = false;
}

//--- transfer settings -> TCopyParamType ---
std::mutex g_xferMtx;
engine::TransferSettings g_xfer;

// File names are transferred as they are. The engine's default replaces the characters Windows
// forbids in local names (? * : " < > |) by %XX on download and decodes %XX on upload; none of
// that applies to a Unix file system ("what?.txt" arrived as "what%3F.txt", and a local "a%20b"
// would have been uploaded as "a b").
void UnixFileNames(TCopyParamType & cp)
{
  cp.InvalidCharsReplacement = NoReplacement;
}

void FillCopyParam(TCopyParamType & cp, const engine::TransferSettings * settings = nullptr)
{
  const auto x = settings ? *settings : engine::transferSettings();
  cp.Default();
  UnixFileNames(cp);
  cp.TransferMode = (x.mode == 1) ? tmAscii : (x.mode == 2) ? tmAutomatic : tmBinary;
  if (!x.textMask.empty()) cp.AsciiFileMask.Masks = FromU8(x.textMask);
  cp.PreserveTime = x.preserveTime;
  cp.PreserveRights = x.setRights;
  if (x.setRights)
  {
    try { cp.Rights.Octal = FromU8(x.rightsOctal); } catch (...) { cp.PreserveRights = false; }
  }
  if (x.reportFile) cp.ReportFile=[sink=x.reportFile](const UnicodeString &file,__int64 bytes) {
    sink(ToU8(file),bytes);
  };
  cp.FileNameCase = (x.fileNameCase == 1) ? ncUpperCase : (x.fileNameCase == 2) ? ncLowerCase : ncNoChange;
  if (!x.targetName.empty()) {
    cp.FileMask = FromU8(x.targetName);
    cp.LiteralTarget=x.namePolicy && x.nameReplacement>=2;
    cp.FileNameCase = ncNoChange;
  }
  cp.ResumeSupport = (x.resume == 0) ? rsOn : (x.resume == 2) ? rsOff : rsSmart;
  cp.ResumeThreshold = (x.resumeThresholdKB > 0 ? x.resumeThresholdKB : 0) * 1024;
  cp.CPSLimit = queueRate ? queueRate->load() : (x.speedLimitKB > 0) ? static_cast<unsigned long>(x.speedLimitKB) * 1024UL : 0;
  if (!x.fileMask.empty())
  {
    try { cp.IncludeFileMask.Masks = FromU8(x.fileMask); } catch (...) { cp.IncludeFileMask.Masks = UnicodeString(); }
  }
  cp.NewerOnly = x.newerOnly;
  cp.ExcludeHiddenFiles = x.excludeHidden;
}

// The terminal owns the tunnel state. Prompt text is supplied by the peer.
struct TunnelState : TTerminal {
  static bool opening(const TTerminal *terminal) {
    return terminal && terminal->*(&TunnelState::FTunnelOpening);
  }
};

bool credentialMatches(const engine::ConnectOptions &o, bool tunnel, TPromptKind kind)
{
  if (tunnel && (!o.tunnel || o.tunnelHost.empty())) return false;
  const bool key=!(tunnel?o.tunnelKeyFile:o.keyFile).empty();
  return kind==(key?pkPassphrase:pkPassword);
}

bool storedAnswer(const engine::ConnectOptions &o,TTerminal *terminal,TPromptKind kind,
                  TStrings *prompts,TStrings *results,int &attempts)
{
  if (!terminal || kind==pkProxyAuth) return false;
  if (!results || !results->Count) return true;
  const bool tunnel=TunnelState::opening(terminal);
  if (results->Count!=1 || !prompts || prompts->Count!=1 ||
      (reinterpret_cast<intptr_t>(prompts->Objects[0]) & pupEcho) ||
      !credentialMatches(o,tunnel,kind) || ++attempts>3) return false;
  const auto &value=tunnel?o.tunnelPassword:o.password;
  if (value.empty()) return false;
  results->Strings[0]=FromU8(value);
  return true;
}

void forgetAnswers(TStrings *prompts) {
  for (int i=0;prompts && i<prompts->Count;++i)
    prompts->Objects[i]=reinterpret_cast<TObject*>(reinterpret_cast<intptr_t>(prompts->Objects[i]) & ~intptr_t(pupRemember));
}

} // namespace

std::string winscp_local_key(const std::string &, bool);
namespace engine {

std::string banner()
{
  return "WinSCP — native port (engine RTL + platform layer; local FS via ported FindFirst)";
}

void setApplicationLog(std::function<void(const std::string &)> sink) {
  std::lock_guard<std::mutex> lk(g_logMtx);
  applicationLog=std::move(sink);
}
void logLine(const std::string & msg) { LogLine(msg); }
std::string logPath() { return DiagnosticsLogPath(); }
void installCrashHandler(int fd)
{
  crashDescriptor.store(fd);
  for (int sig : { SIGSEGV, SIGABRT, SIGBUS, SIGILL })
    signal(sig,fd<0?SIG_DFL:CrashHandler);
}

std::string homeDir()
{
  UnicodeString h = GetEnvironmentVariable(UnicodeString(L"HOME"));
  return ToU8(h.IsEmpty() ? UnicodeString(L"/") : h);
}

// Use the same storage and lock as TSecureShell. Never write a UI snapshot
// back over keys which a connection has changed while the dialog was open.
bool hostEntries(std::vector<HostEntry> &entries)
{
  ENGINE_LOCK;
  entries.clear();
  try {
    EnsureEngineInited();
    TGuard guard(PuttyStorageSection.get());
    std::unique_ptr<THierarchicalStorage> storage(Configuration->CreateConfigStorage());
    storage->AccessMode=smRead;
    if (!storage->OpenSubKey(Configuration->SshHostKeysSubKey,false)) return true;
    TStringList names;
    storage->GetValueNames(&names);
    for (int i=0;i<names.Count;++i) {
      UnicodeString name=names.Strings[i];
      entries.push_back({ToU8(name),ToU8(storage->ReadStringRaw(name,UnicodeString()))});
    }
    storage->CloseSubKey();
    return true;
  } catch (...) { entries.clear(); return false; }
}

bool updateHostEntry(const HostEntry &expected,const std::string &newValue)
{
  ENGINE_LOCK;
  try {
    EnsureEngineInited();
    TGuard guard(PuttyStorageSection.get());
    std::unique_ptr<THierarchicalStorage> storage(Configuration->CreateConfigStorage());
    storage->AccessMode=smReadWrite;
    storage->Explicit=true;
    if (!storage->OpenSubKey(Configuration->SshHostKeysSubKey,false)) return false;
    const auto name=FromU8(expected.name);
    if (expected.value.empty() || ToU8(storage->ReadStringRaw(name,UnicodeString()))!=expected.value)
      return false;
    if (newValue.empty()) {
      if (!storage->DeleteValue(name)) return false;
    } else storage->WriteStringRaw(name,FromU8(newValue));
    storage->CloseSubKey();
    storage->Flush();
    return true;
  } catch (...) { return false; }
}

std::string hostKeyFromOpenSSH(const std::string &line)
{
  ENGINE_LOCK;
  try {
    EnsureEngineInited();
    const ssh_keyalg *alg=nullptr;
    return ToU8(ParseOpenSshPubLine(FromU8(line),alg));
  } catch (...) { return {}; }
}

//--- SSH agent (native/putty/src/uxagent.c) ---
void setAgentSocket(const std::string & path)
{
  std::string p = path;
  while (!p.empty() && (p.back() == ' ' || p.back() == '\t')) p.pop_back();
  while (!p.empty() && (p.front() == ' ' || p.front() == '\t')) p.erase(0, 1);
  if (p == "~") p = homeDir();
  else if (p.compare(0, 2, "~/") == 0) p = homeDir() + p.substr(1);
  winscp_agent_set_socket(p.c_str());
  LogLine("ssh-agent socket setting: " + (p.empty() ? std::string("(SSH_AUTH_SOCK)") : p));
}

std::string agentSocket()
{
  char * p = winscp_agent_socket();
  std::string r = (p != nullptr) ? p : "";
  free(p);
  return r;
}

bool agentAvailable() { return agent_exists(); }

std::string generateFileKey()
{
  ENGINE_LOCK;
  EnsureEngineInited();
  return ToU8(BytesToHex(GenerateEncryptKey(),false));
}

bool validFileKey(const std::string &key)
{
  return key.size()==64 && key.find_first_not_of("0123456789abcdefABCDEF")==std::string::npos;
}

bool validS3Options(const ConnectOptions &o)
{
  if (o.protocol!=Protocol::S3) return true;
  const auto &region=o.s3Region;
  if (o.host.empty() || o.host.size()>253 || o.port<1 || o.port>65535 ||
      o.host.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-_")!=std::string::npos ||
      o.host.front()=='.' || o.host.back()=='.' || o.host.find("..")!=std::string::npos ||
      region.empty() || region.size()>32 || region.front()=='-' || region.back()=='-' ||
      region.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-")!=std::string::npos) return false;
  if (o.s3Virtual && (o.tunnel || o.host.find_first_not_of("0123456789.")==std::string::npos)) return false;
  return o.s3Token.size()<=6144 && std::all_of(o.s3Token.begin(),o.s3Token.end(),
    [](unsigned char c){ return c>32 && c<127; });
}

bool proxyBypassed(const ConnectOptions &o)
{
  if (directTarget(o)) return true;
  const auto &target=o.tunnel ? o.tunnelHost : o.host;
  return !o.proxyLocalhost && (o.tunnel || o.protocol==Protocol::Sftp || o.protocol==Protocol::Scp) &&
         (target=="localhost" || target=="127.0.0.1" || target=="::1");
}

#ifdef FREESCP_GSSAPI
extern "C" bool freescp_has_gssapi();
#endif
bool kerberosAvailable()
{
#ifdef FREESCP_GSSAPI
  static const bool available = freescp_has_gssapi();
  return available;
#else
  return false;
#endif
}

bool agentKeys(std::vector<AgentKey> &keys)
{
  keys.clear();
  if (winscp_agent_keys(&keys, [](void *ctx, const char *type, const char *id, const void *comment, size_t len) {
    static_cast<std::vector<AgentKey> *>(ctx)->push_back({type,id,std::string(static_cast<const char *>(comment),len)});
  })) return true;
  keys.clear();
  return false;
}

std::string parentDir(const std::string & utf8Path)
{
  UnicodeString p = ExcludeTrailingBackslash(FromU8(utf8Path));
  int slash = p.LastDelimiter(UnicodeString(L"/"));
  if (slash <= 1) return "/";
  return ToU8(p.SubString(1, slash - 1));
}

std::string joinPath(const std::string & dir, const std::string & name)
{
  return ToU8(IncludeTrailingBackslash(FromU8(dir)) + FromU8(name));
}

std::string formatSize(std::int64_t bytes)
{
  const char * unit[] = { "B", "KiB", "MiB", "GiB", "TiB" };
  double v = static_cast<double>(bytes); int u = 0;
  while (v >= 1024.0 && u < 4) { v /= 1024.0; ++u; }
  char buf[48];
  std::snprintf(buf, sizeof(buf), (u == 0 ? "%.0f %s" : "%.1f %s"), v, unit[u]);
  return buf;
}

static std::string guardedChild(const std::string &dir,const std::string &name) {
  if (dir.empty() || name.empty()) return {};
  return dir+(dir.back()!='/'?"/":"")+name;
}
static std::string guardedRemote(const std::string &name) {
  return !name.empty() && name.front()=='/' ? name : guardedChild(remoteCurrentDir(),name);
}
static std::string transferTarget(const std::string &source,const std::string &dir,const TransferSettings *settings) {
  const auto name=settings && !settings->targetName.empty()?settings->targetName:source.substr(source.rfind('/')+1);
  return guardedChild(dir,name);
}
bool sameLocalEntry(const std::string & a, const std::string & b)
{
  struct stat x, y;
  // (not what links point to; and two hard links are two entries of one file)
  return ::lstat(a.c_str(), &x) == 0 && ::lstat(b.c_str(), &y) == 0 && x.st_dev == y.st_dev && x.st_ino == y.st_ino && winscp_local_key(a, true) == winscp_local_key(b, true);
}
int renameToNew(const std::string & from, const std::string & to)
{
  if (!sameLocalEntry(from, to))
  {
#ifdef __APPLE__
    if (::renamex_np(from.c_str(), to.c_str(), RENAME_EXCL) == 0) return 0;
#elif defined(RENAME_NOREPLACE)
    if (::renameat2(AT_FDCWD, from.c_str(), AT_FDCWD, to.c_str(), RENAME_NOREPLACE) == 0) return 0;
#else
    return ENOTSUP;
#endif
    return errno;
  }
  return ::rename(from.c_str(), to.c_str()) == 0 ? 0 : errno;
}
bool insideSource(const std::string & file, const std::string & dir)
{
  namespace fs = std::filesystem; std::error_code ec;
  struct stat here, target, up;
  std::string bare = file; while (bare.size() > 1 && bare.back() == '/') bare.pop_back();
  if (::stat(dir.c_str(), &target) != 0 || ::lstat(bare.c_str(), &here) != 0) return false;
  if (!S_ISDIR(here.st_mode)) return false;
  for (fs::path p = fs::canonical(dir, ec); !ec && !p.empty(); p = p.parent_path())
  {
    if (::stat(p.c_str(), &up) == 0 && up.st_dev == here.st_dev && up.st_ino == here.st_ino) return true;
    if (p == p.root_path()) break;
  }
  return false;
}
bool copyFile(const std::string & srcUtf8, const std::string & dstUtf8)
{
  if (!writeGuard::allow(false,dstUtf8,nullptr) ||
      insideSource(srcUtf8, std::filesystem::path(dstUtf8).parent_path().string())) return false;
  namespace fs = std::filesystem;
  std::error_code ec;
  if (fs::exists(fs::symlink_status(dstUtf8, ec))) return false;
  fs::copy(srcUtf8, dstUtf8, fs::copy_options::recursive | fs::copy_options::copy_symlinks, ec);
  return !ec;
}

bool localMakeDir(const std::string & dirUtf8, const std::string & nameUtf8, std::string * error)
{
  if (!writeGuard::allow(false,guardedChild(dirUtf8,nameUtf8),error)) return false;
  std::error_code ec;
  bool ok = std::filesystem::create_directory(std::filesystem::path(dirUtf8) / nameUtf8, ec);
  if (!ok && error) *error = ec ? ec.message() : "already exists";
  return ok;
}

bool localDelete(const std::string & dirUtf8, const std::string & nameUtf8, std::string * error)
{
  if (!writeGuard::allow(false,guardedChild(dirUtf8,nameUtf8),error)) return false;
  std::error_code ec;
  std::filesystem::remove_all(std::filesystem::path(dirUtf8) / nameUtf8, ec);
  if (ec && error) *error = ec.message();
  return !ec;
}

bool localRename(const std::string & dirUtf8, const std::string & oldUtf8, const std::string & newUtf8,
                 std::string * error)
{
  if (!writeGuard::allow(false,guardedChild(dirUtf8,oldUtf8),error) ||
      !writeGuard::allow(false,guardedChild(dirUtf8,newUtf8),error)) return false;
  // Never replaces an existing entry (rename(2) would, silently - a file, or an empty directory):
  // as on Windows, where the local panel's rename fails when the name is taken. Renaming to another
  // letter case on a case-insensitive volume is the same entry, and allowed.
  namespace fs = std::filesystem;
  const fs::path from = fs::path(dirUtf8) / oldUtf8, to = fs::path(dirUtf8) / newUtf8;
  const int e = renameToNew(from.string(), to.string());
  if (e && error) *error = std::error_code(e, std::generic_category()).message();
  return e == 0;
}

std::vector<DirEntry> listLocalDir(const std::string & utf8Path)
{
  std::vector<DirEntry> result;
  UnicodeString path = IncludeTrailingBackslash(FromU8(utf8Path));

  if (FromU8(utf8Path) != UnicodeString(L"/"))
  {
    DirEntry up; up.name = ".."; up.isDir = true; up.isParent = true;
    result.push_back(up);
  }

  TSearchRec rec;
  if (FindFirst(path + UnicodeString(L"*"), faAnyFile, rec) == 0)
  {
    do
    {
      UnicodeString n = rec.Name;
      if (n == UnicodeString(L".") || n == UnicodeString(L"..")) continue;
      DirEntry e;
      e.name = ToU8(n);
      e.isDir = (rec.Attr & faDirectory) != 0;
      e.size = rec.Size;
      e.modified = ToU8(rec.TimeStamp.DateTimeString());
      e.mtimeSecs = SecondsOf(rec.TimeStamp);
      {
        std::error_code ec;
        const std::filesystem::path full = std::filesystem::path(utf8Path) / e.name;
        if (std::filesystem::is_symlink(std::filesystem::symlink_status(full, ec)))
        {
          e.isLink = true;
          const std::filesystem::path target = std::filesystem::read_symlink(full, ec);
          if (!ec) e.linkTarget = target.string();
        }
      }
      result.push_back(e);
    }
    while (FindNext(rec) == 0);
    FindClose(rec);
  }

  std::sort(result.begin() + (result.empty() ? 0 : (result[0].isParent ? 1 : 0)), result.end(),
            [](const DirEntry & a, const DirEntry & b) {
              if (a.isDir != b.isDir) return a.isDir > b.isDir;     // dirs first
              return a.name < b.name;
            });
  return result;
}

//--- remote session -----------------------------------------------------------
// The key for the system ssh client (Open Terminal). OpenSSH reads its own formats (and a .pub
// selecting an agent key) as they are; a .ppk is converted to a 0600 OpenSSH temporary file,
// encrypted with the same passphrase. A path with '%' is given as a temporary link.
TerminalKey terminalKeyFile(const std::string & keyFile, const std::string & passphrase)
{
  TerminalKey r;
  if (keyFile.empty()) return r;
  TKeyType kt = ktUnknown;
  try { kt = KeyType(FromU8(keyFile)); } catch (...) {}
  if (kt != ktSSH2)
  {
    r.path = keyFile;
    // ssh checks that an -i file exists BEFORE expanding its %-tokens, so a path with '%' cannot be
    // given to it in any spelling: hand it a link with a plain name instead.
    if (keyFile.find('%') != std::string::npos)
    {
      std::error_code ec;
      const std::string target = std::filesystem::absolute(keyFile, ec).string();
      char tmpl[] = "/tmp/.freescp-term-key-XXXXXX";
      int fd = mkstemp(tmpl);
      if (fd < 0 || ec) { if (fd >= 0) { close(fd); ::remove(tmpl); } r.path.clear(); r.error = "Cannot create a temporary link to the key."; return r; }
      close(fd); ::remove(tmpl);
      if (::symlink(target.c_str(), tmpl) != 0) { r.path.clear(); r.error = "Cannot create a temporary link to the key."; return r; }
      r.path = tmpl; r.temporary = true;
    }
    return r;
  }
  char tmpl[] = "/tmp/.freescp-term-key-XXXXXX";
  int fd = mkstemp(tmpl);                      // created 0600
  if (fd < 0) { r.error = "Cannot create a temporary file for the key."; return r; }
  close(fd);
  int res = freescp_ppk_to_openssh(keyFile.c_str(), tmpl, passphrase.c_str());
  if (res != 0)
  {
    ::remove(tmpl);
    r.wrongPassphrase = (res == 1);
    r.error = r.wrongPassphrase ? "The key passphrase is needed to convert the key for ssh."
                                : "The key \"" + keyFile + "\" could not be converted to the OpenSSH format.";
    return r;
  }
  ::chmod(tmpl, 0600);
  r.path = tmpl; r.temporary = true;
  return r;
}

// Set by reconnect() around its connect(): the keys the lost session had verified.
thread_local const ConnParams * g_reconnectPin = nullptr;

struct PendingSession { std::unique_ptr<Sess> session; };

static ConnectResult prepareSession(const ConnectOptions & requested, PendingSession & pending)
{
  if (credentialsLocked) {
    ConnectResult denied;
    denied.error="Unlock saved passwords before connecting.";
    return denied;
  }
  auto o = requested;
  if (o.kerberos) {
    ConnectResult failure;
    if (!kerberosAvailable() || o.tunnel || (o.protocol!=Protocol::Sftp && o.protocol!=Protocol::Scp)) {
      failure.error="Kerberos requires system GSSAPI and a direct SFTP or SCP connection.";
      return failure;
    }
    o.password.clear();
    o.keyFile.clear();
    o.useAgent = o.forwardAgent = false;
    o.agentIdentity.clear();
  }
  LogLine("connect(" + o.user + "@" + o.host + ":" + std::to_string(o.port) + " proto=" + std::to_string((int)o.protocol) +
          " key=" + (o.keyFile.empty() ? "no" : "yes") + " agent=" + (!o.useAgent ? "off" : agent_exists() ? "yes" : "none") + (o.tunnel ? " tunnel=" + o.tunnelUser + "@" + o.tunnelHost + ":" + std::to_string(o.tunnelPort) : std::string()) +
          (o.proxyMethod ? " proxy=" + std::to_string(o.proxyMethod) + ":" + o.proxyHost + ":" + std::to_string(o.proxyPort) : std::string()) + ") ...");
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex);
  ConnectResult r;
  if (o.forwardAgent) {
    if (o.tunnel || (o.protocol!=Protocol::Sftp && o.protocol!=Protocol::Scp)) {
      r.error="Agent forwarding requires a direct SFTP or SCP connection.";
      return r;
    }
    std::vector<AgentKey> keys;
    if (!agentKeys(keys)) {
      r.error="Cannot forward the SSH agent. No agent is available.";
      return r;
    }
  }
  if (o.host.empty()) { r.error = "Host name is empty."; LogLine("  connect: empty host"); return r; }   // engine produces a garbage message for an empty host
  if (o.tunnel && o.tunnelHost.empty()) { r.error = "SSH tunnel host name is empty."; return r; }
  if (o.proxyMethod != 0 && o.proxyMethod!=5 && o.proxyHost.empty()) { r.error = "Proxy host name is empty."; return r; }
  try
  {
    EnsureEngineInited();
    pending.session = std::make_unique<Sess>();
    auto * self = pending.session.get();
    self->id = g_nextSessionId++;
    self->label = o.protocol==Protocol::Rclone ? o.host : o.user + "@" + o.host;
    self->params.o = o;
    // Optional full SSH/SFTP protocol log (heavy — every packet). Off by default; set
    // WINSCP_SESSIONLOG=1 to capture <log dir>/freescp-session.log for diagnosing protocol issues.
    if (applicationLog || o.kerberos) Configuration->Logging = false;
    else if (!workerLogin && getenv("WINSCP_SESSIONLOG") && EnsurePrivateLogDir())
    {
      if (FILE * Fp = OpenPrivateLog(SessionLogPath())) fclose(Fp);   // created 0600; the engine appends
      Configuration->LogProtocol = 2;
      Configuration->LogFileName = FromU8(SessionLogPath());
      Configuration->Logging = true;
      LogLine("protocol log -> " + SessionLogPath());
    }


    self->data.reset(new TSessionData(L""));
    ConfigureSessionData(self->data.get(), o, self->tempKeys,self->chain);
    if (g_reconnectPin != nullptr)   // reconnecting: the server verified when the session was opened
    {
      PinVerifiedKeys(self->data.get(), *g_reconnectPin);
      self->params.hostKey = g_reconnectPin->hostKey;
      self->params.tunnelHostKey = g_reconnectPin->tunnelHostKey;
    }

    self->term.reset(new TTerminal(self->data.get(), Configuration));
    self->term->OnPromptUser =
      [self](TTerminal *terminal, TPromptKind Kind, UnicodeString Name, UnicodeString Instructions, TStrings * Prompts, TStrings * Results, bool & Result, void *)
      {
        if (scheduledSync) { Result=false; return; }
        if (Results == nullptr) { Result = true; return; }
        forgetAnswers(Prompts);
        const bool forTunnel = TunnelState::opening(terminal);
        LogLine("  OnPromptUser kind=" + std::to_string((int)Kind) + " prompts=" + std::to_string(Results->Count) + (forTunnel ? " (tunnel)" : ""));
        if ((workerLogin || g_promptCb) && g_connecting)   // batch prompts are marshalled to the UI
        {
          PromptRequest rq;
          rq.kind = (int)Kind; rq.forTunnel = forTunnel;
          rq.name = ToU8(Name); rq.instructions = ToU8(Instructions);
          for (int i = 0; i < Results->Count; i++)
          {
            const bool has = (Prompts != nullptr) && (i < Prompts->Count);
            rq.prompts.push_back(has ? ToU8(Prompts->Strings[i]) : std::string());
            rq.echo.push_back(has && ((reinterpret_cast<intptr_t>(Prompts->Objects[i]) & pupEcho) != 0));
          }
          std::vector<std::string> answers(rq.prompts.size());
          {
            UiInside Inside;
            Result = workerLogin ? workerLogin->prompt(rq, answers) : g_promptCb(rq, answers);
          }
          if (!Result) return;
          answers.resize(rq.prompts.size());
          for (int i = 0; i < Results->Count; i++) Results->Strings[i] = FromU8(answers[i]);
          // Remember a typed password / passphrase for the parallel-transfer connections. Anything
          // else (one-time codes, challenge answers) cannot be replayed.
          ConnectOptions & po = self->params.o;
          if (terminal && credentialMatches(po,forTunnel,Kind) && Results->Count==1 && !rq.echo.front())
          {
            if (forTunnel) po.tunnelPassword = answers[0];
            else po.password = answers[0];
          }
          else self->params.interactive = true;
        }
        else   // headless / off the UI thread: the stored password is the only thing we can offer
        {
          // ...and only a few times, and never to a proxy: a server that keeps rejecting it would
          // otherwise be re-answered forever (an HTTP proxy with wrong credentials looped at full speed).
          Result=storedAnswer(self->params.o,terminal,Kind,Prompts,Results,self->autoAnswers);
        }
      };
    self->term->OnQueryUser =
      [self](TObject *, const UnicodeString & Query, TStrings * MoreMessages, unsigned int Answers, const TQueryParams * Params, unsigned int & Answer, TQueryType Type, void *)
      {
        if (workerLogin && workerLogin->diagnosticOnly) {
          // Tests cannot grant trust, accept changed keys or retry a rejected login.
          ServerQuery q;
          q.identity=IsIdentityQuery(Params);
          workerLogin->query(q);
          if (Answers & qaCancel) Answer=qaCancel;
          else if (Answers & qaAbort) Answer=qaAbort;
          else if (Answers & qaNo) Answer=qaNo;
          else throw Exception(L"Connection test requires confirmation");
          return;
        }
        if (exclusiveNaming || scheduledSync || (credentialsLocked && (Answers & qaRetry))) {
          g_userDeclined=true;
          g_lastTransferError=ToU8(Query);
          Answer=(Answers & qaAbort) ? qaAbort : (Answers & qaNo) ? qaNo : (Answers & qaSkip) ? qaSkip : qaCancel;
          return;
        }
        LogLine("  OnQueryUser type=" + std::to_string((int)Type) + " answers=" + std::to_string(Answers) + " msg='" + ToU8(Query) + "'");
        if ((Params != nullptr) && ((Params->Timeout > 0) || (Params->TimerEvent != nullptr)))
          // the connection lost ("Reconnect" countdown) or a host not communicating: the user on the
          // UI thread, else as nobody answering WinSCP's dialog
        {
          if (writeGuard::revoke && self->id>0) writeGuard::revoke(self->id);
          if (writeGuard::production && !writeGuard::production(self->params.o.siteId,self->id,true)) {
            Answer=(Answers & qaAbort)?qaAbort:qaCancel;
            return;
          }
          Answer = AskServerQuery(Query, MoreMessages, Answers, Params, Type, std::this_thread::get_id() == g_pumpThread);
          if (credentialsLocked && Answer==qaRetry) Answer=(Answers & qaAbort) ? qaAbort : qaCancel;
        }
        else if (Answers==(qaYes|qaAbort) && !plainConfirmation.empty() && ToU8(Query)==plainConfirmation) {
          Answer=qaYes; plainConfirmation.clear();
        }
        else if (Answers==(qaYes|qaAbort) && self->term->IsEncryptingFiles() &&
                 (!g_queryCb || std::this_thread::get_id()!=g_queryThread)) {
          Answer=qaAbort;
          g_lastTransferError=ToU8(Query);
        }
        else if (Type == qtError)
        {
          // qaYes here is a recoverable action (e.g. "Delete & recreate" to overwrite a file the
          // server won't truncate) -> take it. Otherwise it's a real failure (permission denied,
          // disk full): record the message and skip so the transfer reports "failed" not "done".
          if ((Answers & qaYes) && RecoverWithYes(ToU8(Query))) Answer = qaYes;
          else { g_lastTransferError = ToU8(Query); Answer = (Answers & qaSkip) ? qaSkip : ((Answers & qaAbort) ? qaAbort : Answers); }
        }
        else if (IsIdentityQuery(Params) || (g_connecting && (Answers & qaYes) && (Answers & qaNo)))
          Answer = AskServerQuery(Query, MoreMessages, Answers, Params, Type, g_connecting);   // the user, while connecting (UI thread) - else refused
        else if (g_queryCb && (std::this_thread::get_id() == g_queryThread))
        {
          // An operation the user started on this thread asks (rename / move / duplicate onto an
          // existing name: "Overwrite? All files in the target directory will be deleted!"). As in
          // WinSCP it is the user's decision; it used to be answered Yes here, which replaced the
          // target - a whole directory - without a word.
          Answer = AskServerQuery(Query, MoreMessages, Answers, Params, Type, true);
          if ((Answer == qaNo) || (Answer == qaNoToAll) || (Answer == qaCancel) || (Answer == qaAbort) || (Answer == qaSkip))
            g_userDeclined = true;
        }
        else
        {
          // Off the user's thread: background transfers run with cpNoConfirmation (the interface
          // asks about overwriting before it queues them), so what is left is resume / append.
          Answer = (Answers & qaYes) ? qaYes : ((Answers & qaOK) ? qaOK : Answers);
          LogLine("  answered without asking (background thread): " + std::to_string(Answer));
        }
      };
    self->term->OnProgress =
      [](TFileOperationProgressType & P)
      {
        if (workerLogin) return;
        if (queueRate) P.SetCPSLimit(queueRate->load());
        if (g_opCancel && g_opCancel()) P.SetCancel(csCancel);
        if (activeRetry && P.TransferSize > 0 && P.TransferredSize == 0 && !P.AsciiTransfer)
          activeRetry->started(P.Side == osRemote, ToU8(P.FullFileName), P.TransferSize);
        if (g_progressCb)
        {
          TransferProgress tp;
          tp.file = ToU8(P.FileName);
          tp.transferred = P.TransferredSize; tp.operationBytes = P.TotalTransferred;
          tp.total = P.TransferSize;
          tp.cps = (std::int64_t)P.CPS();
          if (g_progressCb(tp)) P.SetCancel(csCancel);   // sink requested cancel
        }
      };

    // Command failures that are not fatal to the session (cannot change to / read a directory,
    // rename refused, ...) are REPORTED here by the engine, not thrown. With no handler they were
    // lost: the operation "succeeded" and e.g. an unreadable directory showed up as an empty one.
    self->term->OnShowExtendedException =
      [](TTerminal *, Exception * E, void *)
      {
        if (E == nullptr) return;
        g_lastTransferError = ExceptionToU8(*E);
        LogLine("  engine error: " + g_lastTransferError);
      };

    self->term->OnInformation =
      [](TTerminal *, const UnicodeString & Str, int, const UnicodeString &)
      {
        if (Str.IsEmpty()) return;
        LogLine("  info: " + ToU8(Str));
        if (!workerLogin && g_informationCb && g_connecting) { UiInside Inside; g_informationCb(ToU8(Str)); }
      };

    if (workerLogin) lock.unlock(); // Only the private terminal does network I/O.
    else g_cancelConnect = false;
    g_connectCancelled = false;
    g_connecting = true;
    openingTerminal = self->term.get();
    winscp_forwarding_reply(false);
    if (credentialsLocked) throw Exception(UnicodeString(L"Saved passwords locked"));
    self->term->Open();
    // The open main channel owns the permission now. A cloned command
    // terminal or internal background reconnect must not inherit it.
    if (o.forwardAgent) self->term->SessionData->AgentFwd=false;
    if (o.forwardAgent && !winscp_forwarding_accepted())
      throw Exception(UnicodeString(L"SSH agent forwarding refused or unsupported. Disable forwarding to connect."));
    openingTerminal = nullptr;
    g_connecting = false;
    if (!lock.owns_lock()) lock.lock();
    RemoveTempKeys(self->tempKeys);
    RememberVerifiedKeys(self->term.get(), self->params);
    self->home=r.currentDir=ToU8(self->term->CurrentDirectory);
    r.ok = true;
    self->params.valid = true;      // for parallel connections
    LogLine("  connect: OK, cwd='" + r.currentDir + "'");
  }
  catch (Exception & E)
  {
    g_connecting = false;
    r.error = ExceptionToU8(E);
    if (o.kerberos) r.error += "\nKerberos login requires a valid ticket and server support for gssapi-with-mic. Check or renew your ticket.";
    if (!o.s3Token.empty() && r.error.find(o.s3Token)!=std::string::npos)
      r.error="S3 session token rejected.";
    if (g_connectCancelled) { r.cancelled = true; r.error = "The connection was cancelled."; }
    // The usual cause with an agent: it holds more keys than the server lets a client try.
    if (o.useAgent && agent_exists() && (r.error.find("Too many authentication failures") != std::string::npos))
      r.error += "\n\nThe SSH agent offered several keys and the server gave up before the right one. Enter the public "
                 "key file (.pub) of the key to use as the site's private key, or turn off the SSH agent for this site "
                 "(Advanced > Authentication).";
    LogLine("  connect: FAILED: " + r.error);
  }
  catch (...)
  {
    g_connecting = false; r.error = "unknown error";
    LogLine("  connect: unknown exception");
  }
  openingTerminal = nullptr;
  if (!r.ok && pending.session) {
    RemoveTempKeys(pending.session->tempKeys);
    auto error=pending.session->chain.failure(o);
    if (!error.empty()) r.error=error;
  }
  return r;
}

std::shared_ptr<PendingSession> openSession(const ConnectOptions & o, LoginCallbacks & callbacks, ConnectResult & result)
{
  auto pending = std::make_shared<PendingSession>();
  struct Reset { ~Reset() { workerLogin = nullptr; } } reset;
  workerLogin = &callbacks;
  auto batch=o;
  batch.forwardAgent=false;
  result = prepareSession(batch, *pending);
  if (callbacks.diagnosticOnly && pending->session) {
    auto &term=pending->session->term;
    if (term) {
      try { if (term->Active) term->Close(); } catch (...) {}
      term.reset();
    }
    return nullptr;
  }
  return result.ok ? pending : nullptr;
}

struct FolderSource {
  int borrowed=0;
  std::shared_ptr<PendingSession> temporary;
  ~FolderSource() {
    if (!temporary || !temporary->session) return;
    auto &term=temporary->session->term;
    try { if (term && term->Active) term->Close(); } catch (...) {}
    term.reset();
  }
};

std::shared_ptr<FolderSource> openFolderSource(const ConnectOptions &o,LoginCallbacks &callbacks,ConnectResult &result)
{
  auto source=std::make_shared<FolderSource>();
  // An edited endpoint or a routed connection must authenticate independently.
  if (!o.siteId.empty() && !o.tunnel && !o.proxyMethod && o.jumps.empty()) {
    ENGINE_LOCK;
    for (const auto &s:g_sess) {
      const auto &p=s->params.o;
      if (s->id>0 && s->term && s->term->Active && s->params.valid && p.siteId==o.siteId &&
          p.host==o.host && p.user==o.user && p.port==o.port && p.protocol==o.protocol &&
          p.tls==o.tls && p.ftpExplicitTls==o.ftpExplicitTls && p.s3Region==o.s3Region &&
          p.s3Virtual==o.s3Virtual && !p.tunnel && !p.proxyMethod && p.jumps.empty()) {
        source->borrowed=s->id;
        result.currentDir=s->home;
        result.ok=true;
        return source;
      }
    }
  }
  source->temporary=openSession(o,callbacks,result);
  return source->temporary ? source : nullptr;
}

bool readFolders(const std::shared_ptr<FolderSource> &source,const std::string &path,std::vector<std::string> &folders)
{
  if (!source || credentialsLocked || path.empty() || path.front()!='/') return false;
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::defer_lock);
  TTerminal *term=nullptr;
  if (source->borrowed) {
    lock.lock();
    for (const auto &s:g_sess) if (s->id==source->borrowed) term=s->term.get();
  } else if (source->temporary && source->temporary->session) {
    term=source->temporary->session->term.get();
  }
  if (!term || !term->Active) return false;
  try {
    g_lastTransferError.clear();
    std::unique_ptr<TRemoteFileList> files(term->CustomReadDirectoryListing(FromU8(path),false));
    if (!files || !g_lastTransferError.empty()) return false;
    for (int i=0;i<files->Count;++i) {
      auto *entry=files->Files[i];
      if (!entry->IsDirectory || entry->IsSymLink) continue;
      const auto name=ToU8(entry->FileName);
      if (!name.empty() && name!="." && name!=".." && name.find('/')==std::string::npos &&
          name.find_first_of("\r\n")==std::string::npos && name.find('\0')==std::string::npos)
        folders.push_back(name);
    }
    return true;
  } catch (...) { return false; }
}

std::shared_ptr<PendingSession> reopenInactive(int id, const std::string &directory,
    const std::function<bool()> &cancelled, ConnectResult &result, bool &attention)
{
  ConnParams pin;
  {
    ENGINE_LOCK;
    const int index = sessionIndex(id);
    if (index < 0 || !g_sess[index]->params.valid ||
        g_sess[index]->term->Active || cancelled()) return {};
    pin = g_sess[index]->params;
  }
  if (pin.interactive) { attention = true; return {}; }
  LoginCallbacks callbacks;
  callbacks.cancelled = cancelled;
  callbacks.query = [&](const ServerQuery &q) { attention = true; return q.cancelIndex; };
  callbacks.prompt = [&](const PromptRequest &, std::vector<std::string> &) {
    attention = true;
    return false;
  };
  struct Reset { ~Reset() { g_reconnectPin = nullptr; } } reset;
  g_reconnectPin = &pin;
  auto pending = openSession(pin.o, callbacks, result);
  if (!pending || attention || cancelled()) return {};
  auto &terminal = pending->session->term;
  if (!directory.empty() && directory != result.currentDir) {
    try {
      terminal->ChangeDirectory(FromU8(directory));
      terminal->ReadCurrentDirectory();
    } catch (...) {
      if (!terminal->Active) { result.ok = false; result.error = "connection lost"; return {}; }
    }
    result.currentDir = ToU8(terminal->CurrentDirectory);
  }
  return pending;
}

bool replaceLostSession(int id, const std::shared_ptr<PendingSession> &pending)
{
  ENGINE_LOCK;
  if (writeGuard::revoke) writeGuard::revoke(id);
  const int index = sessionIndex(id);
  if (!pending || !pending->session || !pending->session->term->Active ||
      index < 0 || g_sess[index]->term->Active) return false;
  pending->session->id = id;
  g_sess[index] = std::move(pending->session);
  return true;
}

bool activateSession(const std::shared_ptr<PendingSession> & pending)
{
  ENGINE_LOCK;
  if (!pending || !pending->session || !pending->session->params.valid) return false;
  g_sess.push_back(std::move(pending->session));
  g_active = int(g_sess.size()) - 1;
  return true;
}

ConnectResult connect(const ConnectOptions & o)
{
  ENGINE_LOCK;
  auto pending = std::make_shared<PendingSession>();
  auto result = prepareSession(o, *pending);
  if (result.ok) activateSession(pending);
  return result;
}

ConnectResult connectSftp(const std::string & host, int port,
                          const std::string & user, const std::string & password,
                          Protocol protocol, bool tls, const std::string & keyFile)
{
  ConnectOptions o;
  o.host = host; o.port = port; o.user = user; o.password = password;
  o.protocol = protocol; o.tls = tls; o.ftpExplicitTls = false; o.keyFile = keyFile;
  return connect(o);
}

void setPromptCallback(const std::function<bool(const PromptRequest &, std::vector<std::string> &)> & cb) { g_promptCb = cb; }
int verificationConversion(const TransferSettings &settings,const std::string &path,bool upload,std::int64_t size)
{
  ENGINE_LOCK;
  if (!settings.mode) return 0;
  try {
    TCopyParamType cp;
    FillCopyParam(cp,&settings);
    TFileMasks::TParams params{};
    params.Size=size;
    if (!cp.UseAsciiTransfer(FromU8(path),upload?osLocal:osRemote,params)) return 0;
    if (!g_lastParams.valid) return -1;
    if (g_lastParams.o.protocol==Protocol::Ftp) return -1;
    return g_lastParams.o.serverCrLf ? (upload?1:2) : 0;
  } catch (...) { return -1; }
}

void setTransferSettings(const TransferSettings & settings) { std::lock_guard<std::mutex> lk(g_xferMtx); g_xfer = settings; }
TransferSettings transferSettings() { std::lock_guard<std::mutex> lk(g_xferMtx); return g_xfer; }
std::string defaultTextMask()
{
  TCopyParamType cp; cp.Default();
  return ToU8(cp.AsciiFileMask.Masks);
}
std::vector<int> firstMatchingMasks(const std::vector<std::string> & masks, const std::string & dir, const std::vector<DirEntry> & entries)
{
  std::vector<int> result(entries.size(), -1);
  // (made once: a panel is drawn often, the masks change seldom)
  static std::mutex mtx; static std::vector<std::string> source; static std::vector<std::unique_ptr<TFileMasks>> made;
  std::lock_guard<std::mutex> lk(mtx);
  if (masks != source)
  {
    made.clear(); source = masks;
    for (const std::string & m : masks)
    {
      std::unique_ptr<TFileMasks> x(new TFileMasks());
      try { x->Masks = FromU8(m); if (m.empty()) x.reset(); } catch (...) { x.reset(); }
      made.push_back(std::move(x));
    }
  }
  if (made.empty()) return result;
  const std::string base = (!dir.empty() && dir.back() == '/') ? dir : dir + "/";
  for (size_t i = 0; i < entries.size(); ++i)
  {
    const DirEntry & e = entries[i];
    if (e.isParent) continue;
    TFileMasks::TParams params;
    params.Size = e.isDir ? 0 : e.size;
    params.Modification = TDateTime(static_cast<double>(e.mtimeSecs) / 86400.0);
    const UnicodeString path = FromU8(base + e.name);
    for (size_t m = 0; m < made.size(); ++m)
    {
      // TCustomScpExplorerForm::DirViewGetItemColor. ("Implicit": a mask that only says what it is not for)
      bool implicit = false;
      if (made[m] && made[m]->Matches(path, false, e.isDir, &params, false, implicit) && !implicit) { result[i] = (int)m; break; }
    }
  }
  return result;
}

bool splitFileMask(const std::string & mask, FileMaskParts & parts, std::string * error)
{
  try
  {
    TFileMasks m; m.Masks = FromU8(mask);
    auto get = [](TStrings * s) { std::vector<std::string> v; for (int i = 0; i < s->Count; i++) v.push_back(ToU8(s->Strings[i])); return v; };
    parts.includeFiles = get(m.IncludeFileMasksStr); parts.excludeFiles = get(m.ExcludeFileMasksStr);
    parts.includeDirectories = get(m.IncludeDirectoryMasksStr); parts.excludeDirectories = get(m.ExcludeDirectoryMasksStr);
    return true;
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return false; }
}
bool composeFileMask(const FileMaskParts & parts, std::string & mask, std::string * error)
{
  try
  {
    auto put = [](const std::vector<std::string> & v) { std::unique_ptr<TStrings> s(new TStringList()); for (const std::string & x : v) s->Add(FromU8(x)); return s; };
    const auto a = put(parts.includeFiles), b = put(parts.excludeFiles), c = put(parts.includeDirectories), d = put(parts.excludeDirectories);
    const UnicodeString r = TFileMasks::ComposeMaskStr(a.get(), b.get(), c.get(), d.get());
    TFileMasks check; check.Masks = r;
    mask = ToU8(r);
    return true;
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return false; }
}
bool validateFileMask(const std::string & mask, std::string * error)
{
  try { TFileMasks m; m.Masks = FromU8(mask); return true; }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return false; }
  catch (...) { if (error) *error = "invalid mask"; return false; }
}

//--- master password ---
namespace {
bool IsHex(const std::string & s)
{
  if (s.empty() || (s.size() % 2) != 0) return false;
  for (char c : s) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return false;
  return true;
}
} // namespace

std::string protectSecret(const std::string & plainUtf8, const std::string & masterPassword)
{
  ENGINE_LOCK;
  EnsureEngineInited();
  RawByteString out;
  AES256EncyptWithMAC(RawByteString(plainUtf8.c_str(), static_cast<int>(plainUtf8.size())), FromU8(masterPassword), out);
  return ToU8(BytesToHex(out, false));
}

bool unprotectSecret(const std::string & hex, const std::string & masterPassword, std::string & plainUtf8)
{
  ENGINE_LOCK;
  EnsureEngineInited();
  if (!IsHex(hex)) return false;
  try
  {
    const RawByteString in = HexToBytes(FromU8(hex));
    if (in.Length() < 16) return false;        // shorter than salt + MAC: not something we wrote
    RawByteString out;
    if (!AES256DecryptWithMAC(in, FromU8(masterPassword), out)) return false;
    plainUtf8.assign(out.c_str(), static_cast<size_t>(out.Length()));
    return true;
  }
  catch (...) { return false; }
}

std::string masterVerifier(const std::string & masterPassword)
{
  ENGINE_LOCK;
  EnsureEngineInited();
  RawByteString v;
  AES256CreateVerifier(FromU8(masterPassword), v);
  return ToU8(BytesToHex(v, false));
}

bool masterVerify(const std::string & masterPassword, const std::string & verifierHex)
{
  ENGINE_LOCK;
  EnsureEngineInited();
  if (!IsHex(verifierHex)) return false;
  try
  {
    const RawByteString v = HexToBytes(FromU8(verifierHex));
    if (v.Length() < 20) return false;
    return AES256Verify(FromU8(masterPassword), v);
  }
  catch (...) { return false; }
}

bool matchFileMask(const std::string & mask, const std::vector<DirEntry> & entries, std::vector<bool> & matches, std::string * error)
{
  matches.assign(entries.size(), true);
  if (mask.empty()) return true;
  try
  {
    TFileMasks m; m.Masks = FromU8(mask);
    for (size_t i = 0; i < entries.size(); ++i)
    {
      const DirEntry & e = entries[i];
      if (e.isParent) continue;
      TFileMasks::TParams params;
      params.Size = e.size;
      params.Modification = TDateTime(static_cast<double>(e.mtimeSecs) / 86400.0);
      matches[i] = m.MatchesFileName(FromU8(e.name), e.isDir, &params);
    }
    return true;
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); matches.assign(entries.size(), true); return false; }
  catch (...) { if (error) *error = "invalid mask"; matches.assign(entries.size(), true); return false; }
}

void setQueueWorker(bool enabled, const std::atomic<unsigned long> * rate) {
  queueWorker = enabled;
  queueRate = rate;
}
void setScheduledSync(bool active) { scheduledSync=active; }
void setProgressSink(const std::function<bool(const TransferProgress &)> & cb) { g_progressCb = cb; }
void setQueryCallback(const std::function<int(const ServerQuery &)> & cb) { g_queryCb = cb; g_queryThread = std::this_thread::get_id(); }
void setGuiPump(const std::function<void()> & pump)
{
  g_pumpCb = pump;
  g_pumpThread = std::this_thread::get_id();
  FreeSCPGuiPump = pump ? &GuiPump : nullptr;
}
bool insideEngine() { return g_uiInside; }
long pumpCount() { return g_pumpCount; }
void cancelConnect() { if (g_connecting) g_cancelConnect = true; }
void setInformationCallback(const std::function<void(const std::string &)> & cb) { g_informationCb = cb; }

bool remoteConnected() { ENGINE_LOCK; return g_terminal && g_terminal->Active; }

bool sessionLost()
{
  ENGINE_LOCK;
  const bool lost=g_active >= 0 && g_active < (int)g_sess.size() && AS().params.valid && !(g_terminal && g_terminal->Active);
  if (lost && writeGuard::revoke) writeGuard::revoke(AS().id);
  return lost;
}

ConnectResult reconnect()
{
  ENGINE_LOCK;
  if (writeGuard::revoke) writeGuard::revoke(activeSessionId());
  ConnectResult r;
  const int slot = g_active;
  if (slot < 0 || slot >= (int)g_sess.size()) { r.error = "There is no session to reconnect."; return r; }
  const ConnectOptions o = g_sess[slot]->params.o;   // includes a password typed at the prompt
  const size_t before = g_sess.size();
  LogLine("reconnect: session " + std::to_string(slot));
  const ConnParams pin = g_sess[slot]->params;
  g_reconnectPin = &pin;
  try { r = connect(o); } catch (...) { g_reconnectPin = nullptr; throw; }   // adds a session at the end and makes it active (and removes it again on failure)
  g_reconnectPin = nullptr;
  if (r.ok && g_sess.size() == before + 1)
  {
    std::unique_ptr<Sess> fresh = std::move(g_sess.back());
    g_sess.pop_back();
    fresh->id = g_sess[slot]->id;                // still the same tab
    try { g_sess[slot] = std::move(fresh); }     // the lost session's terminal is destroyed here
    catch (...) { LogLine("reconnect: the old session did not close cleanly"); }
  }
  g_active = slot;
  return r;
}

void setEndurance(const Endurance & e)
{
  ENGINE_LOCK;
  EnsureEngineInited();
  Configuration->SessionReopenAuto = std::max(0, e.reopenAuto);
  Configuration->SessionReopenAutoStall = std::max(0, e.reopenAutoStall);
  Configuration->SessionReopenTimeout = std::max(0, e.reopenTimeout);
}

std::vector<LostSession> idle()
{
  std::vector<LostSession> lost;
  if (g_uiInside) return lost;                      // inside an engine call: never
  std::unique_lock<std::recursive_mutex> lk(g_engineMutex, std::try_to_lock);
  if (!lk.owns_lock()) return lost;                 // a transfer holds the engine: it is not idle
  ReentryCheck _erc(__func__);
  for (size_t i = 0; i < g_sess.size(); i++)
  {
    Sess * s = g_sess[i].get();
    if (!s->term || !s->params.valid || s->lostReported) continue;
    std::string reason;
    if (s->term->Active)
    {
      try { s->term->Idle(); }
      catch (Exception & E) { reason = ExceptionToU8(E); }
      catch (...) { reason = "unknown error"; }
    }
    if (!s->term->Active)
    {
      if (!g_stallReason.empty() && ((int)i == g_active)) { reason = g_stallReason; g_stallReason.clear(); }
      if (writeGuard::revoke) writeGuard::revoke(s->id);
      s->lostReported = true;
      s->lostReason = reason;
      LogLine("idle: session " + std::to_string(i) + " lost" + (reason.empty() ? std::string() : ": " + reason));
      LostSession l; l.index = (int)i; l.active = ((int)i == g_active); l.reason = reason;
      lost.push_back(l);
    }
  }
  return lost;
}

std::string sessionLostReason() { ENGINE_LOCK; return AS().lostReason; }
void acknowledgeLost() { ENGINE_LOCK; if (g_active >= 0 && g_active < (int)g_sess.size()) g_sess[g_active]->lostReported = true; }

void debugDropConnection()
{
  ENGINE_LOCK;
  try { if (g_terminal && g_terminal->Active) g_terminal->Close(); } catch (...) {}
}
std::string remoteCurrentDir() { ENGINE_LOCK; return remoteConnected() ? ToU8(g_terminal->CurrentDirectory) : std::string(); }

std::vector<DirEntry> listRemoteDir(const std::string & utf8Path, std::string * error, bool detached)
{
  ENGINE_LOCK;
  std::vector<DirEntry> result;
  if (error) error->clear();
  if (!remoteConnected()) { if (error) *error = "not connected"; return result; }
  g_lastTransferError.clear();
  try
  {
    std::unique_ptr<TRemoteFileList> listing;
    if (detached)
    {
      listing.reset(g_terminal->CustomReadDirectoryListing(FromU8(utf8Path), false));
      if (!listing) { if (error) *error = "Cannot read remote directory"; return {}; }
    }
    else if (!utf8Path.empty() && (FromU8(utf8Path) != g_terminal->CurrentDirectory))
    {
      g_terminal->ChangeDirectory(FromU8(utf8Path));
      g_terminal->ReadCurrentDirectory();
    }
    if (!detached) g_terminal->ReadDirectory(false);
    TRemoteFileList * Files = detached ? listing.get() : g_terminal->Files;
    if (Files != nullptr)
      for (int i = 0; i < Files->Count; i++)
      {
        TRemoteFile * F = Files->Files[i];
        UnicodeString n = F->FileName;
        if (n == UnicodeString(L".")) continue;
        DirEntry e;
        e.name = ToU8(n);
        e.isDir = F->IsDirectory;
        e.plainInEncryptedSession=g_terminal->IsEncryptingFiles() && !F->IsEncrypted;
        e.isParent = (n == UnicodeString(L".."));
        e.size = F->Size;
        e.modified = e.isParent ? std::string() : ToU8(F->ModificationStr);
        if (!e.isParent && F->ModificationFmt != mfNone)
        {
          e.mtimeSecs = SecondsOf(F->Modification);
          e.mtimeHasSeconds = (F->ModificationFmt == mfFull);
        }
        if (!e.isParent)
        {
          e.rights = ToU8(F->RightsStr);   // e.g. "rwxr-xr-x"
          UnicodeString owner = F->Owner.DisplayText;
          UnicodeString group = F->Group.DisplayText;
          e.owner = ToU8(group.IsEmpty() ? owner : (owner + UnicodeString(L"/") + group));
          e.ownerName = ToU8(owner); e.groupName = ToU8(group);
          e.isLink = F->IsSymLink;
          if (e.isLink) e.linkTarget = ToU8(F->LinkTo);
        }
        result.push_back(e);
      }
  }
  // An unreadable directory used to come back as a silently empty listing.
  catch (Exception & E) { if (error) *error = g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError; }
  catch (...) { if (error) *error = g_lastTransferError.empty() ? "unknown error" : g_lastTransferError; }
  if (error && error->empty() && !g_lastTransferError.empty()) *error = g_lastTransferError;

  std::sort(result.begin(), result.end(),
            [](const DirEntry & a, const DirEntry & b) {
              if (a.isParent != b.isParent) return a.isParent > b.isParent;  // ".." first
              if (a.isDir != b.isDir) return a.isDir > b.isDir;              // dirs next
              return a.name < b.name;
            });
  return result;
}

namespace {
// Find an entry by name in the current remote listing (the panel the user is browsing).
TRemoteFile * FindInListing(const UnicodeString & name)
{
  TRemoteFileList * Files = g_terminal ? g_terminal->Files : nullptr;
  if (Files != nullptr)
    for (int i = 0; i < Files->Count; i++)
      if (Files->Files[i]->FileName == name) return Files->Files[i];
  return nullptr;
}
} // namespace

//=== parallel-connection pool (experimental; for queue parallelism) ========
namespace {
struct ParConn
{
  jumpRoute::Files chain;
  std::shared_ptr<std::mutex> socket=std::make_shared<std::mutex>();
  std::unique_ptr<TSessionData> data;
  std::unique_ptr<TTerminal> term;
  std::recursive_mutex mtx;            // serializes THIS connection only (parallelism across conns)
  std::function<bool(const engine::TransferProgress &)> sink;
  std::vector<std::string> tempKeys;
};
std::vector<std::unique_ptr<ParConn>> g_pool;
std::mutex g_poolMtx;
}

// A login that needed one-time codes cannot be repeated without asking the user again; stay serial.
bool canDetachTransfer() { return (!writeGuard::production || writeGuard::production(g_lastParams.o.siteId,0,true)) && writeGuard::allow(true,{}) && g_lastParams.valid && !g_lastParams.interactive; }
bool parallelSupported() { return canDetachTransfer(); }

static std::unique_ptr<ParConn> openPrivateTerminal(const ConnParams & params, bool probe, int probeTimeout=4)
{
    if (credentialsLocked) throw Exception(UnicodeString(L"Saved passwords locked"));
    auto c = std::make_unique<ParConn>();
    ftpTransfer::Binding binding(c->socket);
    c->data.reset(new TSessionData(L""));
    engine::ConnectOptions po = params.o;
    po.forwardAgent=false; // parallel transfers, probes and background sessions
    if (probe) po.timeout = probeTimeout;   // includes a password typed at the login prompt
    ConfigureSessionData(c->data.get(), po, c->tempKeys,c->chain);
    PinVerifiedKeys(c->data.get(), params);   // the server the user verified, no other
    ParConn * cp = c.get();
    c->term.reset(new TTerminal(c->data.get(), Configuration));
    c->term->OnPromptUser = [po,attempts=0](TTerminal *terminal,TPromptKind kind,UnicodeString,UnicodeString,
        TStrings *prompts,TStrings *results,bool &ok,void *) mutable {
      forgetAnswers(prompts);
      ok=storedAnswer(po,terminal,kind,prompts,results,attempts);
    };
    c->term->OnQueryUser = [](TObject *, const UnicodeString & Query, TStrings *, unsigned int Answers, const TQueryParams * Params, unsigned int & Answer, TQueryType Type, void *)
      { if ((Params != nullptr) && ((Params->Timeout > 0) || (Params->TimerEvent != nullptr))) Answer = AskServerQuery(Query, nullptr, Answers, Params, Type, false);
        else if (Answers==(qaYes|qaAbort) && !plainConfirmation.empty() && ToU8(Query)==plainConfirmation) {
          Answer=qaYes; plainConfirmation.clear();
        }
        else if (Answers==(qaYes|qaAbort)) { Answer=qaAbort; g_lastTransferError=ToU8(Query); }
        else if (Type == qtError) { if ((Answers & qaYes) && RecoverWithYes(ToU8(Query))) Answer = qaYes; else { g_lastTransferError = ToU8(Query); Answer = (Answers & qaSkip) ? qaSkip : ((Answers & qaAbort) ? qaAbort : Answers); } }
        else if (IsIdentityQuery(Params)) { g_lastTransferError = "The server's identity could not be verified."; Answer = AskServerQuery(Query, nullptr, Answers, Params, Type, false); }
        else Answer = (Answers & qaYes) ? qaYes : ((Answers & qaOK) ? qaOK : Answers); };
    c->term->OnProgress = [cp](TFileOperationProgressType & P)
      { if (queueRate) P.SetCPSLimit(queueRate->load());
        if (cp->sink) { engine::TransferProgress tp; tp.file = ToU8(P.FileName); tp.transferred = P.TransferredSize; tp.operationBytes = P.TotalTransferred; tp.total = P.TransferSize; tp.cps = (std::int64_t)P.CPS(); if (cp->sink(tp)) P.SetCancel(csCancel); } };
    c->term->OnShowExtendedException = [](TTerminal *, Exception * E, void *)
      { if (E != nullptr) { g_lastTransferError = ExceptionToU8(*E); LogLine("  engine error (parallel): " + g_lastTransferError); } };
    if (po.protocol==Protocol::Ftp) {
      // Never grant new trust or repeat a rejected login from a queue worker.
      c->term->OnPromptUser=[](TTerminal *,TPromptKind,UnicodeString,UnicodeString,TStrings *,TStrings *,bool &ok,void *){ok=false;};
      c->term->OnQueryUser=[](TObject *,const UnicodeString &query,TStrings *,unsigned int answers,
                            const TQueryParams *params,unsigned int &answer,TQueryType type,void *) {
        g_lastTransferError=ToU8(query);
        answer=(answers & qaAbort)?qaAbort:(answers & qaCancel)?qaCancel:qaNo;
      };
    }
    if (probe) {
      c->term->OnQueryUser = [](TObject *, const UnicodeString &, TStrings *, unsigned int answers,
                               const TQueryParams *, unsigned int & answer, TQueryType, void *) {
        g_lastTransferError = "Space query failed";
        answer = (answers & qaAbort) ? qaAbort : (answers & qaCancel) ? qaCancel : qaNo;
      };
      c->term->OnPromptUser = [](TTerminal *, TPromptKind, UnicodeString, UnicodeString, TStrings *, TStrings *, bool & result, void *) {
        result = false;
      };
    }
    try { c->term->Open(); } catch (...) { RemoveTempKeys(c->tempKeys); throw; }
    RemoveTempKeys(c->tempKeys);
    return c;
}

extern "C" void winscp_set_worker_scope(const void *);
extern "C" void winscp_interrupt_worker(const void *);

void interruptStorage(std::atomic<bool> &stop)
{
  stop=true;
  winscp_interrupt_worker(&stop);
}

// One pinned, non-interactive connection per scan. Only the caller's worker owns it.
StorageProbe storageProbe(int sessionId)
{
  auto run=searchProbe(sessionId);
  if (!run) return {};
  return [run](const std::string &root,bool blocks,std::atomic<bool> &stop,const StorageLine &line,const StorageVisit &visit) {
    return run(root,blocks,stop,line,[&](const StorageList &list,const SearchRead &){visit(list);});
  };
}

namespace { void FillPlainCopyParam(TCopyParamType &cp); }
SearchProbe searchProbe(int sessionId)
{
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock || credentialsLocked || sessionId<=0) return {};
  for (const auto &session:g_sess) {
    if (session->id!=sessionId || !session->term || !session->term->Active) continue;
    auto params=session->params;
    if (!params.valid || params.interactive ||
        ((params.o.protocol==Protocol::Sftp || params.o.protocol==Protocol::Scp) && params.hostKey.IsEmpty())) return {};
    return [params](const std::string &root,bool blocks,std::atomic<bool> &stop,
                    const StorageLine &line,const SearchVisit &visit) {
      if (stop || credentialsLocked || root.empty() || root.front()!='/' ||
          root.find('\0')!=std::string::npos || root.size()>8192) return false;
      struct Scope {
        explicit Scope(const void *key) { winscp_set_worker_scope(key); }
        ~Scope() { winscp_set_worker_scope(nullptr); }
      } scope(&stop);
      try {
        auto connection=openPrivateTerminal(params,true,8);
        auto *term=connection->term.get();
        if (stop || credentialsLocked) return false;
        if (!blocks) {
          // The transfer engine resolves full names through the entry's owner.
          // Keep the current listing alive while its files are streamed.
          std::unique_ptr<TRemoteFileList> listing;
          std::string listed;
          visit([&](const std::string &path,std::string *error) {
            std::vector<DirEntry> entries;
            if (!stop && !credentialsLocked) try {
              g_lastTransferError.clear();
              listing.reset(term->CustomReadDirectoryListing(FromU8(path),false));
              listed=path;
              auto *files=listing.get();
              if (files && g_lastTransferError.empty()) {
                for (int i=0;i<files->Count && !stop;++i) {
                  auto *f=files->Files[i];
                  DirEntry e;
                  e.name=ToU8(f->FileName);
                  if (e.name=="." || e.name=="..") continue;
                  e.isDir=f->IsDirectory;
                  e.isLink=f->IsSymLink;
                  e.size=f->Size;
                  e.mtimeHasSeconds=f->ModificationFmt==mfFull;
                  if (f->ModificationFmt!=mfNone) e.mtimeSecs=SecondsOf(f->Modification);
                  entries.push_back(std::move(e));
                }
                return entries;
              }
            } catch (...) {}
            *error="Directory unavailable";
            return std::vector<DirEntry>{};
          },[&](const std::string &path,std::int64_t size,const directorySync::VerificationSink &sink) {
            if (stop || credentialsLocked || size<=0 || !sink || term->FSProtocol!=cfsSFTP) return false;
            try {
              const auto full=FromU8(path);
              if (!listing || UnixExtractFilePath(full)!=UnixIncludeTrailingBackslash(FromU8(listed))) return false;
              auto *file=listing->FindFile(UnixExtractFileName(full));
              if (!file || file->IsDirectory || file->IsSymLink || file->Size!=size) return false;
              TStringList files;
              files.AddObject(full,file);
              TCopyParamType cp;
              FillPlainCopyParam(cp);
              cp.TransferMode=tmBinary;
              cp.PartOffset=0;
              cp.PartSize=size;
              directorySync::VerificationStream stream(size,sink);
              cp.OnTransferOut=[&](TObject *,const unsigned char *data,std::size_t length) {
                if (!stop && !credentialsLocked) stream(reinterpret_cast<const char*>(data),length);
              };
              g_lastTransferError.clear();
              return term->CopyToLocal(&files,L"/",&cp,cpNoConfirmation,nullptr) &&
                     !stop && !credentialsLocked && g_lastTransferError.empty() && stream.complete();
            } catch (...) {return false;}
          });
          return !stop;
        }
        if (params.o.protocol!=Protocol::Scp || !term->IsCapable[fcAnyCommand]) return false;
        // Octal bytes plus a sentinel survive trailing newlines and never become shell syntax.
        std::string bytes;
        for (unsigned char ch:root) {
          char oct[8];
          snprintf(oct,sizeof(oct),"\\0%03o",unsigned(ch));
          bytes+=oct;
        }
        // A heartbeat detects a closed SSH channel even while du is silent. Kill
        // only the private process group. The end marker requires a successful wait.
        const std::string script=R"SH(export LC_ALL=C; path=$(printf "%b_" "$1"); path=${path%_};
          test -d "$path" && test ! -L "$path" && du --version 2>/dev/null | grep -q "GNU coreutils" || exit 1;
          exec 3>&1;
          ( trap "exit 1" HUP TERM PIPE;
            setsid stdbuf -o0 du -B1 -0 -- "$path" 2>/dev/null & job=$!;
            trap "kill -TERM -$job 2>/dev/null || kill -TERM $job 2>/dev/null || :; wait $job 2>/dev/null || :" EXIT;
            while kill -0 "$job" 2>/dev/null; do printf "PING\\n" >&3 || exit 1; sleep 0.2; done;
            wait "$job"; code=$?; trap - EXIT;
            if test "$code" = 0; then printf "DONE\\0"; fi
          ) | stdbuf -oL od -An -v -tx1)SH";
        std::string command="sh -c '";
        for (char ch:script) command+=ch=='\n'?' ':ch;
        command+="' sh '"+bytes+"' 2>/dev/null; :";
        g_lastTransferError.clear();
        bool ok=true;
        term->AnyCommand(FromU8(command),[&](const UnicodeString &value,TCaptureOutputType kind) {
          if (stop || credentialsLocked) throw Exception(UnicodeString(L"Cancelled"));
          if (kind==cotOutput) {
            const auto data=ToU8(value);
            if (data!="PING") line(data);
          } else if (kind==cotError || (kind==cotExitCode && ToU8(value)!="0")) ok=false;
        });
        return ok && !stop && g_lastTransferError.empty();
      } catch (...) { return false; }
    };
  }
  return {};
}

ArchiveCommand archiveCommand(int sessionId)
{
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock || credentialsLocked) return {};
  for (const auto &session:g_sess) {
    if (session->id!=sessionId || !session->term || !session->term->Active) continue;
    auto params=session->params;
    if (!params.valid || params.interactive || params.hostKey.IsEmpty() ||
        (params.o.protocol!=Protocol::Sftp && params.o.protocol!=Protocol::Scp)) return {};
    params.o.protocol=Protocol::Scp;
    return [params](const std::string &script,const std::string &args,const std::function<bool()> &cancel) -> std::string {
      const char *alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=";
      if (script.find_first_not_of(alphabet)!=std::string::npos ||
          args.find_first_not_of(alphabet)!=std::string::npos || script.size()+args.size()>60000) return {};
      try {
        auto connection=openPrivateTerminal(params,true);
        if (!connection->term->IsCapable[fcAnyCommand] || credentialsLocked) return {};
        if (cancel()) return {};
        const auto cmd="python3 -I -c 'import zlib,base64;exec(zlib.decompress(base64.b64decode(\""+
          script+"\")))' '"+args+"' 2>/dev/null; :";
        std::string result;
        connection->term->AnyCommand(FromU8(cmd),[&](const UnicodeString &value,TCaptureOutputType type) {
          if (cancel()) throw Exception(UnicodeString(L"Cancelled"));
          if (type==cotOutput && value.Length()<=2048 && result.size()<2000000) {
            auto line=ToU8(value);
            if (line.compare(0,4,"FSC:")==0) result+=line.substr(4);
          }
        });
        return result;
      } catch (...) {return {};}
    };
  }
  return {};
}

// Capture only an already authenticated session and its pinned keys. Neither
// the target nor the requested operation is accepted as shell syntax.
static ResourceProbe changeRemote(bool container,int sessionId,ServerItem item,ServerAction action,const std::function<bool()> &cancel)
{
  using Result=std::vector<std::string>;
  const auto &name=item.name;
  if (action!=ServerAction::Start && action!=ServerAction::Stop && action!=ServerAction::Restart) return {};
  if (container && !item.members.empty()) {
    const auto valid=[](const std::string &s){
      return !s.empty() && s.size()<=255 &&
          s.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")==std::string::npos;
    };
    if (!valid(item.project) || !valid(item.service)) return {};
    for (const auto &member:item.members)
      if (!valid(member.name) || member.identity.size()!=64 ||
          member.identity.find_first_not_of("0123456789abcdef")!=std::string::npos ||
          (member.state!="running" && member.state!="exited" && member.state!="created")) return {};
  } else if (container) {
    if (item.identity.size()!=64 || item.identity.find_first_not_of("0123456789abcdef")!=std::string::npos ||
        name.empty() || name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.-")!=std::string::npos ||
        (action==ServerAction::Start ? item.state!="exited" && item.state!="created" : item.state!="running")) return {};
  } else if (name.size()<=8 || name.size()>255 || name[0]=='-' || name.substr(name.size()-8)!=".service" ||
      name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_.:@-")!=std::string::npos)
    return {};
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock || credentialsLocked || sessionId<=0 || activeSessionId()!=sessionId || !remoteConnected() ||
      !sessionWriteAllowed()) return {};
  auto params=AS().params;
  if (!params.valid || params.interactive || params.hostKey.IsEmpty() ||
      (params.o.protocol!=Protocol::Sftp && params.o.protocol!=Protocol::Scp)) return {};
  params.o.protocol=Protocol::Scp;
  return [params,sessionId,item,action,cancel,container]() -> Result {
    const auto allowed=[&] {
      std::unique_lock<std::recursive_mutex> guard(g_engineMutex,std::try_to_lock);
      return guard && !cancel() && !credentialsLocked && activeSessionId()==sessionId &&
             remoteConnected() && sessionWriteAllowed();
    };
    if (!allowed()) return {"blocked"};
    try {
      auto connection=openPrivateTerminal(params,true,container?55:15);
      if (!connection->term->IsCapable[fcAnyCommand]) return {"blocked"};
      auto run=[&](const std::string &cmd) {
        Result result;
        connection->term->AnyCommand(FromU8(cmd),[&](const UnicodeString &value,TCaptureOutputType type) {
          if (cancel()) throw Exception(UnicodeString(L"Cancelled"));
          if (type==cotOutput && value.Length()<2048 && result.size()<(container?8192u:32u)) result.push_back(ToU8(value));
        });
        return result;
      };
      const auto verb=action==ServerAction::Start?"start":action==ServerAction::Stop?"stop":"restart";
      if (container) {
        const std::string docker="LC_ALL=C docker --host unix:///var/run/docker.sock container ";
        if (!item.members.empty()) {
          // Project and service labels identify the set, but only immutable
          // IDs from the confirmed set may be passed to a lifecycle command.
          auto actual=run(docker+"ls --all --no-trunc --filter 'label=com.docker.compose.project="+item.project+
              "' --filter 'label=com.docker.compose.service="+item.service+
              "' --format '{{.ID}}|{{.Names}}|{{.State}}' 2>/dev/null && echo FSC_END; :");
          if (actual.empty() || actual.back()!="FSC_END") return {"blocked"};
          actual.pop_back();
          Result expected;
          for (const auto &m:item.members) expected.push_back(m.identity+"|"+m.name+"|"+m.state);
          std::sort(actual.begin(),actual.end());
          std::sort(expected.begin(),expected.end());
          if (expected!=actual) return {"changed"};
          int verified=0,failed=0;
          for (const auto &m:item.members) {
            if ((action==ServerAction::Start)==(m.state=="running")) continue;
            if (!allowed()) return verified?Result{"partial"}:Result{"blocked"};
            auto inspect=[&](const std::string &state) -> std::string {
              auto lines=run(docker+"inspect --format '{{.Id}}|{{.Name}}|{{.State.Status}}|{{.State.StartedAt}}' "+
                             m.identity+" 2>/dev/null; :");
              auto prefix=m.identity+"|/"+m.name+"|"+state+"|";
              if (lines.size()!=1 || lines.front().compare(0,prefix.size(),prefix)!=0) return {};
              return lines.front().substr(prefix.size());
            };
            const auto before=inspect(m.state);
            if (before.empty() || !allowed()) return verified?Result{"partial"}:Result{"changed"};
            auto reply=run(docker+verb+" "+m.identity+" >/dev/null 2>&1 && echo FSC_OK || echo FSC_FAILED");
            if (reply==Result{"FSC_FAILED"}) {++failed;continue;}
            if (reply!=Result{"FSC_OK"} || cancel()) return {};
            auto after=inspect(action==ServerAction::Stop?"exited":"running");
            if (after.empty() || (action==ServerAction::Restart && after==before)) return {};
            ++verified;
          }
          if (!verified) return {"failed"};
          return {failed?"partial":"verified"};
        }
        auto inspect=[&](const std::string &state) -> std::string {
          auto lines=run(docker+"inspect --format '{{.Id}}|{{.Name}}|{{.State.Status}}|{{.State.StartedAt}}' "+
                         item.identity+" 2>/dev/null; :");
          auto prefix=item.identity+"|/"+item.name+"|"+state+"|";
          if (lines.size()!=1 || lines.front().compare(0,prefix.size(),prefix)!=0) return {};
          return lines.front().substr(prefix.size());
        };
        auto before=inspect(item.state);
        if (before.empty()) return {"changed"};
        if (!allowed()) return {"blocked"};
        auto result=run(docker+verb+" "+item.identity+" >/dev/null 2>&1 && echo FSC_OK || echo FSC_FAILED");
        if (result!=Result{"FSC_OK"} || cancel()) return {};
        auto after=inspect(action==ServerAction::Stop?"exited":"running");
        if (after.empty() || (action==ServerAction::Restart && before==after)) return {};
        return {"verified"};
      }
      const std::string system="LC_ALL=C systemctl --no-pager --no-ask-password ";
      const std::string unit=" -- '"+item.name+"' 2>/dev/null";
      auto inspect=[&] {
        std::map<std::string,std::string> values;
        for (const auto &line:run(system+"show -p Id,ActiveState,SubState,UnitFileState,InvocationID,LoadState"+unit+"; :")) {
          auto split=line.find('=');
          if (split!=std::string::npos) values[line.substr(0,split)]=line.substr(split+1);
        }
        return values;
      };
      auto before=inspect();
      if (before["Id"]!=item.name || before["LoadState"]!="loaded" ||
          before["ActiveState"]!=(item.state=="unloaded"?"inactive":item.state) ||
          (!item.identity.empty() && before["SubState"]!=item.identity)) return {"changed"};
      if (!allowed()) return {"blocked"};
      auto result=run(system+verb+unit+" && echo FSC_OK || echo FSC_FAILED");
      if (result==Result{"FSC_FAILED"}) return {"failed"};
      if (result!=Result{"FSC_OK"} || cancel()) return {};
      auto after=inspect();
      if (after["Id"]!=item.name || after["UnitFileState"]!=before["UnitFileState"] ||
          after["ActiveState"]!=(action==ServerAction::Stop?"inactive":"active")) return {};
      if (action==ServerAction::Restart &&
          (after["InvocationID"].empty() || after["InvocationID"]==before["InvocationID"])) return {};
      return {"verified"};
    } catch (...) {return {};}
  };
}

// Execute one explicitly approved argv on a fresh, pinned SSH session.
// Never return stdout, stderr or command text to the deployment log.
ResourceProbe deploymentCommand(int sessionId,const std::string &directory,
    const std::vector<std::string> &args,const std::function<bool()> &cancel)
{
  using Result=std::vector<std::string>;
  auto valid=[](const std::string &s) {
    return s.find_first_of("\r\n")==std::string::npos && s.find('\0')==std::string::npos;
  };
  if (directory.empty() || directory.front()!='/' || !valid(directory) ||
      args.empty() || args.front().empty() || args.front().front()!='/') return {};
  auto quote=[](const std::string &s) {
    std::string out="'";
    for (char c:s) {
      if (c=='\'') out+="'\\''";
      else out+=c;
    }
    return out+"'";
  };
  auto line="(cd "+quote(directory)+" && exec";
  for (const auto &arg:args) {
    if (!valid(arg)) return {};
    line+=" "+quote(arg);
  }
  line+=" </dev/null) >/dev/null 2>&1";
  if (line.size()>24000) return {};
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock || !Configuration || Configuration->Logging || getenv("WINSCP_SESSIONLOG") || credentialsLocked || sessionId<=0 || activeSessionId()!=sessionId || !remoteConnected() ||
      !sessionWriteAllowed()) return {};
  auto params=AS().params;
  if (!params.valid || params.interactive || params.hostKey.IsEmpty() || params.o.protocol!=Protocol::Sftp) return {};
  params.o.protocol=Protocol::Scp;
  return [params,sessionId,line,cancel]() -> Result {
    try {
      if (cancel()) return {};
      auto connection=openPrivateTerminal(params,true,60);
      if (!connection->term->IsCapable[fcAnyCommand]) return {};
      {
        std::unique_lock<std::recursive_mutex> guard(g_engineMutex,std::try_to_lock);
        if (!guard || cancel() || credentialsLocked || activeSessionId()!=sessionId ||
            !remoteConnected() || !sessionWriteAllowed()) return {};
      }
      connection->term->OnShowExtendedException=[](TTerminal *,Exception *,void *) {};
      bool success=false;
      connection->term->AnyCommand(FromU8(line),[&](const UnicodeString &value,TCaptureOutputType type) {
        if (type==cotExitCode) success=ToU8(value)=="0";
      });
      if (success && !cancel()) return {"ok"};
    } catch (...) {}
    return {};
  };
}

ResourceProbe changeService(int sessionId,ServerItem item,ServerAction action,const std::function<bool()> &cancel)
{
  return changeRemote(false,sessionId,item,action,cancel);
}

ResourceProbe changeContainer(int sessionId,ServerItem item,ServerAction action,const std::function<bool()> &cancel)
{
  return changeRemote(true,sessionId,item,action,cancel);
}

ResourceProbe resourceProbe(int sessionId,bool load)
{
  return readServer(sessionId,load?ResourceView::Load:ResourceView::System,[]{return false;});
}

ResourceProbe readServer(int sessionId,ResourceView view,const std::function<bool()> &cancel)
{
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock || credentialsLocked) return {};
  for (const auto &session:g_sess) {
    if (session->id!=sessionId || !session->term || !session->term->Active) continue;
    auto params=session->params;
    if (!params.valid || params.interactive || params.hostKey.IsEmpty() ||
        (params.o.protocol!=Protocol::Sftp && params.o.protocol!=Protocol::Scp)) return {};
    params.o.protocol=Protocol::Scp;
    return [params,view,cancel]() -> std::vector<std::string> {
      // Fixed, read-only queries. Each source can fail independently.
      const std::string loadQuery=
        "LC_ALL=C; export LC_ALL; { "
        "awk '/^cpu / {printf \"TICKS %.0f %.0f\\n\",$2+$3+$4+$5+$6+$7+$8+$9,$5+$6; exit}' /proc/stat; "
        "awk '/^MemTotal:/ {t=$2} /^MemAvailable:/ {a=$2} END {if(t>0 && a!=\"\") print \"MEM\",t,a}' /proc/meminfo; "
        "awk 'NR==1 {print \"LOAD\",$1}' /proc/loadavg; } 2>/dev/null; :";
      const std::string systemQuery=
        "LC_ALL=C; export LC_ALL; { "
        "printf 'OS '; uname -sr || echo; "
        "printf 'UP '; cut -d' ' -f1 /proc/uptime || echo; "
        "printf 'CPU '; getconf _NPROCESSORS_ONLN || nproc || echo; "
        "awk '/^MemTotal:/ {print \"RAM\", $2}' /proc/meminfo; "
        "df -Pk | awk 'NR>1 && NF>=6 {print \"FS\",$2,$4,substr($0,index($0,$6))}'; "
        "} 2>/dev/null; :";
      auto query=view==ResourceView::Load?loadQuery:systemQuery;
      if (view==ResourceView::OsVersion)
        query="LC_ALL=C; export LC_ALL; { awk '/^PRETTY_NAME=/{print;exit}' /etc/os-release; uname -sr && echo FSC_END; } 2>/dev/null; :";
      if (view==ResourceView::CronCount)
        query="entries=$(LC_ALL=C crontab -l 2>/dev/null) && printf '%s\\n' \"$entries\" | "
          "awk '!/^[[:space:]]*(#|$|[a-zA-Z_][a-zA-Z_0-9]*[[:space:]]*=)/ {n++} END {print n+0}'; unset entries; :";
      if (view==ResourceView::Mounts)
        query="LC_ALL=C; export LC_ALL; "
          "findmnt --list --json --bytes --output TARGET,FSTYPE,VFS-OPTIONS,MAJ:MIN 2>/dev/null && echo FSC_MOUNTS && "
          "timeout -k 1 6 findmnt --list --json --bytes --output TARGET,FSTYPE,MAJ:MIN,SIZE,USED,AVAIL 2>/dev/null && echo FSC_END; :";
      if (view==ResourceView::Containers)
        query="LC_ALL=C docker --host unix:///var/run/docker.sock container ls --all --no-trunc "
          "--format '{{.ID}}|{{.Names}}|{{.Image}}|{{.State}}|{{.Status}}|{{.Ports}}|"
          "{{.Label \"com.docker.compose.project\"}}|{{.Label \"com.docker.compose.service\"}}' 2>/dev/null && echo FSC_END; :";
      if (view==ResourceView::Services)
        query="LC_ALL=C; export LC_ALL; { "
          "systemctl --no-pager --no-ask-password --all --plain --full --no-legend "
          "list-units --type=service && echo FSC_UNITS && "
          "systemctl --no-pager --no-ask-password --no-legend --plain "
          "list-unit-files --type=service && echo FSC_END; } 2>/dev/null; :";
      if (view==ResourceView::Processes)
        query="LC_ALL=C; export LC_ALL; ps -eo pid=,user:32=,state=,pcpu=,rss=,comm= 2>/dev/null && echo FSC_OK; :";
      if (view==ResourceView::Comparison) query=systemQuery+"; "+loadQuery+"; sleep 1; "+loadQuery;
      try {
        if (cancel() || credentialsLocked) return {};
        auto connection=openPrivateTerminal(params,true,(view==ResourceView::Services || view==ResourceView::Containers || view==ResourceView::Mounts)?15:4);
        if (!connection->term->IsCapable[fcAnyCommand] || cancel() || credentialsLocked) return {};
        std::vector<std::string> result;
        connection->term->AnyCommand(FromU8(query),[&](const UnicodeString &value,TCaptureOutputType type) {
          if (cancel() || credentialsLocked) throw Exception(UnicodeString(L"Cancelled"));
          if (type==cotOutput && result.size()<((view==ResourceView::Services || view==ResourceView::Mounts)?32768u:(view==ResourceView::Processes || view==ResourceView::Containers)?8192u:512u) && value.Length()<4096) result.push_back(ToU8(value));
        });
        return result;
      } catch (...) {return {};}
    };
  }
  return {};
}

SpaceProbe spaceProbe(int sessionId, const std::string & path)
{
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock) return {};
  for (const auto & session : g_sess) {
    if (session->id != sessionId || !session->term || !session->term->Active) continue;
    const auto & params = session->params;
    // Do not repeat interactive logins or run two instances of the FTP state machine.
    if (!params.valid || params.interactive || params.o.protocol == Protocol::Ftp ||
        !session->term->IsCapable[fcCheckingSpaceAvailable]) return {};
    if (params.o.protocol == Protocol::Sftp && params.hostKey.IsEmpty()) return {};
    return [params,path](SpaceInfo & info) {
      try {
        g_lastTransferError.clear();
        auto connection = openPrivateTerminal(params,true);
        if (!connection->term->IsCapable[fcCheckingSpaceAvailable]) return false;
        TSpaceAvailable space;
        space.UnusedBytesAvailableToUser = -1;
        connection->term->SpaceAvailable(FromU8(path),space);
        if (!g_lastTransferError.empty() || space.UnusedBytesAvailableToUser < 0) return false;
        info = {space.BytesOnDevice,space.UnusedBytesOnDevice,
                space.BytesAvailableToUser,space.UnusedBytesAvailableToUser};
        return true;
      } catch (...) { return false; }
    };
  }
  return {};
}

// Capture the verified endpoint on the session thread. The worker can
// only upload a unique sibling. Publication stays on the owning session.
DeploymentStage deploymentStage(int session,const std::string &source,const std::string &dir,const TransferSettings &settings)
{
  ENGINE_LOCK;
  if (credentialsLocked || session<=0 || activeSessionId()!=session || !editorSftp() ||
      !sessionWriteAllowed() || settings.targetName.rfind(".freescp-",0)!=0 ||
      settings.targetName.find('/')!=std::string::npos ||
      !writeGuard::allow(true,dir+"/"+settings.targetName)) return {};
  auto params=AS().params;
  if (!params.valid || params.interactive || params.hostKey.IsEmpty() || params.o.protocol!=Protocol::Sftp) return {};
  return [session,params,source,dir,settings] {
    auto allowed=[&] {
      return !credentialsLocked && (!writeGuard::production || writeGuard::production(params.o.siteId,session,false));
    };
    try {
      if (!allowed()) return false;
      auto c=openPrivateTerminal(params,true,60);
      if (!allowed()) return false;
      c->sink=[&](const TransferProgress &){return !allowed();};
      std::unique_ptr<TStrings> files(new TStringList());
      files->Add(FromU8(source));
      TCopyParamType cp;
      FillCopyParam(cp,&settings);
      g_lastTransferError.clear();
      return c->term->CopyToRemote(files.get(),UnixIncludeTrailingBackslash(FromU8(dir)),&cp,cpNoConfirmation,nullptr)
          && g_lastTransferError.empty();
    } catch (...) {return false;}
  };
}

int openParallelConnection(std::string * error)
{
  if (!g_lastParams.valid) { if (error) *error = "no primary connection"; return 0; }
  try
  {
    EnsureEngineInited();
    auto c = openPrivateTerminal(g_lastParams,false);
    std::lock_guard<std::mutex> pk(g_poolMtx);
    for (size_t i = 0; i < g_pool.size(); ++i)
      if (!g_pool[i]) { g_pool[i] = std::move(c); return int(i + 1); }
    g_pool.push_back(std::move(c));
    return (int)g_pool.size();   // handle = 1-based index
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return 0; }
  catch (...) { if (error) *error = "unknown error"; return 0; }
}

static ParConn * poolGet(int handle)
{
  // The queue owns the pointed-to object until its worker reports completion.
  // Only the vector itself may move as other sessions are added.
  std::lock_guard<std::mutex> pk(g_poolMtx);
  return (handle >= 1 && handle <= (int)g_pool.size()) ? g_pool[handle - 1].get() : nullptr;
}

std::shared_ptr<std::mutex> ftpSocket(int handle) {
  auto *c=poolGet(handle);
  return c?c->socket:ftpTransfer::primary;
}

void closeParallelConnection(int handle)
{
  std::unique_ptr<ParConn> c;
  {
    std::lock_guard<std::mutex> pk(g_poolMtx);
    if (handle < 1 || handle > int(g_pool.size())) return;
    c = std::move(g_pool[handle - 1]);
  }
  try { if (c && c->term && c->term->Active) c->term->Close(); } catch (...) {}
}

void setProgressSinkVia(int handle, const std::function<bool(const engine::TransferProgress &)> & cb)
{ ParConn * c = poolGet(handle); if (c) c->sink = cb; }

bool uploadVia(int handle, const std::string & localPathUtf8, const std::string & remoteDirUtf8, std::string * error, const TransferSettings * settings)
{
  if (!writeGuard::allow(true,{},error)) return false;
  ParConn * c = poolGet(handle);
  if (!c || !c->term || !c->term->Active) { if (error) *error = "parallel connection invalid"; return false; }
  std::lock_guard<std::recursive_mutex> lk(c->mtx);
  try
  {
    std::unique_ptr<TStrings> files(new TStringList());
    files->Add(FromU8(localPathUtf8));
    TCopyParamType cp; FillCopyParam(cp, settings);
    g_lastTransferError.clear();
    if (c->term->IsEncryptingFiles()) c->term->ClearCaches();
    PlainConfirmation confirm(settings);
    bool res = c->term->CopyToRemote(files.get(), UnixIncludeTrailingBackslash(FromU8(remoteDirUtf8)), &cp, cpNoConfirmation, nullptr);
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; return false; }
    return res;
  }
  catch (Exception & E) { if (error) *error = g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError; return false; }
  catch (...) { if (error) *error = "unknown error"; return false; }
}

bool downloadVia(int handle, const std::string & remotePathUtf8, const std::string & localDirUtf8, std::string * error, const TransferSettings * settings)
{
  if (!writeGuard::destination(false,transferTarget(remotePathUtf8,localDirUtf8,settings),error)) return false;
  ParConn * c = poolGet(handle);
  if (!c || !c->term || !c->term->Active) { if (error) *error = "parallel connection invalid"; return false; }
  std::lock_guard<std::recursive_mutex> lk(c->mtx);
  try
  {
    UnicodeString remote = FromU8(remotePathUtf8);
    UnicodeString dir = UnixExtractFilePath(remote);
    c->term->ChangeDirectory(dir);
    c->term->ReadCurrentDirectory();
    c->term->ReadDirectory(false);
    TRemoteFile * rf = nullptr;
    UnicodeString fn = UnixExtractFileName(remote);
    for (int i = 0; i < c->term->Files->Count; i++)
      if (c->term->Files->Files[i]->FileName == fn) rf = c->term->Files->Files[i];
    if (!rf) { if (error) *error = "file not found on parallel connection"; return false; }
    std::unique_ptr<TStrings> files(new TStringList());
    // A directory's FullFileName ends in '/'; the transfer code derives the local name with
    // UnixExtractFileName(), which is then empty - the folder's contents landed directly in the target.
    files->AddObject(UnixExcludeTrailingBackslash(rf->FullFileName), rf);
    TCopyParamType cp; FillCopyParam(cp, settings);
    g_lastTransferError.clear();
    if (c->term->IsEncryptingFiles()) c->term->ClearCaches();
    bool res = c->term->CopyToLocal(files.get(), IncludeTrailingBackslash(FromU8(localDirUtf8)), &cp, cpNoConfirmation, nullptr);
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; return false; }
    return res;
  }
  catch (Exception & E) { if (error) *error = g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError; return false; }
  catch (...) { if (error) *error = "unknown error"; return false; }
}

void closeParallelConnections()
{
  std::lock_guard<std::mutex> pk(g_poolMtx);
  for (auto & c : g_pool) { try { if (c && c->term && c->term->Active) c->term->Close(); } catch (...) {} }
  g_pool.clear();
}

bool shutdown(int timeoutMs)
{
  // The transfer worker holds g_engineMutex while a file is in flight: wait a bounded time.
  bool locked = false;
  for (int waited = 0; !(locked = g_engineMutex.try_lock()) && waited < timeoutMs; waited += 50)
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  if (!locked) { LogLine("shutdown: engine busy, leaving without teardown"); return false; }
  closeParallelConnections();
  while (!g_sess.empty())
  {
    Sess * s = g_sess.back().get();
    if (s->term) { try { if (s->term->Active) s->term->Close(); } catch (...) {} }
    try { g_sess.pop_back(); } catch (...) {}
  }
  g_active = -1;
  g_engineMutex.unlock();
  rclone::Daemon::shutdown();
  LogLine("shutdown: sessions closed");
  return true;
}

namespace {
void FillPlainCopyParam(TCopyParamType & cp)
{
  cp.Default();
  UnixFileNames(cp);
  cp.ResumeSupport = rsOff;      // a temporary copy needs no .filepart
}
}

bool uploadToRemote(const std::string & localPathUtf8, const std::string & remoteDirUtf8,
                    std::string * error, bool plain, const TransferSettings * settings, bool createOnly)
{
  if (!writeGuard::destination(true,transferTarget(localPathUtf8,remoteDirUtf8,settings),error)) return false;
  LogLine("uploadToRemote('" + localPathUtf8 + "' -> '" + remoteDirUtf8 + "') ...");
  ENGINE_LOCK;
  if (!remoteConnected()) { if (error) *error = "not connected"; LogLine("  upload: not connected"); return false; }
  g_lastTransferError.clear();
  try
  {
    std::unique_ptr<TStrings> files(new TStringList());
    files->Add(FromU8(localPathUtf8));
    TCopyParamType cp; if (plain) FillPlainCopyParam(cp); else FillCopyParam(cp, settings);
    UnicodeString target = UnixIncludeTrailingBackslash(FromU8(remoteDirUtf8));
    LogLine("  upload: CopyToRemote ...");
    struct Restore { bool prior; ~Restore() { exclusiveNaming=prior; } } restore{exclusiveNaming};
    if (createOnly) exclusiveNaming=true; // decline overwrite and recovery queries
    if (g_terminal->IsEncryptingFiles()) g_terminal->ClearCaches();
    PlainConfirmation confirm(settings);
    bool res = g_terminal->CopyToRemote(files.get(), target, &cp, createOnly?0:cpNoConfirmation, nullptr);
    LogLine("  upload: CopyToRemote returned res=" + std::string(res ? "1" : "0"));
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; LogLine("  upload: failed: " + g_lastTransferError); return false; }  // skipped-on-error
    LogLine("  upload: OK");
    return res;
  }
  catch (Exception & E) { std::string m = g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError; if (error) *error = m; LogLine("  upload: EXCEPTION: " + m); return false; }
  catch (...) { if (error) *error = "unknown error"; LogLine("  upload: unknown exception"); return false; }
}

// Keep the detached listing alive for the full operation. A queued job must
// never resolve a basename in a directory the user subsequently opened.
static TRemoteFile * queuedFile(const std::string & path, std::unique_ptr<TRemoteFileList> & owner)
{
  const auto full = FromU8(path);
  owner.reset(g_terminal->CustomReadDirectoryListing(UnixExtractFilePath(full), false));
  if (owner)
    for (int i = 0; i < owner->Count; ++i)
      if (owner->Files[i]->FileName == UnixExtractFileName(full)) return owner->Files[i];
  return nullptr;
}

bool downloadFromRemote(const std::string & remotePathUtf8, const std::string & localDirUtf8,
                        std::string * error, bool plain, const TransferSettings * settings)
{
  if (!writeGuard::destination(false,transferTarget(remotePathUtf8,localDirUtf8,settings),error)) return false;
  LogLine("downloadFromRemote('" + remotePathUtf8 + "' -> '" + localDirUtf8 + "') ...");
  ENGINE_LOCK;
  if (!remoteConnected()) { if (error) *error = "not connected"; LogLine("  download: not connected"); return false; }
  try
  {
    // CopyToLocal requires each entry's Object to be the TRemoteFile* (ProcessFiles reads
    // FileList->Objects[Index]); a bare string list yields a NULL File and crashes. Find the
    // file in the current listing (the panel the user is browsing) and attach it.
    std::unique_ptr<TRemoteFileList> owner;
    TRemoteFile * rf = settings ? queuedFile(remotePathUtf8, owner)
                               : FindInListing(UnixExtractFileName(FromU8(remotePathUtf8)));
    if (rf == nullptr) { if (error) *error = "file not in current listing"; LogLine("  download: not in listing"); return false; }

    std::unique_ptr<TStrings> files(new TStringList());
    // A directory's FullFileName ends in '/'; the transfer code derives the local name with
    // UnixExtractFileName(), which is then empty - the folder's contents landed directly in the target.
    files->AddObject(UnixExcludeTrailingBackslash(rf->FullFileName), rf);
    TCopyParamType cp; if (plain) FillPlainCopyParam(cp); else FillCopyParam(cp, settings);
    UnicodeString target = IncludeTrailingBackslash(FromU8(localDirUtf8));
    g_lastTransferError.clear();
    LogLine("  download: CopyToLocal ...");
    if (g_terminal->IsEncryptingFiles()) g_terminal->ClearCaches();
    bool res = g_terminal->CopyToLocal(files.get(), target, &cp, cpNoConfirmation, nullptr);
    LogLine("  download: CopyToLocal returned res=" + std::string(res ? "1" : "0"));
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; LogLine("  download: failed: " + g_lastTransferError); return false; }
    LogLine("  download: OK");
    return res;
  }
  catch (Exception & E) { std::string m = g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError; if (error) *error = m; LogLine("  download: EXCEPTION: " + m); return false; }
  catch (...) { if (error) *error = "unknown error"; LogLine("  download: unknown exception"); return false; }
}

bool resumeFtp(int session,bool upload,const std::string &source,const std::string &directory,
               const TransferSettings &settings,std::int64_t offset,std::string &error)
{
  ENGINE_LOCK;
  if (offset<=0 || settings.mode!=0 || session!=activeSessionId() || !remoteConnected() ||
      g_lastParams.o.protocol!=Protocol::Ftp || ftpTransfer::restart.load()) return false;
  struct Reset { ~Reset() { ftpTransfer::restart=0; ftpTransfer::accepted=false; } } reset;
  ftpTransfer::accepted=false;
  ftpTransfer::restart=offset;
  const bool ok=upload ? uploadToRemote(source,directory,&error,false,&settings) :
                         downloadFromRemote(source,directory,&error,false,&settings);
  if (!ftpTransfer::accepted.load()) { error="FTP REST not accepted"; return false; }
  return ok;
}

bool remoteMakeDir(const std::string & nameUtf8, std::string * error,
                   const std::string &mode,std::string *modeError)
{
  ENGINE_LOCK;
  if (!writeGuard::allow(true,guardedRemote(nameUtf8),error)) return false;
  if (!remoteConnected()) { if (error) *error = "not connected"; return false; }
  try
  {
    UnicodeString dir = UnixIncludeTrailingBackslash(g_terminal->CurrentDirectory) + FromU8(nameUtf8);
    TRemoteProperties props;   // CreateDirectory asserts non-null; empty Valid = no extra props
    g_lastTransferError.clear();
    if (!mode.empty() && (!modeError || mode.size()!=3 ||
        mode.find_first_not_of("01234567")!=std::string::npos || !g_terminal->IsCapable[fcModeChanging])) {
      if (error) *error="Directory mode unavailable";
      return false;
    }
    if (g_terminal->IsEncryptingFiles()) { props.Valid = TValidProperties() << vpEncrypt; props.Encrypt=true; }
    g_terminal->CreateDirectory(dir, &props);
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; return false; }
    if (mode.empty()) return true;
    // The mkdir succeeded. Never retry it or remove the directory on chmod failure.
    try {
      std::unique_ptr<TRemoteFileList> owner;
      auto *file=queuedFile(ToU8(dir),owner);
      if (!file || !file->IsDirectory || file->IsSymLink) {
        *modeError="Cannot verify the new directory";
        return true;
      }
      props.Valid=TValidProperties()<<vpRights;
      props.Rights.Octal=FromU8(mode);
      props.Recursive=false;
      props.AddXToDirectories=false;
      g_terminal->ChangeFileProperties(dir,file,&props);
      *modeError=g_lastTransferError;
    } catch (Exception &e) { *modeError=ExceptionToU8(e); }
      catch (...) { *modeError="Cannot set directory permissions"; }
    return true;
  }
  // Prefer the message the error-query captured (e.g. "Permission denied") over a bare EAbort.
  catch (Exception & E) { if (error) *error = g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError; return false; }
  catch (...) { if (error) *error = g_lastTransferError.empty() ? "unknown error" : g_lastTransferError; return false; }
}

bool removeSftpEntry(int session, const std::string &path, bool directory)
{
  ENGINE_LOCK;
  if (!writeGuard::allow(true,path,nullptr)) return false;
  if (!remoteConnected() || g_terminal->FSProtocol!=cfsSFTP || activeSessionId()!=session ||
      path.empty() || path.front()!='/') return false;
  try {
    std::unique_ptr<TRemoteFileList> owner;
    auto *file=queuedFile(path,owner);
    if (!file || file->IsSymLink || bool(file->IsDirectory)!=directory ||
        UnixExcludeTrailingBackslash(file->FullFileName)!=FromU8(path)) return false;
    int flags=dfNoRecursive|dfForceDelete;
    g_lastTransferError.clear();
    g_terminal->DeleteFile(FromU8(path),file,&flags);
    return g_lastTransferError.empty();
  } catch (...) { return false; }
}

bool remoteDelete(const std::string & nameUtf8, std::string * error, bool absolute)
{
  if (!writeGuard::allow(true,guardedRemote(nameUtf8),error)) return false;
  LogLine("remoteDelete('" + nameUtf8 + "') ...");
  ENGINE_LOCK;
  if (!remoteConnected()) { if (error) *error = "not connected"; LogLine("  delete: not connected"); return false; }
  try
  {
    std::unique_ptr<TRemoteFileList> owner;
    TRemoteFile * rf = absolute ? queuedFile(nameUtf8, owner) : FindInListing(FromU8(nameUtf8));
    if (rf == nullptr) { if (error) *error = "file not in current listing"; LogLine("  delete: not in listing"); return false; }
    LogLine("  delete: found '" + ToU8(rf->FullFileName) + "' isDir=" + (rf->IsDirectory ? "1" : "0") + " -> DeleteFile");
    g_lastTransferError.clear();
    // A directory's FullFileName ends in "/" (LEARNINGS 19h). S3 appends its own "/" to a directory
    // key, so "dir//" was sent and no directory could be deleted there.
    g_terminal->DeleteFile(UnixExcludeTrailingBackslash(rf->FullFileName), rf, nullptr);
    LogLine("  delete: DeleteFile returned");
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; LogLine("  delete: failed: " + g_lastTransferError); return false; }
    LogLine("  delete: OK");
    return true;
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return false; }
  catch (...) { if (error) *error = "unknown error"; return false; }
}

bool editorSftp() {
  ENGINE_LOCK;
  return remoteConnected() && g_terminal->FSProtocol==cfsSFTP;
}

bool updateExisting(int session, const std::string &target, int fd, long long size, bool &changed, std::string &error)
{
  ENGINE_LOCK;
  if (!writeGuard::allow(true,target,&error)) return false;
  try {
    if (session!=activeSessionId() || !editorSftp() || !g_terminal->IsCapable[fcRename] ||
        target.empty() || target.front()!='/' || std::filesystem::path(target).lexically_normal()!=target) {
      error="Original SFTP session or safe target unavailable";
      return false;
    }
    auto *fs=dynamic_cast<TSFTPFileSystem*>(g_terminal->GetFileSystemForCapability(fcRename));
    if (!fs) { error="SFTP unavailable"; return false; }
    changed=fs->NativeUpdateExisting(FromU8(target),fd,size);
    return true;
  } catch (Exception &e) { error=ExceptionToU8(e); }
  catch (...) { error="Cannot verify or update this target"; }
  return false;
}

bool publishEditorFile(const std::string &from,const std::string &to,bool replace,std::string &error) {
  ENGINE_LOCK;
  if (!writeGuard::allow(true,from,&error) || !writeGuard::allow(true,to,&error)) return false;
  if (!editorSftp() || from==to || UnixExtractFilePath(FromU8(from))!=UnixExtractFilePath(FromU8(to))) return false;
  try {
    auto *fs=g_terminal->GetFileSystemForCapability(fcRename);
    if (!fs) return false;
    const bool previous=g_terminal->SessionData->UsePosixRename;
    g_terminal->SessionData->UsePosixRename=replace;
    try { fs->RenameFile(FromU8(from),nullptr,FromU8(to),replace); }
    catch (...) { g_terminal->SessionData->UsePosixRename=previous; throw; }
    g_terminal->SessionData->UsePosixRename=previous;
    return true;
  } catch (Exception &e) { error=ExceptionToU8(e); }
  catch (...) { error="Could not publish editor file"; }
  return false;
}

bool serverSha256Supported() {
  ENGINE_LOCK;
  try {
    if (!remoteConnected() || !g_terminal->IsCapable[fcCalculatingChecksum]) return false;
    TStringList algorithms;
    g_terminal->GetSupportedChecksumAlgs(&algorithms);
    return algorithms.IndexOf(Sha256ChecksumAlg)>=0;
  } catch (...) { return false; }
}

std::string serverSha256(const std::string &path) {
  ENGINE_LOCK;
  if (!serverSha256Supported()) return {};
  try {
    std::unique_ptr<TRemoteFileList> owner;
    auto *file = queuedFile(path,owner);
    if (!file || file->IsDirectory || file->IsSymLink) return {};
    TStringList files;
    files.AddObject(FromU8(path),file);
    std::string result;
    g_lastTransferError.clear();
    g_terminal->CalculateFilesChecksum(Sha256ChecksumAlg,&files,
      [&](const UnicodeString &,const UnicodeString &,const UnicodeString &hash) { result=ToU8(hash); });
    return g_lastTransferError.empty() ? result : std::string();
  } catch (...) { return {}; }
}

bool exclusiveRenameSupported() {
  ENGINE_LOCK;
  return remoteConnected() && g_terminal->FSProtocol==cfsSFTP && !g_terminal->SessionData->UsePosixRename;
}
bool moveWithoutReplacement(const std::string & from, const std::string & to, std::string & error) {
  ENGINE_LOCK;
  if (!writeGuard::allow(true,from,&error) ||
      !writeGuard::allow(true,to,&error)) return false;
  if (!exclusiveRenameSupported() || from.empty() || to.empty() || from.front() != '/' || to.front() != '/')
    return false;
  try {
    auto * fs = g_terminal->GetFileSystemForCapability(fcRename);
    if (!fs) return false;
    fs->RenameFile(FromU8(from), nullptr, FromU8(to), false);
    return true;
  } catch (Exception & e) { error = ExceptionToU8(e); }
  catch (...) { error = "SFTP rename failed"; }
  return false;
}

bool exclusiveRename(const std::string & from, const std::string & to, std::string & error) {
  ENGINE_LOCK;
  if (!exclusiveRenameSupported()) return false;
  struct Restore { ~Restore() { exclusiveNaming=false; } } restore;
  exclusiveNaming=true;
  return remoteRename(from,to,&error);
}

bool remoteFilePresent(const std::string & pathUtf8)
{
  ENGINE_LOCK;
  if (!remoteConnected()) return false;
  try {
    std::unique_ptr<TRemoteFile> file(g_terminal->TryReadFile(FromU8(pathUtf8)));
    return file && !file->IsDirectory;
  } catch (...) { return false; }
}

bool remoteRename(const std::string & oldNameUtf8, const std::string & newNameUtf8, std::string * error)
{
  ENGINE_LOCK;
  if (!writeGuard::allow(true,guardedRemote(oldNameUtf8),error) ||
      !writeGuard::allow(true,guardedRemote(newNameUtf8),error)) return false;
  if (!remoteConnected()) { if (error) *error = "not connected"; return false; }
  try
  {
    TRemoteFile * rf = FindInListing(FromU8(oldNameUtf8));
    if (rf == nullptr) { if (error) *error = "file not in current listing"; return false; }
    if (rf->IsDirectory && AS().params.o.protocol == engine::Protocol::S3)     // the engine only says "Error renaming file"
    { if (error) *error = "Moving or renaming a folder is not supported on S3 (the files in it can be moved)."; return false; }
    g_lastTransferError.clear();
    g_userDeclined = false;
    g_terminal->RenameFile(rf, FromU8(newNameUtf8));
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; return false; }
    if (g_userDeclined) { if (error) *error = "Not renamed: \"" + newNameUtf8 + "\" already exists and was kept."; return false; }
    return true;
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return false; }
  catch (...) { if (error) *error = "unknown error"; return false; }
}

std::string remoteFileOctal(const std::string & nameUtf8)
{
  ENGINE_LOCK;
  if (!remoteConnected()) return std::string();
  std::unique_ptr<TRemoteFileList> owner;
  TRemoteFile * rf = !nameUtf8.empty() && nameUtf8.front()=='/' ? queuedFile(nameUtf8,owner) : FindInListing(FromU8(nameUtf8));
  if ((rf == nullptr) || (rf->Rights == nullptr)) return std::string();
  return ToU8(rf->Rights->Octal);
}

bool remoteChmod(const std::string & nameUtf8, const std::string & octalUtf8, bool recursive, std::string * error)
{
  ENGINE_LOCK;
  if (!writeGuard::allow(true,guardedRemote(nameUtf8),error)) return false;
  if (!remoteConnected()) { if (error) *error = "not connected"; return false; }
  try
  {
    TRemoteFile * rf = FindInListing(FromU8(nameUtf8));
    if (rf == nullptr) { if (error) *error = "file not in current listing"; return false; }
    TRemoteProperties props;
    props.Valid = TValidProperties() << vpRights;
    props.Rights.Octal = FromU8(octalUtf8);
    props.Recursive = recursive;   // apply to a directory's contents too
    g_lastTransferError.clear();
    g_terminal->ChangeFileProperties(UnixExcludeTrailingBackslash(rf->FullFileName), rf, &props);
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; return false; }
    return true;
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return false; }
  catch (...) { if (error) *error = "unknown error"; return false; }
}

//=== properties / links / server-side copy and move / information ==========
namespace {
bool AllDigits(const std::string & s)
{
  if (s.empty()) return false;
  for (char c : s) if (c < '0' || c > '9') return false;
  return true;
}
// Owner / group the way WinSCP's Properties dialog handles them (source/forms/Properties.cpp,
// TPropertiesDialog::LoadRemoteToken / StoreRemoteToken; the lists as in
// TCustomScpExplorerForm::SetProperties).
//
// A session that changes ownership by numeric id only (SFTP before version 4) shows a token as
// "name [id]" ("[id]" without a name) and accepts that form, a name it knows, or a number. Other
// sessions (SCP runs chown / chgrp) show and take the name as it is.
bool OwnershipById() { return g_terminal->IsCapable[fcGroupOwnerChangingByID]; }

UnicodeString ShowToken(const TRemoteToken & Token, bool byId)
{
  if (byId && Token.IDValid)
  {
    return Token.NameValid ? Token.Name + UnicodeString(L" [") + IntToStr(int(Token.ID)) + UnicodeString(L"]")
                           : UnicodeString(L"[") + IntToStr(int(Token.ID)) + UnicodeString(L"]");
  }
  return Token.Name;   // be it valid or not
}

// The users / groups to offer: what the server listed, plus those of the first 100 files of the
// current directory (`limit`), plus those of the files in question.
void KnownTokens(bool group, const std::vector<TRemoteFile *> & files, TRemoteTokenList & list, int limit = 100)
{
  const TRemoteTokenList * known = group ? g_terminal->Groups : g_terminal->Users;
  if (known != nullptr) for (int i = 0; i < known->Count(); i++) list.AddUnique(*known->Token(i));
  TRemoteFileList * Files = g_terminal->Files;
  if (Files != nullptr)
  {
    const int count = std::min(Files->Count, limit);
    for (int i = 0; i < count; i++) list.AddUnique(group ? Files->Files[i]->Group : Files->Files[i]->Owner);
  }
  for (TRemoteFile * f : files) list.AddUnique(group ? f->Group : f->Owner);
}

// A user / group id as typed: ASCII digits only, within what an id can be. WinSCP shows an id above
// 2^31 as a negative number ("nobody [-2]" on macOS) and takes it back that way; so does this.
// (Not TryStrToInt: a number beyond 32 bits must not wrap round to another id - 4294967296 is not root.)
bool ParseId(const UnicodeString & Text, unsigned int & ID)
{
  const int len = Text.Length();
  const bool negative = (len > 0) && (Text[1] == L'-');
  const int first = negative ? 2 : 1;
  if ((len < first) || (len - first + 1 > 10)) return false;
  unsigned long long v = 0;
  for (int i = first; i <= len; i++)
  {
    const wchar_t c = Text[i];
    if ((c < L'0') || (c > L'9')) return false;
    v = v * 10 + static_cast<unsigned int>(c - L'0');
  }
  if (negative) { if ((v == 0) || (v > 2147483648ULL)) return false; ID = static_cast<unsigned int>(-static_cast<long long>(v)); }
  else { if (v > 4294967295ULL) return false; ID = static_cast<unsigned int>(v); }
  return true;
}

// What was typed -> the token to send. Throws with WinSCP's messages.
TRemoteToken TokenOf(const std::string & s, bool group, TRemoteFile * file)
{
  TRemoteToken Result;
  UnicodeString Text = FromU8(s).Trim();
  if (Text.IsEmpty()) return Result;
  if (!OwnershipById()) { Result.Name = Text; return Result; }

  // Resolved against everything the session knows - the whole listing, not only what the dialog's
  // list shows - so that the same text means the same account for every file of a selection.
  TRemoteTokenList List;
  std::vector<TRemoteFile *> files; if (file != nullptr) files.push_back(file);
  KnownTokens(group, files, List, INT_MAX);
  auto unknown = [&]() {   // PROPERTIES_UNKNOWN_TOKEN
    throw Exception(UnicodeString(L"Current session allows changing ownership by UID only. It was not possible to resolve UID from account name \"") +
                    Text + UnicodeString(L"\". Specify UID explicitly instead."));
  };
  auto byId = [&](unsigned int ID, const UnicodeString & Name) {
    const TRemoteToken * Token = List.Find(ID);
    if (Token == nullptr) { Result.ID = ID; Result.Name = Name; }
    else Result = *Token;
  };
  const int IDStart = Text.LastDelimiter(UnicodeString(L"["));
  unsigned int ID;
  if ((IDStart > 0) && (Text[Text.Length()] == L']'))
  {
    if (!ParseId(Text.SubString(IDStart + 1, Text.Length() - IDStart - 1), ID))
      throw Exception(UnicodeString(group ? L"Enter valid group name." : L"Enter valid owner name."));   // PROPERTIES_INVALID_GROUP / _OWNER
    byId(ID, Text.SubString(1, IDStart - 1).Trim());
  }
  else
  {
    const TRemoteToken * Token = List.Find(Text);
    if (Token != nullptr) Result = *Token;
    else if (ParseId(Text, ID)) byId(ID, Text);
    else unknown();
  }
  // A name the session knows without an id (a server that lists names only): the engine would send
  // id 0 - root / wheel - for it. WinSCP has no such check; refusing is the only safe answer.
  if (!Result.IDValid) unknown();
  return Result;
}
// Common tail of the operations below: the engine reports most failures through the error query /
// extended-exception events (captured in g_lastTransferError) instead of throwing.
bool FinishOp(std::string * error)
{
  if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; return false; }
  return true;
}
std::string OpError(Exception & E) { return g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError; }
} // namespace

bool requestOwnershipList(OwnershipInfo & result)
{
  ENGINE_LOCK;
  if (!remoteConnected() || !g_terminal->IsCapable[fcUserGroupListing]) return false;
  try {
    g_lastTransferError.clear();
    auto * fs=g_terminal->GetFileSystemForCapability(fcUserGroupListing);
    if (!fs) return false;
    fs->LookupUsersGroups();
    result.byId=OwnershipById();
    for (bool group : {false,true}) {
      const auto * tokens=group ? g_terminal->Groups : g_terminal->Users;
      if (!tokens) continue;
      for (int i=0;i<tokens->Count();++i) {
        const auto text=ToU8(ShowToken(*tokens->Token(i),result.byId));
        if (!text.empty()) (group ? result.groups : result.owners).push_back(text);
      }
    }
    return g_lastTransferError.empty() && !result.groups.empty() && !result.owners.empty();
  } catch (...) { return false; }
}

OwnershipInfo remoteOwnership(const std::vector<std::string> & names)
{
  ENGINE_LOCK;
  OwnershipInfo r;
  if (!remoteConnected()) return r;
  try
  {
    r.byId = OwnershipById();
    std::vector<TRemoteFile *> files;
    for (const std::string & n : names) { TRemoteFile * f = FindInListing(FromU8(n)); if (f != nullptr) files.push_back(f); }
    // the value shown: the one all the files share (TRemoteProperties::CommonProperties), else nothing
    for (int group = 0; group < 2; group++)
    {
      bool common = !files.empty();
      for (size_t i = 1; common && i < files.size(); i++)
        common = (group ? files[i]->Group : files[i]->Owner) == (group ? files[0]->Group : files[0]->Owner);
      if (common) (group ? r.group : r.owner) = ToU8(ShowToken(group ? files[0]->Group : files[0]->Owner, r.byId));
      if (g_terminal->IsCapable[group ? fcGroupChanging : fcOwnerChanging])
      {
        TRemoteTokenList list;
        KnownTokens(group != 0, files, list);
        for (int i = 0; i < list.Count(); i++)
        {
          const std::string shown = ToU8(ShowToken(*list.Token(i), r.byId));
          if (!shown.empty()) (group ? r.groups : r.owners).push_back(shown);
        }
      }
    }
  }
  catch (...) {}
  return r;
}

bool s3Request(int session,S3Action action,const std::string &bucket,const std::string &key,
               const std::string &argument,S3Result &result,std::string &error,const S3Write &write)
{
  ENGINE_LOCK;
  result={};
  error="S3 request unavailable.";
  if (!remoteConnected() || AS().id!=session || AS().params.o.protocol!=Protocol::S3 ||
      bucket.empty() || bucket.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789.-")!=std::string::npos ||
      key.empty() || key.size()>1024 || key.find(char(0))!=std::string::npos ||
      argument.find(char(0))!=std::string::npos) return false;
  const auto guarded=[&](const std::string &name) {
    auto path="/"+bucket+"/"+name;
    if (path.back()=='/') path.pop_back();
    return writeGuard::allow(true,path,&error);
  };
  if ((action==S3Action::SetTags || action==S3Action::Restore) &&
      (!guarded(key) || write.match.empty() || write.match.find_first_of("\r\n")!=std::string::npos)) return false;
  if ((action==S3Action::Restore || action==S3Action::VersionStat || action==S3Action::SetTags ||
       action==S3Action::Tags) && (argument.size()>1024 ||
       argument.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_.~%")!=std::string::npos)) return false;
  if (action==S3Action::Copy && (argument.empty() || argument.size()>1024 ||
      !guarded(argument))) return false;
  if (action==S3Action::Remove && (argument.empty() || argument.find_first_of("\r\n")!=std::string::npos ||
      !guarded(key))) return false;
  try {
    auto *fs=dynamic_cast<TS3FileSystem*>(g_terminal->GetFileSystemForCapability(fcAclChangingFiles));
    if (!fs) return false;
    extern void runNativeS3(TS3FileSystem &,S3Action,const UnicodeString &,const std::string &,
                            const std::string &,S3Result &,const S3Write &);
    runNativeS3(*fs,action,FromU8(bucket),key,argument,result,write);
    error.clear();
    return true;
  } catch (Exception &e) { error=ExceptionToU8(e); }
    catch (...) { error="S3 operation failed."; }
  return false;
}

bool objectAcl(int session,const std::string &folder,const std::string &name,
               std::string &result,std::string &error,const std::string &body,const std::string &digest)
{
  ENGINE_LOCK;
  result.clear();
  if (!body.empty() && !writeGuard::allow(true,guardedChild(folder,name),&error)) return false;
  error="The S3 object is no longer selected.";
  if (!remoteConnected() || AS().id!=session || AS().params.o.protocol!=Protocol::S3 ||
      ToU8(g_terminal->CurrentDirectory)!=folder || name.empty() || name.find('/')!=std::string::npos)
    return false;
  try {
    auto *file=FindInListing(FromU8(name));
    if (!file || file->IsDirectory || ToU8(file->FileName)!=name) return false;
    auto *fs=dynamic_cast<TS3FileSystem*>(g_terminal->GetFileSystemForCapability(fcAclChangingFiles));
    if (!fs) return false;
    const auto xml=fs->NativeObjectAcl(file,RawByteString(body.c_str()),digest.empty()?nullptr:digest.c_str());
    result.assign(xml.c_str(),xml.Length());
    error.clear();
    return true;
  } catch (Exception &e) { error=ExceptionToU8(e); }
    catch (...) { error="Cannot access object ACL."; }
  return false;
}

bool remoteSetProperties(const std::string & nameUtf8, const RemoteProps & p, std::string * error)
{
  ENGINE_LOCK;
  if (!writeGuard::allow(true,guardedRemote(nameUtf8),error)) return false;
  if (!remoteConnected()) { if (error) *error = "not connected"; return false; }
  if (p.setRights)
  {
    bool valid = (p.octal.size() == 3 || p.octal.size() == 4);
    for (char c : p.octal) if (c < '0' || c > '7') valid = false;
    if (!valid) { if (error) *error = "Invalid permissions \"" + p.octal + "\": use three or four octal digits, e.g. 644."; return false; }
  }
  if ((p.setOwner && p.owner.empty()) || (p.setGroup && p.group.empty())) { if (error) *error = "Owner and group cannot be empty."; return false; }
  if (p.setRights && !g_terminal->IsCapable[fcModeChanging]) { if (error) *error = "The server does not support changing permissions."; return false; }
  if (p.setOwner && !g_terminal->IsCapable[fcOwnerChanging]) { if (error) *error = "The server does not support changing the owner."; return false; }
  if (p.setGroup && !g_terminal->IsCapable[fcGroupChanging]) { if (error) *error = "The server does not support changing the group."; return false; }
  try
  {
    std::unique_ptr<TRemoteFileList> listing;
    const bool absolute=!nameUtf8.empty() && nameUtf8.front()=='/';
    TRemoteFile *rf=absolute ? queuedFile(nameUtf8,listing) : FindInListing(FromU8(nameUtf8));
    if (!rf || (absolute && (rf->IsSymLink || p.recursive))) {
      if (error) *error="Missing or unsafe property target";
      return false;
    }
    TRemoteProperties props;
    TValidProperties valid;
    if (p.setTime) {
      if (!g_terminal->IsCapable[fcTimestampChanging] || p.recursive || rf->IsSymLink ||
          p.modified<0 || p.modified>4294967295LL) {
        if (error) *error="Unsupported modification time or target";
        return false;
      }
      valid << vpModification;
      props.Modification=p.modified;
    }
    if (p.setRights) { valid << vpRights; props.Rights.Octal = FromU8(p.octal); props.AddXToDirectories = p.addXToDirs; }
    if (p.setOwner) { valid << vpOwner; props.Owner = TokenOf(p.owner, false, rf); }
    if (p.setGroup) { valid << vpGroup; props.Group = TokenOf(p.group, true, rf); }
    // blanks only: nothing to send (an unset token would go out as id 0 or as an empty name)
    if ((p.setOwner && !props.Owner.IsSet) || (p.setGroup && !props.Group.IsSet)) { if (error) *error = "Owner and group cannot be empty."; return false; }
    if (valid.Empty()) return true;
    props.Valid = valid;
    props.Recursive = p.recursive;
    g_lastTransferError.clear();
    const UnicodeString full = UnixExcludeTrailingBackslash(rf->FullFileName);
    // SCP runs "chmod -R <mode>" and only then gives the top directory its x back: with a mode
    // without x (644, the usual one for files) chmod locks itself out of the directory on the first
    // step and nothing below is changed. Directories first (with x), then everything else.
    if (p.setRights && p.recursive && p.addXToDirs && rf->IsDirectory && AS().params.o.protocol == engine::Protocol::Scp)
    {
      TRights dirRights = props.Rights; dirRights.AddExecute();
      const UnicodeString q = UnicodeString(L"\"") + DelimitStr(full) + UnicodeString(L"\"");   // as the engine quotes paths
      const UnicodeString cmd =
        UnicodeString(L"find ") + q + UnicodeString(L" -type d -exec chmod ") + dirRights.Octal + UnicodeString(L" {} + && find ") + q +
        UnicodeString(L" ! -type d ! -type l -exec chmod ") + props.Rights.Octal + UnicodeString(L" {} +");
      g_terminal->AnyCommand(cmd, nullptr);
      if (!FinishOp(error)) return false;
      props.Valid = valid - (TValidProperties() << vpRights);     // owner / group, if any, the usual way
      if (props.Valid.Empty()) { g_terminal->ReadDirectory(true); return true; }
    }
    g_terminal->ChangeFileProperties(full, rf, &props);
    return FinishOp(error);
  }
  catch (Exception & E) { if (error) *error = OpError(E); return false; }
  catch (...) { if (error) *error = g_lastTransferError.empty() ? "unknown error" : g_lastTransferError; return false; }
}

bool remoteCreateLink(const std::string & nameUtf8, const std::string & targetUtf8, bool symbolic, std::string * error)
{
  ENGINE_LOCK;
  if (!writeGuard::allow(true,guardedRemote(nameUtf8),error)) return false;
  if (!remoteConnected()) { if (error) *error = "not connected"; return false; }
  if (!symbolic && !writeGuard::allow(true,guardedRemote(targetUtf8),error)) return false;
  if (nameUtf8.empty() || targetUtf8.empty()) { if (error) *error = "The link name and its target cannot be empty."; return false; }
  if (!g_terminal->IsCapable[symbolic ? fcSymbolicLink : fcHardLink])
  { if (error) *error = symbolic ? "The server does not support symbolic links." : "The server does not support hard links."; return false; }
  try
  {
    g_lastTransferError.clear();
    g_terminal->CreateLink(FromU8(nameUtf8), FromU8(targetUtf8), symbolic);
    return FinishOp(error);
  }
  catch (Exception & E) { if (error) *error = OpError(E); return false; }
  catch (...) { if (error) *error = g_lastTransferError.empty() ? "unknown error" : g_lastTransferError; return false; }
}

namespace {
bool CopyOrMove(bool move, const std::string & nameUtf8, const std::string & targetDirUtf8, const std::string & newNameUtf8, std::string * error)
{
  ENGINE_LOCK;
  if ((move && !writeGuard::allow(true,guardedRemote(nameUtf8),error)) ||
      !writeGuard::allow(true,guardedChild(targetDirUtf8,newNameUtf8.empty()?nameUtf8:newNameUtf8),error)) return false;
  if (!engine::remoteConnected()) { if (error) *error = "not connected"; return false; }
  if (targetDirUtf8.empty()) { if (error) *error = "The target directory cannot be empty."; return false; }
  if (!g_terminal->IsCapable[move ? fcRemoteMove : fcRemoteCopy])
  { if (error) *error = move ? "The server does not support moving files." : "The server does not support duplicating files."; return false; }
  try
  {
    TRemoteFile * rf = FindInListing(FromU8(nameUtf8));
    if (rf == nullptr) { if (error) *error = "file not in current listing"; return false; }
    const UnicodeString full = UnixExcludeTrailingBackslash(rf->FullFileName);
    const UnicodeString target = UnixIncludeTrailingBackslash(FromU8(targetDirUtf8));
    const UnicodeString newName = newNameUtf8.empty() ? UnixExtractFileName(full) : FromU8(newNameUtf8);
    if ((target + newName) == full) { if (error) *error = "The source and the target are the same file."; return false; }
    // Moving/copying a directory into itself would never end (or destroy it).
    if (rf->IsDirectory && (target + newName + UnicodeString(L"/")).SubString(1, full.Length() + 1) == (full + UnicodeString(L"/")))
    { if (error) *error = "A directory cannot be copied or moved into itself."; return false; }
    // SFTP duplicates with the copy-data extension, which works on one file at a time (on a
    // directory it left an empty file under the new name and failed); S3 has no folder copy either.
    const engine::Protocol proto = AS().params.o.protocol;
    if (!move && rf->IsDirectory && (proto == engine::Protocol::Sftp || proto == engine::Protocol::S3))
    { if (error) *error = "Duplicating a directory is not supported with this protocol. Duplicate the files in it instead."; return false; }
    if (move && rf->IsDirectory && proto == engine::Protocol::S3)
    { if (error) *error = "Moving or renaming a folder is not supported on S3 (the files in it can be moved)."; return false; }
    std::unique_ptr<TStrings> files(new TStringList());
    files->AddObject(full, rf);
    g_lastTransferError.clear();
    g_userDeclined = false;
    // the "file mask" is the new name: a mask without wildcards replaces the name as a whole
    bool ok = move ? g_terminal->MoveFiles(files.get(), target, newName, false)
                   : g_terminal->CopyFiles(files.get(), target, newName, false);
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; return false; }
    if (g_userDeclined)
    { if (error) *error = "\"" + ToU8(target + newName) + "\" already exists and was kept."; return false; }
    if (!ok && error) *error = move ? "The file could not be moved." : "The file could not be duplicated.";
    return ok;
  }
  catch (Exception & E) { if (error) *error = OpError(E); return false; }
  catch (...) { if (error) *error = g_lastTransferError.empty() ? "unknown error" : g_lastTransferError; return false; }
}
} // namespace

bool remoteDuplicate(const std::string & nameUtf8, const std::string & targetDirUtf8, const std::string & newNameUtf8, std::string * error)
{ return CopyOrMove(false, nameUtf8, targetDirUtf8, newNameUtf8, error); }
bool remoteMoveTo(const std::string & nameUtf8, const std::string & targetDirUtf8, const std::string & newNameUtf8, std::string * error)
{ return CopyOrMove(true, nameUtf8, targetDirUtf8, newNameUtf8, error); }

bool remoteCapable(Capability capability)
{
  ENGINE_LOCK;
  if (!remoteConnected()) return false;
  TFSCapability c = fcModeChanging;
  switch (capability)
  {
    case Capability::ChangeMode: c = fcModeChanging; break;
    case Capability::ChangeOwner: c = fcOwnerChanging; break;
    case Capability::ChangeGroup: c = fcGroupChanging; break;
    case Capability::SymbolicLink: c = fcSymbolicLink; break;
    case Capability::HardLink: c = fcHardLink; break;
    case Capability::RemoteCopy: c = fcRemoteCopy; break;
    case Capability::RemoteMove: c = fcRemoteMove; break;
    case Capability::SpaceAvailable: c = fcCheckingSpaceAvailable; break;
    case Capability::Rename: c = fcRename; break;
    case Capability::ChangeTime: c = fcTimestampChanging; break;
    case Capability::AnyCommand: c = fcAnyCommand; break;
  }
  try { return g_terminal->IsCapable[c]; } catch (...) { return false; }
}

bool storageBlocks(const std::string & root, const std::function<void(const std::string &)> & line)
{
  ENGINE_LOCK;
  if (!remoteConnected() || g_lastParams.o.protocol!=Protocol::Scp || !remoteCapable(Capability::AnyCommand) ||
      root.empty() || root.front()!='/' || root.find_first_of("\r\n")!=std::string::npos ||
      root.find('\0')!=std::string::npos) return false;
  std::string quoted = "'";
  for (char c : root) {
    if (c=='\'') quoted += "'\\''";
    else quoted += c;
  }
  quoted += "'";
  // stat never dereferences symlinks here. NUL records are hex encoded so even
  // newlines and shell output markers in child names cannot split a response.
  const auto cmd = "LC_ALL=C; export LC_ALL; (find " + quoted +
      " -exec stat --printf='%b %s %h %f %d:%i %Y %n\\0' -- {} + && printf 'DONE\\0') | od -An -v -tx1";
  try {
    g_lastTransferError.clear();
    bool ok=true;
    g_terminal->AnyCommand(FromU8(cmd),[&](const UnicodeString & value, TCaptureOutputType kind) {
      if (kind==cotOutput) line(ToU8(value));
      else if (kind==cotError || (kind==cotExitCode && ToU8(value)!="0")) ok=false;
    });
    return ok && g_lastTransferError.empty();
  } catch (...) { return false; }
}

bool commandAvailable(int session)
{
  ENGINE_LOCK;
  return session>0 && session==activeSessionId() && remoteConnected() && sessionWriteAllowed() &&
    g_lastParams.o.protocol==Protocol::Scp && remoteCapable(Capability::AnyCommand);
}

std::string commandHost(int session)
{
  ENGINE_LOCK;
  if (!commandAvailable(session)) return {};
  return g_lastParams.o.host+":"+std::to_string(g_lastParams.o.port);
}

CommandResult runCommand(int session,const std::string &directory,const std::vector<std::string> &argv)
{
  ENGINE_LOCK;
  CommandResult result;
  auto valid=[](const std::string &s) {
    return s.find_first_of("\r\n")==std::string::npos && s.find('\0')==std::string::npos;
  };
  if (argv.empty() || argv.front().empty() || argv.front().front()!='/' || directory.empty() ||
      directory.front()!='/' || !valid(directory) || !commandAvailable(session)) return result;
  auto quote=[](const std::string &s) {
    std::string out="'";
    for (char c:s) {
      if (c=='\'') out+="'\\''";
      else out+=c;
    }
    return out+"'";
  };
  std::string line="(cd "+quote(directory)+" && exec";
  for (const auto &s:argv) {
    if (!valid(s)) return result;
    line+=" "+quote(s);
  }
  line+=" </dev/null)";
  try {
    g_terminal->AnyCommand(FromU8(line),[&](const UnicodeString &value,TCaptureOutputType type) {
      const auto data=ToU8(value);
      if (type==cotExitCode) result.code=std::stoi(data);
      else {
        auto &stream=type==cotError ? result.errors : result.output;
        if (stream.size()<65536) stream+=data.substr(0,65536-stream.size())+"\n";
      }
    });
  } catch (...) { /* The SCP backend also throws for a captured nonzero exit code. */ }
  return result;
}

bool remoteSpaceAvailable(const std::string & pathUtf8, SpaceInfo & info, std::string * error)
{
  ENGINE_LOCK;
  info = SpaceInfo();
  if (!remoteConnected()) { if (error) *error = "not connected"; return false; }
  if (!g_terminal->IsCapable[fcCheckingSpaceAvailable]) { if (error) *error = "The server does not tell how much space is available."; return false; }
  try
  {
    TSpaceAvailable sa;
    g_lastTransferError.clear();
    g_terminal->SpaceAvailable(FromU8(pathUtf8.empty() ? std::string("/") : pathUtf8), sa);
    if (!FinishOp(error)) return false;
    info.total = sa.BytesOnDevice; info.unused = sa.UnusedBytesOnDevice;
    info.totalForUser = sa.BytesAvailableToUser; info.unusedForUser = sa.UnusedBytesAvailableToUser;
    return true;
  }
  catch (Exception & E) { if (error) *error = OpError(E); return false; }
  catch (...) { if (error) *error = g_lastTransferError.empty() ? "unknown error" : g_lastTransferError; return false; }
}

SessionInformation sessionInformation()
{
  ENGINE_LOCK;
  SessionInformation out;
  if (!remoteConnected()) return out;
  try
  {
    const TSessionInfo & si = g_terminal->GetSessionInfo();
    const TFileSystemInfo & fi = g_terminal->GetFileSystemInfo(true);
    auto row = [](std::vector<InfoRow> & to, const char * label, const UnicodeString & v) {
      if (!v.IsEmpty()) to.push_back(InfoRow{ label, ToU8(v) });
    };
    out.protocol = ToU8(fi.ProtocolName);
    out.encrypted = !si.SecurityProtocolName.IsEmpty();
    out.loginSecs = SecondsOf(si.LoginTime);
    row(out.session, "Session protocol", si.ProtocolName);
    row(out.session, "File transfer protocol", fi.ProtocolName);
    row(out.session, "Cryptographic protocol", si.SecurityProtocolName);
    if (si.CSCipher == si.SCCipher) row(out.session, "Encryption algorithm", si.CSCipher);
    else { row(out.session, "Encryption algorithm (client to server)", si.CSCipher); row(out.session, "Encryption algorithm (server to client)", si.SCCipher); }
    if (si.CSCompression == si.SCCompression) row(out.session, "Compression", si.CSCompression);
    else { row(out.session, "Compression (client to server)", si.CSCompression); row(out.session, "Compression (server to client)", si.SCCompression); }
    row(out.session, "SSH protocol version", si.SshVersionString);
    row(out.session, "SSH implementation", si.SshImplementation);
    row(out.session, "Server host key fingerprint (SHA-256)", si.HostKeyFingerprintSHA256);
    row(out.session, "Server host key fingerprint (MD5)", si.HostKeyFingerprintMD5);
    row(out.session, "Certificate fingerprint (SHA-256)", si.CertificateFingerprintSHA256);
    row(out.session, "Certificate fingerprint (SHA-1)", si.CertificateFingerprintSHA1);
    row(out.session, "Remote system", fi.RemoteSystem);
    struct { const char * label; TFSCapability cap; } caps[] = {
      { "Can change permissions", fcModeChanging },
      { "Can change owner", fcOwnerChanging },
      { "Can change group", fcGroupChanging },
      { "Can execute arbitrary command", fcAnyCommand },
      { "Can create symbolic link", fcSymbolicLink },
      { "Can create hard link", fcHardLink },
      { "Can lookup user groups", fcUserGroupListing },
      { "Can duplicate remote files", fcRemoteCopy },
      { "Can move remote files", fcRemoteMove },
      { "Can check available space", fcCheckingSpaceAvailable },
      { "Can calculate file checksum", fcCalculatingChecksum },
      { "Native text (ASCII) mode transfers", fcNativeTextMode },
      { "Can resume transfers", fcResumeSupport },
      { "Can lock files", fcLocking },
    };
    for (const auto & c : caps) out.capabilities.push_back(InfoRow{ c.label, fi.IsCapable[c.cap] ? "Yes" : "No" });
    out.additional = ToU8(fi.AdditionalInfo);
  }
  catch (...) {}
  return out;
}

//=== directory synchronization =============================================
namespace {
TSynchronizeChecklist * g_checklist = nullptr;
std::string syncMask, syncLocalRoot, syncRemoteRoot;
}

std::vector<SyncItem> synchronizeCollect(const std::string & localDir, const std::string & remoteDir,
                                         int mode, bool del, std::string * error, bool subdirs,
                                         const std::string & exclusions, ScpRetry * retry,
                                         const std::vector<std::string> *selection)
{
  ENGINE_LOCK;
  std::vector<SyncItem> out;
  if (!remoteConnected()) { if (error) *error = "not connected"; return out; }
  synchronizeRelease();
  {
    std::error_code ec;      // the engine compares a missing local directory as an empty one
    if (!std::filesystem::is_directory(localDir, ec)) { if (error) *error = "The local directory \"" + localDir + "\" does not exist."; return out; }
  }
  try
  {
    TTerminal::TSynchronizeMode m = (mode == 1) ? TTerminal::smLocal : (mode == 2) ? TTerminal::smBoth : TTerminal::smRemote;
    int params = TTerminal::spNoConfirmation | (subdirs ? TTerminal::spSubDirs : TTerminal::spNoRecurse);
    if (del && mode != 2) params |= TTerminal::spDelete;
    g_lastTransferError.clear();
    TCopyParamType cp; FillCopyParam(cp);
    syncLocalRoot=localDir;
    syncRemoteRoot=remoteDir;
    if (!exclusions.empty()) {
      syncMask = ToU8(cp.IncludeFileMask.Masks);
      syncMask += syncMask.find('|') == std::string::npos ? " | " : "; ";
      syncMask += exclusions;
      cp.IncludeFileMask.Masks = FromU8(syncMask);
      cp.IncludeFileMask.SetRoots(FromU8(localDir),FromU8(remoteDir));
    }
    struct ResetRetry { ~ResetRetry() { winscp::retryDirection = {}; } } resetRetry;
    if (g_terminal->FSProtocol == cfsSCP && retry && retry->pending()) {
      winscp::retryDirection = [retry](const UnicodeString & local, const UnicodeString & remote,
                                        long long localSize, long long remoteSize) {
        return retry->direction(ToU8(local), ToU8(remote), localSize, remoteSize);
      };
    }
    TSynchronizeOptions options;
    if (selection) {
      if (selection->empty()) throw Exception(UnicodeString(L"Select files first."));
      auto *names=new TStringList();
      options.Filter=names;
      names->CaseSensitive=true;
      for (const auto &name:*selection) names->Add(FromU8(name));
      names->Sort();
    }
    g_checklist = g_terminal->SynchronizeCollect(FromU8(localDir), FromU8(remoteDir), m, &cp, params, nullptr, selection?&options:nullptr);
    if (g_checklist != nullptr)
      for (int i = 0; i < g_checklist->Count; i++)
      {
        const TSynchronizeChecklist::TItem * it = g_checklist->Item[i];
        // The checklist also carries what the engine noticed but will NOT do with these options
        // (e.g. files that exist only on the target when "delete" is off): unchecked items.
        // SynchronizeApply skips them, so they are not changes to show.
        if (!it->Checked) continue;
        // A recursive deletion bypasses transfer masks and could remove protected descendants.
        if (!exclusions.empty() && it->IsDirectory &&
            (it->Action == TSynchronizeChecklist::saDeleteLocal || it->Action == TSynchronizeChecklist::saDeleteRemote)) {
          g_checklist->Update(it, false, it->Action);
          continue;
        }
        SyncItem si;
        switch (it->Action)
        {
          case TSynchronizeChecklist::saUploadNew: case TSynchronizeChecklist::saUploadUpdate: si.action = directorySync::Action::CopyRight; break;
          case TSynchronizeChecklist::saDownloadNew: case TSynchronizeChecklist::saDownloadUpdate: si.action = directorySync::Action::CopyLeft; break;
          case TSynchronizeChecklist::saDeleteRemote: si.action = directorySync::Action::DeleteRight; break;
          case TSynchronizeChecklist::saDeleteLocal: si.action = directorySync::Action::DeleteLeft; break;
          default: si.action = directorySync::Action::Unknown; break;
        }
        // The name with its directory below the synchronized one ("sub/deep/x.txt"): a checklist of a
        // tree otherwise lists same-named files of different directories alike.
        {
          const bool viaRemote = it->IsRemoteOnly();
          std::string dir = ToU8(viaRemote ? it->Info2.Directory : it->Info1.Directory);   // 1 = local, 2 = remote
          const std::string base = viaRemote ? remoteDir : localDir;
          std::string rel;
          if (dir.size() > base.size() && dir.compare(0, base.size(), base) == 0) rel = dir.substr(base.size());
          while (!rel.empty() && rel.front() == '/') rel.erase(0, 1);
          while (!rel.empty() && rel.back() == '/') rel.pop_back();
          si.name = rel.empty() ? ToU8(it->GetFileName()) : rel + "/" + ToU8(it->GetFileName());
        }
        if (selection) {
          const auto top=si.name.substr(0,si.name.find('/'));
          if (std::find(selection->begin(),selection->end(),top)==selection->end()) {
            g_checklist->Update(it,false,it->Action);
            continue;
          }
        }
        si.isDir = it->IsDirectory;
        if (!si.isDir && (!it->RemoteFile || !it->RemoteFile->IsSymLink)) {
          si.checklistIndex=i;
          si.modified=SecondsOf(it->IsRemoteOnly()?it->Info2.Modification:it->Info1.Modification);
        }
        if (it->Action == TSynchronizeChecklist::saUploadNew ||
            (it->Action == TSynchronizeChecklist::saDownloadNew && it->RemoteFile && !it->RemoteFile->IsSymLink))
          si.newFileIndex = i;
        si.size = it->IsDirectory ? 0 : it->GetSize();
        if (!si.isDir && it->Action==TSynchronizeChecklist::saDeleteRemote) si.size=it->Info2.Size;
        if (!si.isDir && it->Action==TSynchronizeChecklist::saDeleteLocal) si.size=it->Info1.Size;
        out.push_back(si);
      }
    // a directory that cannot be read is reported, not thrown: without this it compared as empty
    if (error && !g_lastTransferError.empty()) { *error = g_lastTransferError; synchronizeRelease(); out.clear(); }
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); synchronizeRelease(); }
  catch (...) { if (error) *error = "unknown error"; synchronizeRelease(); }
  return out;
}

// SCP needs an entry with its parent directory attached to resolve FullFileName.
static std::unique_ptr<TRemoteFile> historyEntry(const UnicodeString & full)
{
  const auto parent = UnixExcludeTrailingBackslash(UnixExtractFilePath(full));
  std::unique_ptr<TRemoteFileList> listing(g_terminal->CustomReadDirectoryListing(parent, false));
  auto * file = listing ? listing->FindFile(UnixExtractFileName(full)) : nullptr;
  return std::unique_ptr<TRemoteFile>(file ? file->Duplicate(true) : nullptr);
}

bool canReplaceLink() {
  ENGINE_LOCK;
  return remoteConnected() && g_terminal->FSProtocol==cfsSFTP && remoteCapable(Capability::SymbolicLink);
}

std::string remoteLinkText(const std::string & path) {
  ENGINE_LOCK;
  if (!canReplaceLink()) return {};
  try {
    auto file=historyEntry(FromU8(path));
    if (!file || !file->IsSymLink) return {};
    if (file->LinkTo.IsEmpty()) {
      TRemoteFile * target=nullptr;
      try { g_terminal->GetFileSystemForCapability(fcSymbolicLink)->ReadSymlink(file.get(),target); }
      catch (...) {} // READLINK may succeed even when STAT of the target fails.
      delete target;
    }
    return ToU8(file->LinkTo);
  } catch (...) { return {}; }
}

bool replaceRemoteLink(const std::string & path, const std::string & temporary,
                       const std::string & expected, const std::string & target) {
  ENGINE_LOCK;
  if (!writeGuard::allow(true,path,nullptr) ||
      !writeGuard::allow(true,temporary,nullptr)) return false;
  if (expected.empty() || target.empty() || remoteLinkText(path)!=expected) return false;
  const auto old=FromU8(path), tmp=FromU8(temporary);
  if (UnixExtractFilePath(old)!=UnixExtractFilePath(tmp) || tmp==old) return false;
  bool created=false;
  try {
    auto * fs=g_terminal->GetFileSystemForCapability(fcSymbolicLink);
    fs->CreateLink(tmp,FromU8(target),true);
    created=true;
    if (remoteLinkText(temporary)==target && remoteLinkText(path)==expected) {
      const bool previous=g_terminal->SessionData->UsePosixRename;
      g_terminal->SessionData->UsePosixRename=true;
      try { fs->RenameFile(tmp,nullptr,old,true); }
      catch (...) { g_terminal->SessionData->UsePosixRename=previous; throw; }
      g_terminal->SessionData->UsePosixRename=previous;
      return remoteLinkText(path)==target;
    }
  } catch (...) {}
  // Never fall back to unlinking the original when posix-rename is refused.
  try {
    if (created && remoteLinkText(temporary)==target) {
      auto file=historyEntry(tmp);
      int flags=dfNoRecursive | dfForceDelete;
      if (file && file->IsSymLink) g_terminal->DeleteFile(tmp,file.get(),&flags);
    }
  } catch (...) {}
  return false;
}

// Compare on the remote side immediately before installation. Crontab has no
// atomic compare-and-swap. Never interpolate a command line or a user name.
ResourceProbe userCron(int sessionId,std::string expected,std::string encoded,const std::function<bool()> &cancel)
{
  const bool write=!expected.empty();
  if ((!write && !encoded.empty()) || (write && (expected.size()!=64 ||
      expected.find_first_not_of("0123456789abcdef")!=std::string::npos)) ||
      encoded.size()>32768 || encoded.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/=")!=std::string::npos)
    return {};
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock || credentialsLocked || !Configuration || Configuration->Logging || getenv("WINSCP_SESSIONLOG") ||
      !remoteConnected() || sessionId<=0 || sessionId!=activeSessionId() || (write && !sessionWriteAllowed())) return {};
  auto params=AS().params;
  if (!params.valid || params.interactive || params.hostKey.IsEmpty() ||
      (params.o.protocol!=Protocol::Sftp && params.o.protocol!=Protocol::Scp)) return {};
  params.o.protocol=Protocol::Scp;
  return [params,expected,encoded,cancel,sessionId,write]() -> std::vector<std::string> {
    if (cancel() || credentialsLocked) return {};
    try {
      auto connection=openPrivateTerminal(params,true,15);
      if (!connection->term->IsCapable[fcAnyCommand]) return {"unsupported"};
      const std::string script=R"PY(import base64,hashlib,os,pwd,shutil,subprocess,sys
def stop(reason):
    print(reason)
    sys.exit()
if not shutil.which("crontab"): stop("unsupported")
def read():
    p=subprocess.run(["crontab","-l"],capture_output=True,timeout=8)
    if not p.returncode: return p.stdout
    if p.stderr.strip()==b"no crontab for "+os.fsencode(pwd.getpwuid(os.getuid()).pw_name): return b""
    stop("denied")
def digest(data): return hashlib.sha256(data).hexdigest()
data=read()
if sys.argv[1]:
    if digest(data)!=sys.argv[1]: stop("changed")
    new=base64.b64decode(sys.stdin.buffer.read(),validate=True)
    if subprocess.run(["crontab","-"],input=new,capture_output=True,timeout=8).returncode: stop("rejected")
    data=read()
    if data!=new: stop("unknown")
if len(data)>24576: stop("limit")
print(digest(data))
body=base64.b64encode(data).decode()
for n in range(0,len(body),128): print(body[n:n+128])
print("end")
)PY";
      std::string command="if command -v python3 >/dev/null 2>&1; then printf %s '"+encoded+
        "' | LC_ALL=C python3 -I -c 'exec(\"";
      for (char ch:script) {
        if (ch=='\n') command+="\\n";
        else {
          if (ch=='"') command+='\\';
          command+=ch;
        }
      }
      command+="\")' '"+expected+"' 2>/dev/null; else echo unsupported; fi; :";
      {
        std::unique_lock<std::recursive_mutex> guard(g_engineMutex,std::try_to_lock);
        if (!guard || cancel() || credentialsLocked || !remoteConnected() || sessionId!=activeSessionId() ||
            (write && !sessionWriteAllowed())) return {"blocked"};
      }
      std::vector<std::string> lines;
      connection->term->AnyCommand(FromU8(command),[&](const UnicodeString &line,TCaptureOutputType type) {
        if (cancel() || credentialsLocked) throw Exception(UnicodeString(L"Cancelled"));
        if (type==cotOutput && line.Length()<=128 && lines.size()<259) lines.push_back(ToU8(line));
      });
      return lines;
    } catch (...) {return {};}
  };
}

LogProbe containerLogProbe(int sessionId,ServerItem item)
{
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock || credentialsLocked || !Configuration || Configuration->Logging || getenv("WINSCP_SESSIONLOG") ||
      !remoteConnected() || sessionId<=0 || sessionId!=activeSessionId() || item.identity.size()!=64 ||
      item.identity.find_first_not_of("0123456789abcdef")!=std::string::npos) return {};
  auto params=AS().params;
  if (!params.valid || params.interactive || params.hostKey.IsEmpty() ||
      (params.o.protocol!=Protocol::Sftp && params.o.protocol!=Protocol::Scp)) return {};
  params.o.protocol=Protocol::Scp;
  return [params,item,connection=std::shared_ptr<ParConn>()](std::int64_t) mutable -> LogChunk {
    if (credentialsLocked) return {};
    try {
      if (!connection) connection=openPrivateTerminal(params,true,45);
      auto *term=connection->term.get();
      if (!term->Active || !term->IsCapable[fcAnyCommand]) return {};
      const std::string docker="LC_ALL=C docker --host unix:///var/run/docker.sock container ";
      // Only a validated full ID is interpolated. A bounded encoded frame keeps
      // arbitrary bytes and partial UTF-8 out of the SSH line protocol.
      const std::string query=docker+"inspect --format '{{.Id}}|{{.Name}}|{{.State.StartedAt}}' "+
        item.identity+" 2>/dev/null && { "+docker+"logs --tail 200 "+item.identity+
        " 2>&1 && printf '\\nFSC_OK' || printf '\\nFSC_NO'; } | tail -c 65544 | base64 | fold -w 76; :";
      LogChunk result;
      term->AnyCommand(FromU8(query),[&](const UnicodeString &line,TCaptureOutputType type) {
        if (credentialsLocked || line.Length()>1024 || result.bytes.size()>88000) throw Exception(UnicodeString(L"Cancelled"));
        if (type!=cotOutput) return;
        if (result.identity.empty()) result.identity=ToU8(line);
        else result.bytes+=ToU8(line);
      });
      auto prefix=item.identity+"|/"+item.name+"|";
      if (result.identity.compare(0,prefix.size(),prefix)!=0 || result.bytes.empty()) return {};
      result.total=result.bytes.size();
      return result;
    } catch (...) {return {};}
  };
}

// Owned and destroyed by the single reader thread of a log viewer.
LogProbe logProbe(int sessionId,const std::string &path)
{
  std::unique_lock<std::recursive_mutex> lock(g_engineMutex,std::try_to_lock);
  if (!lock || credentialsLocked || !Configuration || Configuration->Logging || getenv("WINSCP_SESSIONLOG") || path.empty() || path.front()!='/' ||
      path.find_first_of("\r\n")!=std::string::npos || path.find('\0')!=std::string::npos) return {};
  for (const auto &session:g_sess) {
    if (session->id!=sessionId || !session->term || !session->term->Active) continue;
    const auto params=session->params;
    if (!params.valid || params.interactive || params.hostKey.IsEmpty() ||
        (params.o.protocol!=Protocol::Sftp && params.o.protocol!=Protocol::Scp)) return {};
    return [params,path,connection=std::shared_ptr<ParConn>()](std::int64_t next) mutable -> LogChunk {
      constexpr std::int64_t limit=65536;
      if (credentialsLocked) return {};
      try {
        if (!connection) connection=openPrivateTerminal(params,true);
        auto *term=connection->term.get();
        if (!term->Active) return {};
        LogChunk out;
        auto length=[&] {
          out.offset=(next<0 || next>out.total)?std::max<std::int64_t>(0,out.total-limit):next;
          return std::min(limit,out.total-out.offset);
        };
        g_lastTransferError.clear();
        if (term->FSProtocol==cfsSFTP) {
          const auto full=FromU8(path);
          const auto dir=UnixExcludeTrailingBackslash(UnixExtractFilePath(full));
          std::unique_ptr<TRemoteFileList> listing(term->CustomReadDirectoryListing(dir,false));
          auto *file=listing?listing->FindFile(UnixExtractFileName(full)):nullptr;
          if (!file || file->IsDirectory || file->IsSymLink || file->Size<0) return {};
          out.total=file->Size;
          const auto bytes=length();
          if (!bytes) return out;
          TStringList files;
          files.AddObject(full,file);
          TCopyParamType cp;
          FillPlainCopyParam(cp);
          cp.TransferMode=tmBinary;
          cp.PartOffset=out.offset;
          cp.PartSize=bytes;
          cp.OnTransferOut=[&](TObject *,const unsigned char *data,std::size_t size) {
            if (size && size<=std::size_t(limit)-out.bytes.size())
              out.bytes.append(reinterpret_cast<const char*>(data),size);
          };
          if (!term->CopyToLocal(&files,L"/",&cp,cpNoConfirmation,nullptr) ||
              !g_lastTransferError.empty() || out.bytes.size()!=std::size_t(bytes)) return {};
          return out;
        }
        if (term->FSProtocol!=cfsSCP || !term->IsCapable[fcAnyCommand]) return {};
        std::string name="'";
        for (char ch:path) {if (ch=='\'') name+="'\\''";else name+=ch;}
        name+="'";
        std::string stat;
        term->AnyCommand(FromU8("test -f "+name+" && test ! -L "+name+" && stat -c '%s %d:%i' -- "+name),
          [&](const UnicodeString &v,TCaptureOutputType kind){if (kind==cotOutput) stat=ToU8(v);});
        const auto split=stat.find(' ');
        if (split==std::string::npos) return {};
        out.total=std::stoll(stat.substr(0,split));
        if (out.total<0) return {};
        out.identity=stat.substr(split+1);
        const auto bytes=length();
        if (!bytes) return out;
        bool bad=false;
        int high=-1;
        const auto cmd="od -An -v -tx1 -j "+std::to_string(out.offset)+" -N "+std::to_string(bytes)+" -- "+name;
        term->AnyCommand(FromU8(cmd),[&](const UnicodeString &v,TCaptureOutputType kind) {
          if (kind!=cotOutput) return;
          for (char ch:ToU8(v)) {
            if (ch==' ' || ch=='\t') continue;
            int n=(ch>='0' && ch<='9')?ch-'0':(ch>='a' && ch<='f')?ch-'a'+10:-1;
            if (n<0 || out.bytes.size()>=std::size_t(limit)) {bad=true;break;}
            if (high<0) high=n;
            else {out.bytes.push_back(char((high<<4)|n));high=-1;}
          }
        });
        if (bad || high>=0 || out.bytes.size()!=std::size_t(bytes) || !g_lastTransferError.empty()) return {};
        return out;
      } catch (...) {return {};}
    };
  }
  return {};
}

// Compare a partial transfer without creating or modifying any local destination.
bool readSftpPrefix(const std::string & path, std::int64_t bytes, const directorySync::VerificationSink & sink)
{
  ENGINE_LOCK;
  if (!remoteConnected() || g_terminal->FSProtocol != cfsSFTP || bytes <= 0 || !sink) return false;
  try {
    const auto full = FromU8(path);
    auto file = historyEntry(full);
    if (!file || file->IsDirectory || file->IsSymLink || file->Size < bytes) return false;
    std::unique_ptr<TStrings> files(new TStringList());
    files->AddObject(full, file.get());
    TCopyParamType cp;
    FillPlainCopyParam(cp);
    cp.TransferMode = tmBinary;
    cp.PartOffset = 0;
    cp.PartSize = bytes;
    directorySync::VerificationStream stream(bytes, sink);
    cp.OnTransferOut = [&](TObject *, const unsigned char * data, std::size_t size) {
      stream(reinterpret_cast<const char *>(data), size);
    };
    g_lastTransferError.clear();
    const bool ok = g_terminal->CopyToLocal(files.get(), L"/", &cp, cpNoConfirmation, nullptr);
    return ok && g_lastTransferError.empty() && stream.complete();
  } catch (...) { return false; }
}

// A directory is a single checklist item. Verify its children by their full paths.
bool syncReadRemoteFile(const std::string & path, const std::string & tempDir, std::string & error,
                        const directorySync::VerificationSink & sink)
{
  ENGINE_LOCK;
  if (!remoteConnected() || !g_checklist) return false;
  const bool scp = g_terminal->FSProtocol == cfsSCP;
  if (sink && !scp && g_terminal->FSProtocol != cfsSFTP) return false;
  try {
    const auto full = FromU8(path);
    auto file = historyEntry(full);
    if (!file || file->IsDirectory || file->IsSymLink) return false;
    std::unique_ptr<TStrings> files(new TStringList());
    files->AddObject(full, file.get());
    TCopyParamType cp;
    FillPlainCopyParam(cp);
    g_lastTransferError.clear();
    // Validate against the current listing, independently of the earlier preview.
    directorySync::VerificationStream stream(file->Size, sink);
    const directorySync::VerificationSink consume = std::ref(stream);
    const winscp::ScpVerification verification{&cp, consume};
    struct Restore {
      const winscp::ScpVerification *previous = winscp::scpVerification;
      ~Restore() { winscp::scpVerification = previous; }
    } restore;
    if (sink && scp) winscp::scpVerification = &verification;
    if (sink && !scp) {
      cp.OnTransferOut = [&](TObject *, const unsigned char *data, std::size_t size) {
        consume(reinterpret_cast<const char *>(data), size);
      };
    }
    bool ok = g_terminal->CopyToLocal(files.get(), IncludeTrailingBackslash(FromU8(tempDir)), &cp, cpNoConfirmation, nullptr);
    error = g_lastTransferError;
    if (sink && !stream.complete()) {
      if (error.empty()) error = "Incomplete or invalid verification stream";
      return false;
    }
    return ok && error.empty();
  } catch (Exception & e) { error = ExceptionToU8(e); }
  catch (...) { error = "Could not verify remote file"; }
  return false;
}

bool syncCanStreamVerification()
{
  ENGINE_LOCK;
  return remoteConnected() && (g_terminal->FSProtocol == cfsSCP || g_terminal->FSProtocol == cfsSFTP);
}

bool syncCanRemoveFolders()
{
  ENGINE_LOCK;
  return remoteConnected() && (g_terminal->FSProtocol == cfsSCP || g_terminal->FSProtocol == cfsSFTP);
}

bool syncRemoveEntry(const std::string & path, bool directory, std::string & error, bool allowFtp)
{
  ENGINE_LOCK;
  if (!writeGuard::allow(true,path,&error)) return false;
  if (!remoteConnected() || path.empty() || path.front() != '/' || path == "/" ||
      path.find_first_of("\r\n") != std::string::npos) return false;
  try {
    g_lastTransferError.clear();
    const auto full = FromU8(path);
    auto file = historyEntry(full);
    if (!file || file->IsSymLink || file->IsDirectory != directory) return false;
    if (g_terminal->FSProtocol == cfsSCP) {
      // The normal SCP deletion command is recursive. Never use it on a subtree.
      const UnicodeString cmd = UnicodeString(directory ? L"rmdir \"" : L"rm \"") + DelimitStr(full) + UnicodeString(L"\"");
      g_terminal->AnyCommand(cmd, nullptr);
    } else if (g_terminal->FSProtocol == cfsSFTP || (allowFtp && g_terminal->FSProtocol == cfsFTP)) {
      int flags = dfNoRecursive | dfForceDelete;
      g_terminal->DeleteFile(full, file.get(), &flags);
    } else return false;
    return FinishOp(&error);
  } catch (Exception & e) { error = ExceptionToU8(e); }
  catch (...) { error = "Could not remove entry"; }
  return false;
}

bool syncMoveFile(const SyncItem &item,std::string &error)
{
  ENGINE_LOCK;
  namespace fs=std::filesystem;
  using C=TSynchronizeChecklist;
  const bool remote=item.action==directorySync::Action::MoveRight;
  const auto valid=[](int i){return g_checklist && i>=0 && i<g_checklist->Count;};
  if (!valid(item.previousIndex) || !valid(item.newFileIndex) || !exclusiveRenameSupported()) return false;
  const auto *old=g_checklist->Item[item.previousIndex], *next=g_checklist->Item[item.newFileIndex];
  if (!old->Checked || !next->Checked || old->IsDirectory || next->IsDirectory ||
      old->Action!=(remote?C::saDeleteRemote:C::saDeleteLocal) ||
      next->Action!=(remote?C::saUploadNew:C::saDownloadNew)) return false;
  try {
    const fs::path local(syncLocalRoot), server(syncRemoteRoot);
    const fs::path a(item.previous), b(item.name);
    if (!local.is_absolute() || !server.is_absolute() || a.is_absolute() || b.is_absolute() ||
        a.filename()!=b.filename() || a==b) return false;
    for (const auto &p:{a,b}) for (const auto &part:p) if (part==".." || part==".") return false;
    const auto from=(remote?server:local)/a, to=(remote?server:local)/b;
    const auto localPath=local/(remote?b:a), remotePath=server/(remote?a:b);
    if (!writeGuard::allow(remote,from.string(),&error) || !writeGuard::allow(remote,to.string(),&error)) return false;
    const auto localRoot=fs::canonical(local);
    for (const auto &p:{a,b})
      if (fs::canonical(local/p.parent_path())!=(localRoot/p.parent_path()).lexically_normal() && p.has_parent_path()) return false;
    for (const auto &p:{a,b}) {
      auto dir=server;
      for (const auto &sub:p.parent_path()) {
        dir/=sub;
        auto entry=historyEntry(FromU8(dir.string()));
        if (!entry || entry->IsSymLink || !entry->IsDirectory) return false;
      }
    }
    if (!fs::is_regular_file(fs::symlink_status(localPath))) return false;
    TSearchRec rec;
    if (FindFirst(FromU8(localPath.string()),faAnyFile,rec)!=0) return false;
    const bool match=ToU8(rec.Name)==localPath.filename().string() && rec.Size==item.size && SecondsOf(rec.TimeStamp)==item.modified;
    FindClose(rec);
    if (!match) return false;
    auto file=historyEntry(FromU8(remotePath.string()));
    if (!file || file->IsDirectory || file->IsSymLink || file->Size!=item.size || SecondsOf(file->Modification)!=item.modified)
      return false;
    if (remote) {
      if (!moveWithoutReplacement(from.string(),to.string(),error)) return false;
    } else {
      const int e=renameToNew(from.string(),to.string());
      if (e) { error=std::error_code(e,std::generic_category()).message(); return false; }
    }
    g_checklist->Update(old,false,old->Action);
    g_checklist->Update(next,false,next->Action);
    return true;
  } catch (Exception &e) { error=ExceptionToU8(e); }
    catch (const std::exception &e) { error=e.what(); }
  return false;
}

bool syncMarkDeletion(int index, bool remote)
{
  ENGINE_LOCK;
  if (!g_checklist || index < 0 || index >= g_checklist->Count) return false;
  const auto * it = g_checklist->Item[index];
  if (it->Action != (remote ? TSynchronizeChecklist::saDownloadNew : TSynchronizeChecklist::saUploadNew))
    return false;
  if (it->IsDirectory) g_checklist->Update(it, false, it->Action); // handled entry-by-entry after sync
  else g_checklist->Update(it, true, remote ? TSynchronizeChecklist::saDeleteRemote : TSynchronizeChecklist::saDeleteLocal);
  return true;
}

bool synchronizeApply(std::string * error, ScpRetry * retry)
{
  ENGINE_LOCK;
  if (g_checklist == nullptr) { if (error) *error = "nothing to synchronize"; return false; }
  for (int i=0;i<g_checklist->Count;++i) {
    const auto *item=g_checklist->Item[i];
    if (!item->Checked) continue;
    const bool remote=item->Action==TSynchronizeChecklist::saUploadNew ||
        item->Action==TSynchronizeChecklist::saUploadUpdate || item->Action==TSynchronizeChecklist::saDeleteRemote;
    auto dir=ToU8(remote?item->Info2.Directory:item->Info1.Directory);
    if (dir.empty() && !writeGuard::allow(remote,{},error)) return false;
    if (!writeGuard::allow(remote,guardedChild(dir,ToU8(item->GetFileName())),error)) return false;
  }
  try
  {
    TCopyParamType cp; FillCopyParam(cp);
    if (!syncMask.empty()) {
      cp.IncludeFileMask.Masks = FromU8(syncMask);
      cp.IncludeFileMask.SetRoots(FromU8(syncLocalRoot),FromU8(syncRemoteRoot));
    }
    g_lastTransferError.clear();
    struct ResetActive { ~ResetActive() { activeRetry = nullptr; } } resetActive;
    if (g_terminal->FSProtocol == cfsSCP && retry) activeRetry = retry;
    g_terminal->SynchronizeApply(g_checklist, &cp, TTerminal::spNoConfirmation | TTerminal::spSubDirs,
                                 nullptr, nullptr, nullptr, nullptr, nullptr);
    // a file that could not be transferred is reported through the error query (and skipped), not thrown
    if (!g_lastTransferError.empty()) { if (error) *error = g_lastTransferError; return false; }
    return true;
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return false; }
  catch (...) { if (error) *error = "unknown error"; return false; }
}

void synchronizeRelease() { delete g_checklist; g_checklist = nullptr; syncMask.clear(); syncLocalRoot.clear(); syncRemoteRoot.clear(); }

//=== find files / directory sizes ===========================================
bool remoteFind(const std::string & dir, const std::string & mask,
                const std::function<bool(const FoundFile &)> & onFound,
                const std::function<bool(const std::string &)> & onDirectory, std::string * error)
{
  ENGINE_LOCK;
  if (!remoteConnected()) { if (error) *error = "not connected"; return false; }
  g_lastTransferError.clear();
  try
  {
    TFileMasks masks;
    masks.Masks = FromU8(mask.empty() ? std::string("*") : mask);   // throws on a malformed mask
    UnicodeString start = FromU8(dir.empty() ? std::string("/") : dir);
    g_terminal->FilesFind(start, masks,
      [&](TTerminal *, const UnicodeString FileName, const TRemoteFile * File, bool & Cancel)
      {
        FoundFile f;
        f.path = ToU8(UnixExcludeTrailingBackslash(FileName));
        f.dir = ToU8(UnixExcludeTrailingBackslash(UnixExtractFilePath(FromU8(f.path))));
        if (f.dir.empty()) f.dir = "/";
        f.name = ToU8(UnixExtractFileName(FromU8(f.path)));
        if (File != nullptr)
        {
          f.isDir = File->IsDirectory;
          f.size = File->IsDirectory ? 0 : File->Size;
          f.link = File->IsSymLink;
          f.modifiedSecs = SecondsOf(File->Modification);
          f.modified = ToU8(File->ModificationStr);
        }
        if (onFound && onFound(f)) Cancel = true;
      },
      [&](TTerminal *, const UnicodeString Directory, bool & Cancel)
      {
        if (onDirectory && onDirectory(ToU8(Directory))) Cancel = true;
      });
    // a directory that cannot be read is reported through OnShowExtendedException and skipped
    if (!g_lastTransferError.empty() && error) *error = g_lastTransferError;
    return true;
  }
  catch (Exception & E) { if (error) *error = g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError; return false; }
  catch (...) { if (error) *error = "unknown error"; return false; }
}

bool localFind(const std::string & dir, const std::string & mask,
               const std::function<bool(const FoundFile &)> & onFound,
               const std::function<bool(const std::string &)> & onDirectory, std::string * error)
{
  namespace fs = std::filesystem;
  try
  {
    // No engine session involved, but TFileMasks (the same mask language as the remote search) is engine code.
    { ENGINE_LOCK; EnsureEngineInited(); }
    TFileMasks masks;
    masks.Masks = FromU8(mask.empty() ? std::string("*") : mask);
    masks.NoImplicitMatchWithDirExcludeMask = true;
    masks.AllDirsAreImplicitlyIncluded = true;
    std::error_code ec;
    if (!fs::is_directory(dir, ec)) { if (error) *error = "Directory '" + dir + "' does not exist."; return false; }
    std::vector<std::string> pending{ dir };
    while (!pending.empty())
    {
      std::string cur = pending.back(); pending.pop_back();
      if (onDirectory && onDirectory(cur)) return true;
      std::vector<fs::directory_entry> entries;
      for (fs::directory_iterator it(cur, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
        entries.push_back(*it);
      std::sort(entries.begin(), entries.end(), [](const fs::directory_entry & a, const fs::directory_entry & b) { return a.path() < b.path(); });
      for (const fs::directory_entry & e : entries)
      {
        std::error_code e2;
        const bool isLink = e.is_symlink(e2);
        const bool isDir = e.is_directory(e2);
        FoundFile f;
        f.path = e.path().string();
        f.dir = cur;
        f.name = e.path().filename().string();
        f.isDir = isDir;
        f.link = isLink;
        f.size = (!isDir && e.is_regular_file(e2)) ? static_cast<std::int64_t>(e.file_size(e2)) : 0;
        TFileMasks::TParams params;
        params.Size = f.size;
        struct stat st;
        if (::stat(f.path.c_str(), &st) == 0)
        {
          struct tm lt; time_t t = st.st_mtime; localtime_r(&t, &lt);
          TDateTime when = EncodeDate(lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday) + EncodeTime(lt.tm_hour, lt.tm_min, lt.tm_sec, 0);
          params.Modification = when;
          f.modifiedSecs = SecondsOf(when);
          f.modified = ToU8(when.DateTimeString());
        }
        // Same rule as the engine's remote search (TTerminal::FileFind): a directory that is only
        // "implicitly" included (so that its contents get searched) is not itself a result, and a
        // directory the mask excludes is not descended into. Paths here use '/', i.e. the mask
        // code's "remote" flavour.
        bool implicitMatch = false;
        if (masks.Matches(FromU8(f.path), false, isDir, &params, false, implicitMatch))
        {
          if (!implicitMatch && onFound && onFound(f)) return true;
          if (isDir && !isLink) pending.push_back(f.path);    // do not follow directory symlinks (cycles)
        }
      }
    }
    return true;
  }
  catch (Exception & E) { if (error) *error = ExceptionToU8(E); return false; }
  catch (...) { if (error) *error = "unknown error"; return false; }
}

bool remoteCalculateSize(const std::string & name, SizeResult & result,
                         const std::function<bool()> & cancelled, std::string * error)
{
  ENGINE_LOCK;
  result = SizeResult();
  if (!remoteConnected()) { if (error) *error = "not connected"; return false; }
  g_lastTransferError.clear();
  try
  {
    TRemoteFile * rf = FindInListing(FromU8(name));
    if (rf == nullptr) { if (error) *error = "file not in current listing"; return false; }
    std::unique_ptr<TStrings> files(new TStringList());
    files->AddObject(UnixExcludeTrailingBackslash(rf->FullFileName), rf);
    TCalculateSizeStats stats;
    TCalculateSizeParams params;
    params.Stats = &stats;
    __int64 size = 0;
    g_opCancel = cancelled;
    bool ok;
    try { ok = g_terminal->CalculateFilesSize(files.get(), size, params); }
    catch (...) { g_opCancel = nullptr; throw; }
    g_opCancel = nullptr;
    result.bytes = size; result.files = stats.Files; result.dirs = stats.Directories;
    if (cancelled && cancelled()) return false;
    if (!ok && error) *error = g_lastTransferError.empty() ? std::string("Could not read every directory.") : g_lastTransferError;
    return ok;
  }
  catch (Exception & E)
  {
    if (cancelled && cancelled()) return false;
    if (error) *error = g_lastTransferError.empty() ? ExceptionToU8(E) : g_lastTransferError;
    return false;
  }
  catch (...) { if (error && !(cancelled && cancelled())) *error = "unknown error"; return false; }
}

bool localCalculateSize(const std::string & path, SizeResult & result,
                        const std::function<bool()> & cancelled, std::string * error)
{
  namespace fs = std::filesystem;
  result = SizeResult();
  std::error_code ec;
  fs::file_status st = fs::symlink_status(path, ec);
  if (ec) { if (error) *error = ec.message(); return false; }
  if (!fs::is_directory(st))
  {
    result.files = 1;
    if (fs::is_regular_file(st)) result.bytes = static_cast<std::int64_t>(fs::file_size(path, ec));
    return true;
  }
  result.dirs = 1;
  int n = 0;
  for (fs::recursive_directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end; it.increment(ec))
  {
    if (cancelled && (++n % 256 == 0) && cancelled()) return false;
    std::error_code e2;
    if (it->is_symlink(e2)) { ++result.files; continue; }          // count the link, not its target
    if (it->is_directory(e2)) ++result.dirs;
    else { ++result.files; if (it->is_regular_file(e2)) result.bytes += static_cast<std::int64_t>(it->file_size(e2)); }
  }
  if (ec) { if (error) *error = ec.message(); return false; }
  return true;
}

void disconnectSftp()   // closes + removes the ACTIVE session (tab)
{
  ENGINE_LOCK;
  DropActiveSession();
}

//--- session tabs ---
int sessionCount() { ENGINE_LOCK; return (int)g_sess.size(); }
int activeSession() { ENGINE_LOCK; return g_active; }
int sessionIndex(int id) {
  ENGINE_LOCK;
  for (int i = 0; i < int(g_sess.size()); ++i) if (g_sess[i]->id == id) return i;
  return -1;
}
bool sessionWriteAllowed() {
  ENGINE_LOCK;
  if (!writeGuard::production || g_active<0 || g_active>=int(g_sess.size())) return true;
  return writeGuard::production(AS().params.o.siteId,AS().id,scheduledSync || credentialsLocked);
}

int activeSessionId() { ENGINE_LOCK; return (g_active >= 0 && g_active < (int)g_sess.size()) ? g_sess[g_active]->id : 0; }
std::string sessionLabel(int i) { ENGINE_LOCK; return (i >= 0 && i < (int)g_sess.size()) ? g_sess[i]->label : std::string(); }
void switchSession(int i) { ENGINE_LOCK; if (i >= -1 && i < (int)g_sess.size()) g_active = i; }
bool connectedSession(int index, ConnectOptions * options)
{
  ENGINE_LOCK;
  if (index < 0 || index >= int(g_sess.size())) return false;
  const auto & session = *g_sess[index];
  if (!session.term || !session.term->Active || !session.params.valid) return false;
  if (options) *options = session.params.o;
  return true;
}

void closeSession(int i)
{
  ENGINE_LOCK;
  if (writeGuard::revoke) writeGuard::revoke(i>=0 && i<int(g_sess.size()) ? g_sess[i]->id : -1);
  if (i < 0 || i >= (int)g_sess.size()) return;
  Sess * s = g_sess[i].get();
  if (s->term) { try { if (s->term->Active) s->term->Close(); } catch (...) {} }
  g_sess.erase(g_sess.begin() + i);
  if (g_sess.empty()) g_active = -1;
  else if (g_active > i) g_active--;
  else if (g_active == i) g_active = std::min(i, (int)g_sess.size() - 1);
}

} // namespace engine
