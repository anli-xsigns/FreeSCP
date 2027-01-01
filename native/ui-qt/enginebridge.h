//---------------------------------------------------------------------------
// enginebridge.h — clean boundary between the Qt UI and the ported engine.
//
// The engine + rtlcompat are compiled with -fshort-wchar (2-byte wchar_t, Delphi UTF-16) and
// expose UnicodeString everywhere. Qt is compiled normally (4-byte wchar_t, QString). Mixing
// the two ABIs in one translation unit is unsafe, so ALL engine access goes through this
// header, which uses only std types (UTF-8 std::string). enginebridge.cpp is the ONLY TU
// compiled with the engine flags; the Qt code includes just this header.
//
// This is the pattern the whole GUI uses to talk to the engine (local now; remote sessions
// the same way once the SSH/SFTP backend lands).
//---------------------------------------------------------------------------
#ifndef WINSCP_UIQT_ENGINEBRIDGE_H
#define WINSCP_UIQT_ENGINEBRIDGE_H

#include "syncitem.h"
#include "../core/s3native.h"
#include <mutex>
#include "verificationstream.h"
#include <string>
#include <vector>
#include <cstdint>
#include <atomic>
#include <functional>
#include <memory>

namespace engine {
inline std::atomic<bool> credentialsLocked{false};

struct DirEntry
{
  std::string name;       // UTF-8
  std::int64_t size = 0;
  bool isDir = false;
  bool isParent = false;  // the ".." entry
  std::string modified;   // formatted timestamp (empty for "..")
  std::int64_t mtimeSecs = 0;   // modification time in whole seconds (local time, comparable between
                                // local and remote listings); 0 = unknown
  bool mtimeHasSeconds = true;  // false when the listing only gave minute (or coarser) precision
  std::string rights;     // remote: unix rights string (e.g. "rwxr-xr-x"); empty for local
  std::string owner;      // remote: owner[/group]; empty for local
  std::string ownerName;  // remote: owner alone (name, or numeric id when the server gives no name)
  std::string groupName;  // remote: group alone
  bool isLink = false;    // a symbolic link (local or remote)
  bool plainInEncryptedSession=false;
  std::string linkTarget; // where it points, when known
};

// Engine version/banner (proves winscpcore is linked and callable).
std::string banner();

//--- diagnostics log ---
// Append a line to the diagnostics log (logPath(): a private per-user directory), flushed immediately.
void logLine(const std::string & msg);
void setApplicationLog(std::function<void(const std::string &)> sink);
// Path of the diagnostics log file (for showing the user / opening it).
std::string logPath();
// Record one fatal signal marker in a private descriptor. Negative disables capture.
void installCrashHandler(int fd);

// List a local directory via the ported engine file enumeration (FindFirst/TSearchRec).
// Returns entries sorted dirs-first then by name; includes ".." unless at root.
std::vector<DirEntry> listLocalDir(const std::string & utf8Path);

// Path helpers (ported engine routines).
std::string homeDir();
std::string parentDir(const std::string & utf8Path);
std::string joinPath(const std::string & dir, const std::string & name);
std::string formatSize(std::int64_t bytes);

// Copy a local file (real file operation via the platform layer). Returns true on success.
bool sameLocalEntry(const std::string &, const std::string &);
int renameToNew(const std::string &, const std::string &);
bool insideSource(const std::string &, const std::string &);
bool copyFile(const std::string & srcUtf8, const std::string & dstUtf8);

// Local file operations (std::filesystem). `dir` is the directory; `name`/`old`/`new` are entries.
bool localMakeDir(const std::string & dirUtf8, const std::string & nameUtf8, std::string * error = nullptr);
bool localDelete(const std::string & dirUtf8, const std::string & nameUtf8, std::string * error = nullptr);
bool localRename(const std::string & dirUtf8, const std::string & oldUtf8, const std::string & newUtf8,
                 std::string * error = nullptr);

//--- remote SFTP session (a single active session; mirrors the local panel) ---
struct ConnectResult
{
  bool ok = false;
  std::string error;        // human-readable on failure
  std::string currentDir;   // resolved home directory on success
  bool cancelled = false;   // the user cancelled it (engine::cancelConnect)
};

// File-transfer protocol for a remote session.
enum class Protocol { Sftp = 0, Scp = 1, WebDav = 2, S3 = 3, Ftp = 4, Rclone = 5 };

// Everything the Login dialog can configure for one connection.
struct Jump {
  std::string host,user,identity,pin;
  int port=22;
  bool agent=false;
};
std::string generateFileKey();
bool validFileKey(const std::string &key);
struct ConnectOptions
{
  std::string host; int port = 22;
  std::string user, password;
  Protocol protocol = Protocol::Sftp;
  bool encryptFiles=false, storeFileKey=false;
  std::string fileKey; // memory only
  std::string s3Region="us-east-1", s3Token; // transient token, never saved
  bool s3Virtual=false;
  bool tls = false;               // WebDAV/S3: HTTPS. FTP: TLS (see ftpExplicitTls)
  bool ftpExplicitTls = true;     // FTP + tls: explicit (AUTH TLS, port 21) vs implicit (port 990)
  int serverOffsetMinutes = 0; // added to server wall time, never to UTC timestamps
  bool detectServerOffset = true; // FTP LIST only
  bool adjustDst = true; // SSH timestamps, default dstmUnix
  bool ftpPassive = true;         // FTP passive mode
  bool serverCrLf = false;        // the server's text files use CR/LF line endings (Windows servers);
                                  // only matters for text-mode transfers over SFTP/SCP
  int utf8Names = 0;              // UTF-8 encoding for file names: 0 = auto-detect, 1 = on, 2 = off.
                                  // (SCP on a server whose shell locale is not UTF-8, or an FTP server
                                  // that does not announce UTF8, needs "on" for non-ASCII names.)
  std::string keyFile;            // SSH private key; `password` is then its passphrase
                                  // A public key file (.pub) selects that key among the agent's.
  bool kerberos = false;          // direct SSH, ticket only
  bool forwardAgent = false;      // direct interactive SSH session only
  std::string agentIdentity;       // base64 SSH public blob, empty for automatic selection
  bool useAgent = true;           // SSH: try the keys of the running ssh-agent first (also for the tunnel)
  // SSH tunnel (jump host): the session is opened through a local port forwarded by this SSH server.
  std::vector<Jump> jumps;
  bool tunnel = false;
  std::string tunnelHost; int tunnelPort = 22;
  std::string tunnelUser, tunnelPassword, tunnelKeyFile;   // tunnelPassword = key passphrase if a key is set
  // Proxy. method: 0 = none, 1 = SOCKS4, 2 = SOCKS5, 3 = HTTP (CONNECT), 4 = Telnet, 5 = local executable.
  int proxyMethod = 0;
  std::string proxyExceptions, proxyProgram;
  bool proxyLocalhost = false;
  bool proxyProgramApproved = false; // never accepted from imported site settings
  std::string proxyHost; int proxyPort = 0;
  std::string proxyUser, proxyPassword;
  // Directories the session opens in (WinSCP's Environment > Directories); empty = the home
  // directory / the local panel stays where it is. Used by the GUI, not by the engine.
  std::string remoteDir, localDir;
  bool refreshStorageOnOpen=false;
  int storageAgeHours=24;
  std::string storageRoot;
  // WinSCP's Connection page. timeout: seconds the server may stay silent before "Host is not
  // communicating" is asked (WinSCP: 15). Keepalives keep a quiet connection alive (and find a dead
  // one): SSH 0 = off, 1 = null SSH packets, 2 = dummy protocol commands (WinSCP default: off);
  // FTP 0 = off, 1 = dummy protocol commands, 2 = and additionally reading the current directory
  // (default: dummy commands). Intervals in seconds.
  int timeout = 15;
  int pingType = 0, pingInterval = 30;
  int ftpPingType = 1, ftpPingInterval = 30;
  std::string tabColor; // saved presentation metadata only
  std::string siteId; // stable saved profile identity, independent of the displayed tab label
};

// An authentication prompt the server (or the tunnel's server) asks during connect:
// password, key passphrase, keyboard-interactive / 2FA challenges, proxy credentials.
struct PromptRequest
{
  int kind = 0;                         // engine TPromptKind (informational)
  bool forTunnel = false;               // asked by the SSH tunnel (jump host), not the target server
  std::string name;                     // dialog caption (e.g. "Server prompt - user@host")
  std::string instructions;             // server-supplied text, may be empty
  std::vector<std::string> prompts;     // one label per field
  std::vector<bool> echo;               // per field: false = hide typing (password-style)
};
// Asked on the thread that called connect() (the UI thread). Fill `answers` (one per prompt) and
// return true, or return false to cancel the login. If no callback is set, every field is answered
// with the session password (headless tools).
void setPromptCallback(const std::function<bool(const PromptRequest &, std::vector<std::string> & answers)> & cb);

//--- keeping the GUI alive while the engine works on its thread ---
// The engine calls `pump` about every 100 ms while it waits (connecting, listing, ...) on the thread
// that calls setGuiPump (the UI thread). The pump may repaint and handle the Connecting window, but
// must not call the engine: work that would is deferred while insideEngine() is true.
void setGuiPump(const std::function<void()> & pump);
// True while the UI runs inside an engine call on its thread (the pump, a question, a prompt):
// nothing may call the engine then - such work is deferred until it is false.
bool insideEngine();
long pumpCount();   // how many times the pump ran (tests)
// Cancel of the Connecting window: the session being opened is aborted at the engine's next wait.
void cancelConnect();
// The steps of opening a session ("Searching for host...", "Authenticating...", "Session started."),
// as WinSCP's Authenticate window lists them. UI thread, while connect() runs.
void setInformationCallback(const std::function<void(const std::string &)> & cb);

// The SSH agent socket to use instead of $SSH_AUTH_SOCK ("" = the environment's). A desktop may
// not pass the variable to applications started from its menu. "~/" is the home directory.
void setAgentSocket(const std::string & path);
// The agent socket in effect ("" = none), and whether something is there to talk to.
std::string agentSocket();
struct HostEntry { std::string name, value; };
bool hostEntries(std::vector<HostEntry> &entries);
bool updateHostEntry(const HostEntry &expected, const std::string &newValue);
std::string hostKeyFromOpenSSH(const std::string &line);

struct AgentKey { std::string type, identity, comment; };
bool kerberosAvailable();
bool agentKeys(std::vector<AgentKey> &keys);
bool agentAvailable();
bool validS3Options(const ConnectOptions &o);
bool proxyBypassed(const ConnectOptions &o);

// The private key to give the system ssh client (Open Terminal) for `keyFile` (`passphrase` is its
// passphrase). OpenSSH cannot read .ppk keys: those are converted to a temporary OpenSSH file
// (`temporary`), which the caller removes once ssh no longer needs it; so is the link that stands in
// for a path containing '%' (which ssh cannot take).
struct TerminalKey { std::string path, error; bool temporary = false, wrongPassphrase = false; };
TerminalKey terminalKeyFile(const std::string & keyFile, const std::string & passphrase);

// Open a remote session (blocking) and make it the active one (a new tab).
ConnectResult connect(const ConnectOptions & options);

// Open a remote session (blocking). One session at a time; a new connect replaces the old.
// `protocol` selects SFTP (default) or SCP — both run over the same SSH transport.
ConnectResult connectSftp(const std::string & host, int port,
                          const std::string & user, const std::string & password,
                          Protocol protocol = Protocol::Sftp, bool tls = false,
                          const std::string & keyFile = "");   // private key path (SSH); password = its passphrase
bool remoteConnected();
std::string remoteCurrentDir();
// The active session was open and its connection is gone (dropped by the server, the network, a
// sleeping laptop): every remote call now fails with "not connected".
bool sessionLost();
// Open the active session again with the options (and the credentials typed at its prompts) it was
// opened with, in the same tab. On failure the lost session stays, so it can be retried or closed.
ConnectResult reconnect();
// Test hook: close the active session's connection without removing the session.
void debugDropConnection();

// Richer transfer progress, reported during upload/download.
struct TransferProgress
{
  std::string file;            // current file name (UTF-8)
  std::int64_t transferred = 0; // bytes transferred for this file
  std::int64_t total = 0;       // total bytes for this file (0 if unknown)
  std::int64_t cps = 0;         // current speed, bytes/sec
  std::int64_t operationBytes = 0; // all files in this transfer
};
// Register a transfer-progress sink. Return TRUE to request cancellation of the current transfer.
// Pass an empty std::function to clear. Fired on the thread running the transfer.
// Bound retries in the queue scheduler instead of nesting the engine countdown.
void setQueueWorker(bool enabled, const std::atomic<unsigned long> * rate = nullptr);
void setScheduledSync(bool active);
void setProgressSink(const std::function<bool(const TransferProgress &)> & cb);
// A question the engine asks while a session is being opened: the server's identity (an SSH host key
// that is not cached or does not match, a TLS certificate that is not trusted) and the few other
// questions of a login. The buttons are the engine's own (WinSCP's labels: "Accept", "Connect Once",
// "Update", "Add", ...), in WinSCP's order; the callback returns the index of the chosen one, or -1
// for "Cancel". Only called on the thread that opened the session, while it opens it. Unset, or for a
// connection opened without a user (parallel transfers, unattended reconnects), an identity question
// is answered Cancel: no server is ever trusted without being asked.
//
// The same callback gets the engine's timed questions on the UI thread: "connection lost -
// Reconnect" (pressed by itself after a few seconds, WinSCP's automatic reconnect) and "host is not
// communicating - Retry / Abort" (closes by itself when data arrives).
struct ServerQuery
{
  enum Kind { Information, Warning, Error, Confirmation };
  Kind kind = Warning;
  bool identity = false;              // host key / certificate verification
  bool changed = false;               // ... and the cached key does not match (possible attack)
  std::string mainInstruction;        // the first, bold line
  std::string message;                // the rest
  std::vector<std::string> buttons;   // labels, without '&'
  int cancelIndex = -1;               // the button that refuses (-1: none)
  int timeoutMs = 0;                  // > 0: button timeoutIndex presses itself after that long
  int timeoutIndex = -1;
  int pollMs = 0;                     // > 0: call poll() that often; true = the question is answered
  std::function<bool()> poll;         //       by itself - return -2 then
};
// Open off the UI thread without changing the active session. Only the UI
// thread publishes a successful result, in the order the connections finish.
struct LoginCallbacks
{
  bool diagnosticOnly = false;
  std::function<int(const ServerQuery &)> query;
  std::function<bool(const PromptRequest &, std::vector<std::string> &)> prompt;
  std::function<bool()> cancelled;
};
struct PendingSession;
// The picker owns an unpublished connection or borrows a session by immutable ID.
struct FolderSource;
std::shared_ptr<FolderSource> openFolderSource(const ConnectOptions &,LoginCallbacks &,ConnectResult &);
bool readFolders(const std::shared_ptr<FolderSource> &,const std::string &path,std::vector<std::string> &folders);
std::shared_ptr<PendingSession> openSession(const ConnectOptions &, LoginCallbacks &, ConnectResult &);
// Prepare off-thread using the original verified identity. Publish by immutable id.
std::shared_ptr<PendingSession> reopenInactive(int id, const std::string &directory,
    const std::function<bool()> &cancelled, ConnectResult &result, bool &attention);
bool replaceLostSession(int id, const std::shared_ptr<PendingSession> &pending);
bool activateSession(const std::shared_ptr<PendingSession> &);

void setQueryCallback(const std::function<int(const ServerQuery &)> & cb);
// List the remote directory (empty path = current/home). Sorted dirs-first; includes "..".
// On failure (cannot change to / read the directory) returns what could be read - usually nothing -
// and sets `error` to the engine's message; the session stays in its previous directory.
std::vector<DirEntry> listRemoteDir(const std::string & utf8Path, std::string * error = nullptr,
                                    bool detached = false);

//--- protecting stored passwords with a master password ---
// WinSCP's own scheme (Cryptography.cpp): AES-256 with a key derived from the master password and a
// random salt, plus a MAC. The result is text (hex) for the settings store.
std::string protectSecret(const std::string & plainUtf8, const std::string & masterPassword);
// False if the master password is wrong or the value is damaged; `plain` is then left alone.
bool unprotectSecret(const std::string & hex, const std::string & masterPassword, std::string & plainUtf8);
// A value that tells whether a master password is the right one without storing it.
std::string masterVerifier(const std::string & masterPassword);
bool masterVerify(const std::string & masterPassword, const std::string & verifierHex);

//--- transfer settings (WinSCP "Transfer Settings": TCopyParamType) ---
// Apply to every upload, download and synchronization started after they are set.
struct TransferSettings
{
  std::string confirmedPlainPath; // per transfer, never persist
  int mode = 0;                    // 0 = binary, 1 = text (convert line endings), 2 = automatic: text for
                                   //     files matching textMask, binary for the rest
  std::string textMask;            // "*.txt; *.html; ..." - empty = the engine's default list
  bool preserveTime = true;        // keep the source file's modification time
  bool setRights = false;          // upload: set these permissions on uploaded files...
  std::string rightsOctal = "644"; //   (directories also get x where r is set)
  int namePolicy=0; // 0 unchanged, 1 Windows, 2 macOS Finder
  int nameReplacement=0; // underscore, dash, percent encode, percent decode
  int fileNameCase = 0;            // 0 = no change, 1 = UPPER CASE, 2 = lower case
  int resume = 1;                  // transfer to a temporary ".filepart" and resume an interrupted transfer:
                                   //   0 = all files, 1 = files above resumeThresholdKB, 2 = never
  std::int64_t resumeThresholdKB = 100;
  int speedLimitKB = 0;            // KB/s, 0 = unlimited
  std::string fileMask;            // include/exclude mask ("*.jpg; *.png | *.tmp"), empty = everything
  bool newerOnly = false;          // transfer only files newer than the target
  bool excludeHidden = false;      // skip hidden (dot) files
  bool verifyContent=false;
  std::function<void(const std::string &,std::int64_t)> reportFile; // only for an active worker
  std::string targetName;          // literal top-level rename for one queue item only
};
bool resumeFtp(int session,bool upload,const std::string &source,const std::string &directory,
               const TransferSettings &settings,std::int64_t offset,std::string &error);
// 0 = unchanged, 1 = local LF to CRLF, 2 = CRLF to local LF, -1 = unknown
int verificationConversion(const TransferSettings &,const std::string &,bool upload,std::int64_t size);
void setTransferSettings(const TransferSettings & settings);
TransferSettings transferSettings();
// The engine's default text-file mask (shown when the user has not set one).
std::string defaultTextMask();
// Is `mask` a valid file mask? On failure `error` gets the reason.
std::vector<int> firstMatchingMasks(const std::vector<std::string> & masks, const std::string & dir, const std::vector<DirEntry> & entries);
// The masks a file mask consists of, and back (WinSCP's file mask editor). False: not valid.
struct FileMaskParts { std::vector<std::string> includeFiles, excludeFiles, includeDirectories, excludeDirectories; };
bool splitFileMask(const std::string & mask, FileMaskParts & parts, std::string * error = nullptr);
bool composeFileMask(const FileMaskParts & parts, std::string & mask, std::string * error = nullptr);
bool validateFileMask(const std::string & mask, std::string * error = nullptr);
// Which of `entries` match the WinSCP file mask `mask` ("*.txt", "*.jpg; *.png | thumb*", "*>1M", a
// trailing "/" for directories): matches[i] for entries[i]. An empty mask matches everything.
// Returns false (and everything matching) for an invalid mask.
bool matchFileMask(const std::string & mask, const std::vector<DirEntry> & entries, std::vector<bool> & matches,
                   std::string * error = nullptr);

// Transfer a single file over the live SFTP session (TTerminal CopyToRemote/CopyToLocal).
// localPath/remotePath are full paths; the target is a directory. Returns true on success;
// on failure `error` (if non-null) gets a human-readable message.
// `plain` = an internal transfer of exactly this file (edit / open / compare / drag-out / new file):
// binary, no file mask, no renaming, no speed limit, no .filepart - the user's Transfer Settings
// are for the transfers they start, and e.g. a mask of "*.jpg" must not stop F4 from opening a .txt.
bool uploadToRemote(const std::string & localPathUtf8, const std::string & remoteDirUtf8,
                    std::string * error = nullptr, bool plain = false, const TransferSettings * settings = nullptr,
                    bool createOnly = false);
bool downloadFromRemote(const std::string & remotePathUtf8, const std::string & localDirUtf8,
                        std::string * error = nullptr, bool plain = false, const TransferSettings * settings = nullptr);

// Remote file operations on the live SFTP session (TTerminal). `name` is the entry name in the
// current remote directory (rename/delete look it up in the live listing). Return true on success.
// A true result means the directory was created. A mode failure is separate.
bool remoteMakeDir(const std::string & nameUtf8, std::string * error = nullptr,
                   const std::string &mode={},std::string *modeError=nullptr);
// Never recurse into newly appeared children during retention cleanup.
bool removeSftpEntry(int session, const std::string &absolutePath, bool directory);
bool remoteDelete(const std::string & nameUtf8, std::string * error = nullptr, bool absolute = false);
bool editorSftp();
bool updateExisting(int session, const std::string &target, int fd, long long size, bool &changed, std::string &error);
bool publishEditorFile(const std::string &from,const std::string &to,bool replace,std::string &error);
bool serverSha256Supported();
std::string serverSha256(const std::string &path);
bool exclusiveRenameSupported();
bool moveWithoutReplacement(const std::string & from, const std::string & to, std::string & error);
bool exclusiveRename(const std::string & from, const std::string & to, std::string & error);
bool remoteFilePresent(const std::string & pathUtf8);
bool remoteRename(const std::string & oldNameUtf8, const std::string & newNameUtf8,
                  std::string * error = nullptr);

// Current unix permissions of a remote entry as an octal string (e.g. "644"), empty if unknown.
std::string remoteFileOctal(const std::string & nameUtf8);
// Set remote permissions from an octal string. Returns true on success.
bool remoteChmod(const std::string & nameUtf8, const std::string & octalUtf8, bool recursive = false, std::string * error = nullptr);

//--- properties: permissions, owner, group ---
struct RemoteProps
{
  bool setTime=false;
  std::int64_t modified=0;
  bool setRights = false;  std::string octal;      // e.g. "644" (or "0644")
  bool addXToDirs = false;                         // recursive: directories also get x where r is set
  bool setOwner = false;   std::string owner;      // as typed: a name, a numeric id, or "name [id]"
  bool setGroup = false;   std::string group;
  bool recursive = false;                          // apply to a directory's contents too
};
// Owner and group of entries of the CURRENT remote directory, as WinSCP's Properties dialog shows
// them, and the users / groups the session knows (for the drop-down lists).
struct OwnershipInfo
{
  bool byId = false;                          // the session changes ownership by numeric id only (SFTP before
                                              // version 4): values read "name [id]" ("[id]" without a name)
  std::string owner, group;                   // what all the named entries share; "" when they differ
  std::vector<std::string> owners, groups;    // known users / groups; empty when the server cannot change them
};
bool requestOwnershipList(OwnershipInfo & result);
OwnershipInfo remoteOwnership(const std::vector<std::string> & names);

// Change the properties of an entry of the CURRENT remote directory. Only the parts marked "set" are sent.
bool remoteSetProperties(const std::string & nameUtf8, const RemoteProps & props, std::string * error = nullptr);

// Create a link named `name` in the current remote directory pointing to `target`
// (symbolic = false: a hard link, where the server supports it).
bool canReplaceLink();
std::string remoteLinkText(const std::string & path);
bool replaceRemoteLink(const std::string & path, const std::string & temporary,
                       const std::string & expected, const std::string & target);
bool remoteCreateLink(const std::string & nameUtf8, const std::string & targetUtf8, bool symbolic, std::string * error = nullptr);

// Server-side copy ("Duplicate") / move of an entry of the current remote directory into `targetDir`
// under `newName` (empty = same name). No data passes through this machine.
bool remoteDuplicate(const std::string & nameUtf8, const std::string & targetDirUtf8, const std::string & newNameUtf8, std::string * error = nullptr);
bool remoteMoveTo(const std::string & nameUtf8, const std::string & targetDirUtf8, const std::string & newNameUtf8, std::string * error = nullptr);

// What the active session's protocol/server can do (WinSCP disables what is not available).
enum class Capability { ChangeMode, ChangeOwner, ChangeGroup, SymbolicLink, HardLink, RemoteCopy, RemoteMove,
                        SpaceAvailable, Rename, AnyCommand, ChangeTime };
bool remoteCapable(Capability capability);
bool commandAvailable(int session);
std::string commandHost(int session);
struct CommandResult {
  int code=-1;
  std::string output,errors;
};
CommandResult runCommand(int session,const std::string &directory,const std::vector<std::string> &argv);

// Disk space of the file system holding `path` (SFTP statvfs / space-available extensions, WebDAV quota).
// Read-only, non-following block accounting on an existing SCP shell.
using StorageList=std::function<std::vector<DirEntry>(const std::string &,std::string *)>;
using StorageVisit=std::function<void(const StorageList &)>;
using StorageLine=std::function<void(const std::string &)>;
using StorageProbe=std::function<bool(const std::string &,bool,std::atomic<bool> &,const StorageLine &,const StorageVisit &)>;
using SearchRead=std::function<bool(const std::string &,std::int64_t,const directorySync::VerificationSink &)>;
using SearchVisit=std::function<void(const StorageList &,const SearchRead &)>;
using SearchProbe=std::function<bool(const std::string &,bool,std::atomic<bool> &,const StorageLine &,const SearchVisit &)>;
SearchProbe searchProbe(int sessionId);
StorageProbe storageProbe(int sessionId);
void interruptStorage(std::atomic<bool> &stop);
bool storageBlocks(const std::string & root, const std::function<void(const std::string &)> & line);
struct SpaceInfo { std::int64_t total = 0, unused = 0, totalForUser = 0, unusedForUser = 0; };
// Create on the UI thread, execute on a worker. No foreground terminal access from the worker.
struct LogChunk {
  std::int64_t offset=0,total=-1;
  std::string bytes,identity;
};
using LogProbe=std::function<LogChunk(std::int64_t)>;
LogProbe logProbe(int sessionId,const std::string &path);
using ArchiveCommand = std::function<std::string(const std::string &, const std::string &, const std::function<bool()> &)>;
ArchiveCommand archiveCommand(int sessionId);
using ResourceProbe = std::function<std::vector<std::string>()>;
ResourceProbe deploymentCommand(int sessionId,const std::string &directory,
    const std::vector<std::string> &args,const std::function<bool()> &cancel);
enum class ServerAction { Start, Stop, Restart };
struct ServerItem {
  std::string name,state,identity;
  std::string project,service;
  std::vector<ServerItem> members;
};
LogProbe containerLogProbe(int sessionId,ServerItem item);
ResourceProbe userCron(int sessionId,std::string expected,std::string encoded,const std::function<bool()> &cancel);
ResourceProbe changeService(int sessionId,ServerItem item,ServerAction action,const std::function<bool()> &cancel);
ResourceProbe changeContainer(int sessionId,ServerItem item,ServerAction action,const std::function<bool()> &cancel);
enum class ResourceView { System, Load, Comparison, Processes, Services, Containers, Mounts, CronCount, OsVersion };
ResourceProbe readServer(int sessionId,ResourceView view,const std::function<bool()> &cancel);
ResourceProbe resourceProbe(int sessionId,bool load=false);
using SpaceProbe = std::function<bool(SpaceInfo &)>;
SpaceProbe spaceProbe(int sessionId, const std::string & path);
bool remoteSpaceAvailable(const std::string & pathUtf8, SpaceInfo & info, std::string * error = nullptr);

// "Server and protocol information" of the active session, as label/value rows per section.
struct InfoRow { std::string label, value; };
struct SessionInformation
{
  std::string protocol;              // e.g. "SFTP-3", "FTP", "WebDAV", "S3"
  bool encrypted = false;            // SSH or TLS
  std::int64_t loginSecs = 0;        // when the session was opened (seconds, local time; see DirEntry::mtimeSecs)
  std::vector<InfoRow> session;      // protocol, encryption, compression, server software, fingerprints
  std::vector<InfoRow> capabilities; // "Can change permissions" -> "Yes"/"No", ...
  std::string additional;            // free text from the server (SFTP extensions, FTP FEAT, ...)
};
SessionInformation sessionInformation();

//--- find files / directory sizes ---
struct FoundFile
{
  std::string path;        // full path
  std::string dir;         // directory it is in
  std::string name;
  std::int64_t size = 0;
  bool isDir = false;
  bool link = false;
  std::int64_t modifiedSecs = 0;
  std::string modified;    // formatted timestamp
};
// Recursive search below `dir` for entries matching `mask` (WinSCP file mask: "*.txt", "*.log; *.tmp",
// "*.jpg | thumb*", "*>1M", ...). `onFound` is called for every match, `onDirectory` when a directory
// is entered; either may return true to stop. Returns false with `error` set if the search failed
// (a stopped search is not a failure). Blocking; call from a worker thread.
bool remoteFind(const std::string & dir, const std::string & mask,
                const std::function<bool(const FoundFile &)> & onFound,
                const std::function<bool(const std::string &)> & onDirectory, std::string * error = nullptr);
bool localFind(const std::string & dir, const std::string & mask,
               const std::function<bool(const FoundFile &)> & onFound,
               const std::function<bool(const std::string &)> & onDirectory, std::string * error = nullptr);

struct SizeResult { std::int64_t bytes = 0; int files = 0; int dirs = 0; };
// Total size of one entry of the CURRENT remote directory (a directory is summed recursively).
// `cancelled` (optional) is polled; returning true stops the calculation (the result is then partial
// and the function returns false with an empty error).
bool remoteCalculateSize(const std::string & name, SizeResult & result,
                         const std::function<bool()> & cancelled = nullptr, std::string * error = nullptr);
bool localCalculateSize(const std::string & path, SizeResult & result,
                        const std::function<bool()> & cancelled = nullptr, std::string * error = nullptr);

void disconnectSftp();   // closes + removes the active session (tab)

//--- session tabs (multiple concurrent connections) ---
//--- endurance (WinSCP's Preferences > Endurance) and session upkeep ---
struct Endurance
{
  int reopenAuto = 5000;      // ms: a session that breaks during a transfer reconnects after this (0 = asks)
  int reopenAutoStall = 60000;// ms: a stalled session (server silent) is reconnected after this (0 = off)
  int reopenTimeout = 0;      // ms: keep reconnecting for this long (0 = unlimited)
};
void setEndurance(const Endurance & e);
// The engine's upkeep of the open sessions (TTerminal::Idle, as WinSCP runs it when the application is
// idle): keepalives, and noticing a connection the server or the network has closed. Skipped while
// the engine is busy (a transfer, or this thread inside an engine call). Returns the sessions found
// lost by this call, each once.
struct LostSession { int index = -1; bool active = false; std::string reason; };
std::vector<LostSession> idle();
// Why the active session was lost, if known ("Network error: Software caused connection abort").
std::string sessionLostReason();
// The active session's loss has been dealt with (offered to reconnect): idle() does not report it again.
void acknowledgeLost();
int sessionCount();                 // number of open sessions
int activeSession();                // index of the active session (-1 if none)
// A number that identifies the active session for as long as its tab exists (the index changes when
// another tab is closed; a reconnect keeps the id). 0 if there is no session.
int activeSessionId();
bool sessionWriteAllowed();
bool s3Request(int session,S3Action action,const std::string &bucket,const std::string &key,
               const std::string &argument,S3Result &result,std::string &error,const S3Write &write={});
bool objectAcl(int session,const std::string &folder,const std::string &name,
               std::string &result,std::string &error,const std::string &body={},const std::string &digest={});
int sessionIndex(int id);
bool canDetachTransfer();
// Read an open session without switching the active terminal. Never persist this copy.
bool connectedSession(int index, ConnectOptions * options = nullptr);
std::string sessionLabel(int i);    // "user@host" for tab i
void switchSession(int i);          // make session i active (-1 clears the foreground binding) (subsequent remote calls target it)
void closeSession(int i);           // close + remove session i

//--- parallel-transfer connection pool (extra connections to the same server) ---
// Open an additional connection to the primary's server. Returns a handle (>=1) or 0 on failure.
using DeploymentStage=std::function<bool()>;
DeploymentStage deploymentStage(int session,const std::string &source,const std::string &dir,const TransferSettings &settings);
bool parallelSupported();
std::shared_ptr<std::mutex> ftpSocket(int handle);
int openParallelConnection(std::string * error = nullptr);
void setProgressSinkVia(int handle, const std::function<bool(const TransferProgress &)> & cb);
bool uploadVia(int handle, const std::string & localPath, const std::string & remoteDir, std::string * error = nullptr, const TransferSettings * settings = nullptr);
bool downloadVia(int handle, const std::string & remotePath, const std::string & localDir, std::string * error = nullptr, const TransferSettings * settings = nullptr);
void closeParallelConnection(int handle);
void closeParallelConnections();

// Orderly teardown at application exit: closes the parallel connections and every session while
// the engine is still fully alive. Without it they were destroyed by static destructors after
// exit(), in an order where the engine's own statics (mutexes) were already gone ->
// "mutex lock failed" abort = a crash report on every quit with a session open.
// Returns false if the engine stayed busy (a transfer still running) for timeoutMs; the caller
// should then leave with _exit() so no destructor touches the engine underneath the worker.
bool shutdown(int timeoutMs);

//--- directory synchronization (TSynchronizeChecklist) ---
using SyncItem = directorySync::SyncItem;
bool readSftpPrefix(const std::string & path, std::int64_t bytes, const directorySync::VerificationSink & sink);
bool syncReadRemoteFile(const std::string & path, const std::string & tempDir, std::string & error,
                        const directorySync::VerificationSink & sink = {});
bool syncCanStreamVerification();
bool syncCanRemoveFolders();
bool syncRemoveEntry(const std::string & path, bool directory, std::string & error, bool allowFtp = false);
bool syncMoveFile(const directorySync::SyncItem &,std::string &error);
bool syncMarkDeletion(int index, bool remote);
// SCP writes to the final name. Remember the active source across a hard exit.
struct ScpRetry {
  virtual ~ScpRetry() = default;
  virtual bool pending() const = 0;
  virtual int direction(const std::string & local, const std::string & remote,
                        std::int64_t localSize, std::int64_t remoteSize) = 0;
  virtual void started(bool download, const std::string & path, std::int64_t size) = 0;
};
// Compare localDir vs remoteDir. mode: 0 = mirror local->remote, 1 = mirror remote->local, 2 = both.
// `del` includes deletions of extra files on the target. Returns the change list and keeps an internal
// checklist for synchronizeApply(). On failure returns empty + sets error.
// `subdirs` = false compares the two directories' own files only.
std::vector<SyncItem> synchronizeCollect(const std::string & localDir, const std::string & remoteDir,
                                         int mode, bool del, std::string * error = nullptr, bool subdirs = true,
                                         const std::string & exclusions = {}, ScpRetry * retry = nullptr,
                                         const std::vector<std::string> *selection = nullptr);
bool synchronizeApply(std::string * error = nullptr, ScpRetry * retry = nullptr);    // execute the collected checklist
void synchronizeRelease();                                // free the checklist

} // namespace engine

#endif
