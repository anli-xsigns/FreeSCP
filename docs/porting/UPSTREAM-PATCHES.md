# Upstream source edits (guarded; Windows build unaffected)

Minimal, guarded edits to source/ for the native port. Each is `#ifdef`-guarded so the
Windows/C++Builder build is byte-identical.

- **FSC-340** adds a native-only file callback to CopyParam and Terminal.
  Folder reports use actual upload and download completion events.

- **FSC-320** adapts the credential handling of `ad2d49783` to the fork's
  private transfer terminals in `native/ui-qt/enginebridge.cpp`. Tunnel state
  comes from the terminal. Key passphrases and login passwords stay separate.
  The existing proxy configuration supplies its own credentials. File-operation
  changes are tracked separately under FSC-321.
- **source/core/SecureShell.cpp and HierarchicalStorage.cpp** adapt the host
  key persistence fix from `bebfc65d5`. Native saves use a private temporary
  file and replace the INI after successful write, sync and close. Host key
  writes report errors and never retry by truncating the old file. Native
  keyboard-interactive password reuse requires one hidden password field.
  The Qt changes bind saved values to the original recipient and render server
  labels as plain text. Run `tests/recipients.py`, `tests/hostkeys.py` and
  `tests/proxyroutes.py` with the built ui-qt directory as their argument.
- **source/core/SftpFileSystem.cpp and .h** — expose a POSIX-only watcher
  operation next to the private SFTP packet class. ExistingSftp.inc verifies
  the path and handle, opens without creation and writes by handle only.

- **source/core/SessionData.cpp** — default native SSH sessions to no GSSAPI.
  Only an explicit profile choice enables Kerberos.
- **source/putty/ssh/userauth2-client.c** — with FREESCP_GSSAPI, a ticket-only
  request excludes password, interactive and public-key authentication and
  requires a GSSAPI MIC before accepting success. Other sessions are unchanged.

- **source/core/S3FileSystem.cpp and .h** — the native properties dialog
  needs the original object ACL XML. The Unix adapter uses the session's
  existing request context and refuses directories and empty object keys.

- **source/core/SessionInfo.cpp** — native S3 sessions accept transient tokens.
  Mask the session header and omit diagnostic lines containing the token.

- **source/putty/ssh/mainchan.c**, **connection2-client.c**, **agentf.c** — the
  Unix adapter has synchronous agent queries instead of a raw socket stream.
  Bind the socket to the accepted session, report refusal, and dispatch only
  identity listing and signing through the native adapter. Windows retains its
  existing stream and callback paths.

- **source/core/RemoteFiles.cpp** — the native build reads the numeric time zone
  from SCP `ls --full-time` listings. The compatibility layer converts the
  timestamp to local time before comparison. **source/core/RemoteFiles.h**
  records whether that conversion succeeded. **source/core/ScpFileSystem.cpp**
  applies the profile clock correction only to listings without a usable zone.
  These native-only guards prevent a second offset on an unambiguous instant.

- **source/putty/defs.h** — `HAVE_AES_NI` guarded by `_WIN32` AND x86: only the upstream Windows x86
  build uses hardware AES-NI; the native port (macOS arm64 + Linux x86) uses software AES. (Was
  unconditional `1` under WINSCP; the native AES-NI build garbles decryption — see the Linux section.)
- **source/core/SecureShell.h** — `typedef UINT_PTR SOCKET;` wrapped in `#ifdef _WIN32`; the
  `#else` branch is `typedef int SOCKET;`, identical to PuTTY platform.h's own
  `typedef int SOCKET` so the two coexist as a legal redefinition. This keeps the header
  self-contained for the header-parse guard (which omits putty includes) while matching the
  putty backend's fd type. Avoids the engine↔putty SOCKET type clash.
- **source/core/PuttyIntf.cpp** — `HasGSSAPI()` body guarded with `#ifdef NO_GSSAPI` (returns
  false); GSSAPI/Kerberos is not yet wired on the native build.
- **source/core/Terminal.h** — under `#ifndef _WIN32`, two inline bridges `WinscpToEventEx` /
  `WinscpToEvent` between the 3-arg `TProcessFileEvent` and 4-arg `TProcessFileEventEx`. Delphi
  permits casting between these closures; the ported `std::function` types can't convert, so
  genprops rewrites the two arity casts in Terminal.cpp to call these. Compiled out on Windows
  (the typedefs are `__closure`s there).
- **source/core/FileBuffer.h / FileBuffer.cpp** — extra `TSafeHandleStream(void *)` ctor under
  `#ifndef _WIN32`. Native callers cast OS file handles to `THandle` (which is `void*` in the
  rtlcompat layer, since it doubles as the Win threading HANDLE), so the existing `(int)` ctor
  doesn't match; the new ctor unpacks the fd via `reinterpret_cast<intptr_t>`. On Windows
  `THandle` is integer-convertible so the `(int)` ctor already serves and this is compiled out.

- **source/core/Common.h** — `IsWideChar` made `inline` (was a non-inline function body in a
  header → ODR multiple-definition once more than one TU odr-uses it under clang). `inline` is
  valid on every compiler; no behavior change.
- **source/core/Terminal.cpp** — the FTP/WebDAV/S3 branches of `TTerminal::Open()` are guarded
  `#ifdef _WIN32`; on the native build they `throw` "not supported yet" instead of instantiating
  `T{FTP,WebDAV,S3}FileSystem` (those backends are Phase 4). Keeps the engine SFTP/SCP-only so it
  links without pulling the unported filesystem classes.
- **source/core/SessionInfo.cpp** — `TSessionLog::GetCmdLineLog` guards the `TManagementScript`
  (scripting, unported) password-masking under `#ifdef _WIN32`; the headless engine logs no
  command line so there is nothing to mask.
- **source/core/SftpFileSystem.cpp** — `TSFTPPacket::PeekCardinal/GetCardinal/CanGetCardinal`
  used `sizeof(unsigned long)` for the SFTP 4-byte cardinal. `unsigned long` is 8 bytes on LP64
  (macOS/Linux) vs 4 on Windows (LLP64), so reads over-consumed 4 bytes each and desynced every
  SFTP response (e.g. SSH_FXP_NAME count came out as 7 instead of 1). Hardcoded the cardinal width
  to 4 — identical to `sizeof(unsigned long)` on Windows, so no behavior change there.
- **source/core/Configuration.cpp** — `GetStorage()` resolves `stDetect` to `stIniFile` under
  `#ifndef _WIN32`. There is no Windows registry on the native port, so storage (incl. host-key
  storage, which otherwise built a registry-backed `TRegistryStorage` whose `RootKey==NULL` made
  `RootKeyToStr` call `Abort()` during host-key save) must be INI/file-backed. On Windows the
  detection is overridden by TWinConfiguration as before.
- **source/putty/be_list.c** — `appname` wrapped in `#ifndef MPEXT`; WinSCP's PuttyIntf.cpp supplies
  it under MPEXT (the engine build defines MPEXT), so the PuTTY original would duplicate it at link.
  (The same guard on `get_remote_username` in **settings.c** was DROPPED with the 6.7.1 merge:
  PuttyIntf.cpp no longer defines it, so settings.c is unmodified again.)

All other reconciliation is done outside source/ (native/putty/include shims, genprops, the
rtlcompat/platform layers).

## Phase 4 — neon (libs/neon) guarded portability fixes

The WinSCP neon fork conflates "WINSCP integration" with "Windows". We build neon natively with
`-DWINSCP` (the engine/NeonIntf need the WinSCP hooks: NE_207_LIBERAL_ESCAPING, NE_DBG_WINSCP_*,
etc), so the WINSCP branches that were written for Windows must be `_WIN32`-guarded. All are
`#ifdef`-guarded so the upstream Windows build is byte-identical.

- `libs/neon/src/ne_defs.h` — under `NE_LFS` (WebDAVFileSystem.cpp defines it) `off64_t` was only typedef'd for _MSC_VER/__BORLANDC__; added `#if !defined(_WIN32) && !defined(__BORLANDC__) typedef off_t off64_t;` (off_t is 64-bit on LP64).
- `libs/neon/src/config.h` — the whole config is `#ifdef WIN32`. Added an `#else` (non-Windows)
  branch that `#include "neon_config_unix.h"` (captured autotools output, lives in `native/neon/`).
  Without this, non-Windows builds get an empty config (no NE_FMT_*, no HAVE_*).
- `libs/neon/src/ne_openssl.c` — `#include <windows.h>` (WinSCP Windows cert-store) wrapped in
  `#ifdef _WIN32`.
- `libs/neon/src/ne_socket.c` — three `#ifdef WINSCP` blocks using `ioctlsocket(fd, FIONBIO, …)`
  (Windows non-blocking-socket) changed to `#if defined(WINSCP) && defined(_WIN32)`, so unix takes
  the existing `#else` `fcntl(O_NONBLOCK)` path.

Result: all 26 portable `libs/neon/src/*.c` compile on clang/arm64; `native/neon/CMakeLists.txt`
produces `libneon.a`. (Linking into the engine + the WebDAV/S3 TUs is the next Phase 4 step; see
STATUS.md.)

## Phase 4 — Terminal.cpp WebDAV Open() un-guarded

`source/core/Terminal.cpp` TTerminal::Open(): the WebDAV branch's `#ifdef _WIN32` guard (which
threw "WebDAV protocol is not supported on this build yet") is removed now that TWebDAVFileSystem
builds natively — it unconditionally does `new TWebDAVFileSystem(this); Open()`. The FTP and S3
branches remain guarded (those backends are not built yet). The Windows build is unaffected (it
always ran this code). Marked `// WINSCP-NATIVE-PORT`.

## Phase 4 — libs3 + Terminal.cpp S3 (guarded)

- `libs/libs3/src/request.c`: (1) the `SYSTEMTIME`/`GetSystemTime` request-date block (a WinSCP
  "PuTTY ltime" replacement) is `#ifdef _WIN32`-guarded; the `#else` uses `gmtime_r` (UTC). (2)
  `neon_read_func` return type changed `int` -> `ssize_t` to match neon's `ne_provide_body` typedef
  (C++ rejects the mismatch at `ne_set_request_body_provider`; harmless on Windows). Built as C++.
- `source/core/Terminal.cpp`: S3 branch of TTerminal::Open() un-guarded (TS3FileSystem now builds
  natively via libs3). FTP branch remains guarded.

## source/filezilla S_un.S_addr -> s_addr (FTP port)
AsyncProxySocketLayer.cpp, FtpControlSocket.cpp: `sin_addr.S_un.S_addr` -> `sin_addr.s_addr`.
Safe on Windows too — `<winsock2.h>` defines `#define s_addr S_un.S_addr`, so `.s_addr` is the
portable spelling. Needed because POSIX `struct in_addr` has no `S_un` union member.

## FTP backend (Phase 8) — guarded source edits
- source/core/Terminal.cpp: un-guarded the fsFTP branch of TTerminal::Open() (FileZilla builds now).
- (SUPERSEDED 2026-11-16 - guard removed, see "Feature round" below) source/core/FtpFileSystem.cpp: PreserveDownloadFileTime body `#ifdef _WIN32`-guarded (handle-type
  mismatch on the native CFile); DeleteFile falls back to File->FileName for trailing-slash dir paths
  (both `#ifndef _WIN32`).
- source/filezilla/AsyncProxySocketLayer.cpp, FtpControlSocket.cpp: `sin_addr.S_un.S_addr` ->
  `sin_addr.s_addr` (portable; Windows winsock #defines s_addr to S_un.S_addr).
- **source/core/Terminal.cpp** — added `FOperationProgress = NULL;` to the TTerminal constructor
  init block (UNGUARDED — correct on every platform). The member was never initialized in the ctor,
  only assigned during/after an operation (set at DoStartOperation, cleared at line ~4072). Before
  the first `StartOperationWithFile` (delete/chmod/SetProperties/remote-move/calculate-size),
  `TryStartOperationWithFile` reads `OperationProgress` (== FOperationProgress) and, if non-NULL,
  dereferences `->Operation`. With the member uninitialized this was garbage → **nondeterministic
  SIGSEGV on the first delete/chmod/etc.** (the crash a user hit "sometimes" deleting a file). Upstream
  relies on it being NULL (there's a `DebugAssert(FOperationProgress == NULL)` before the first set) but
  never initializes it in the ctor — latent bug, masked on Windows by allocator zeroing / luck. Setting
  it NULL is what upstream already expects, so Windows behavior is unchanged.
- **source/core/SessionInfo.cpp** — (1) `TSessionLog::DoAddStartupInfo` now null-checks
  `GetGlobalOptions()` before `->LogOptions()`. On the native build `GetGlobalOptions()` returns NULL
  (no command-line options parser — interface_stub.cpp), so enabling session logging
  (`Configuration->Logging`) SIGSEGV'd on connect inside DoAddStartupInfo. Null is impossible on
  Windows (real options object), so unchanged there. (2) Added `fflush` after each log-line `fwrite`
  under `#ifndef _WIN32` so a stalled/killed session still leaves a complete log on disk.
All keep the Windows build intact.

## Native platform-layer fixes (native/putty/src — not upstream source/)

- **native/putty/src/uxnet.c `ns_try_flush`** — now calls `plug_sent(s->plug, bufchain_size)` after
  the send backlog shrinks. PuTTY's `ssh_sent` (the plug `sent` callback) unthrottles the connection
  AND queues the next chunk of BPP output; without it, once the socket's send buffer backlogs (any
  real/slow network) the transfer sent its first burst and then stalled forever — "Timeout waiting
  for server to respond" at ~3%. It never reproduced on localhost because the loopback send buffer is
  huge + fast, so the socket never backlogged and `plug_sent` was never needed. Reproduced locally by
  forcing a tiny `SO_SNDBUF`. THE upload-stall bug.
- **native/rtlcompat/src/Threading.cpp `WaitForMultipleObjects`** — `INFINITE` timeout was computed as
  1 ms (so infinite waits returned spuriously after 1 ms). Now loops without a deadline when INFINITE.

## Linux x86-64 port (clang 18 + libstdc++ + GNU ld) — guarded source/ edits

Surfaced bringing up the **Linux x64** build. All keep Windows and macOS byte-identical (guarded or a
true no-op there). Most of the Linux work is in `native/` (no source edit) — see STATUS.md's Linux
section. The two new `source/` touches (plus the defs.h `_WIN32` tightening above):

- **source/core/Exceptions.h** — `ExtException::FMoreMessages` now has a `= nullptr` member
  initializer (UNGUARDED — correct everywhere, same class as the `FOperationProgress` fix above).
  `AddMoreMessages`/`QueryUserException` test `FMoreMessages == NULL` before allocating/using it, and
  ExtExceptions are usually **thrown as stack temporaries** (never heap-allocated). Delphi zero-fills
  instance fields; standard C++ does not. On Linux (glibc malloc / stack) the field was garbage → the
  error-reporting path crashed (`TStrings::Assign`/`->Count` on a garbage pointer) the moment any remote
  op returned an error (e.g. creating an existing dir, or the existence-probe during rename). macOS
  happened to see zeroed memory; Windows (Borland zero-init) already gets NULL — explicit init changes
  nothing there.
- **source/core/Terminal.cpp** — the 1-arg `TTerminal::LogEvent(const UnicodeString&)` definition
  carried a stray `inline`, so the compiler emitted no out-of-line symbol and cross-TU callers (e.g.
  WebDAVFileSystem) failed to link. Dropped the `inline` **off Windows** via
  `#if defined(_WIN32)`, so Windows keeps the original token byte-for-byte. (It was first dropped on
  Linux only, on the belief that macOS ld64 keeps a weak copy — true only for unoptimized builds; the
  macOS Release build then failed to link with `TTerminal::LogEvent` undefined.)

## Added with the WinSCP 6.7.1 merge (2026-11-13)

- **source/core/Common.cpp** — `FileGetSymLinkTargetSafe()`: the body reads NTFS reparse points
  (`DeviceIoControl(FSCTL_GET_REPARSE_POINT)`). Under `#ifndef _WIN32` it returns
  `FileGetSymLinkTarget()` (a `readlink`), which has the same "does not open the target, does not
  throw" contract. The Windows body is unchanged inside `#else`.
- **source/core/RemoteFiles.cpp** — `TFileOperationProgressSink` and the
  `TSynchronizeChecklistFileOperation` member definitions (local↔local synchronization through the
  Windows shell `IFileOperation` COM API, Issue 2020) are wrapped in `#ifdef _WIN32`. The class is
  still declared in RemoteFiles.h; nothing in the port instantiates it yet. A native implementation
  (plain recursive copy/delete) is the way to expose that feature later.
- **source/core/HierarchicalStorage.cpp** — `TIniFileStorage::Flush()`: a failed *implicit* save
  (the file cannot be created or written: missing/read-only directory, full disk) is logged and
  dropped under `#ifndef _WIN32` instead of thrown. History: the destructor used to call `Flush()`
  and a throwing destructor is `std::terminate()` in standard C++, so we wrapped it. Upstream fixed
  that itself in Issue 2487 (2026-11-19: the destructor swallows, and every writer calls `Flush()`
  explicitly) - our destructor patch is gone, but the explicit `Flush()` in `TSecureShell::StoreHostKey`
  / `TTerminal::CacheCertificate` / `SetBannerData` now throws in the middle of connecting, which
  ended the connection whenever the engine's cache file was not writable ("Can't create file ...
  Authentication failed"). In the port that file is only a cache, so the session carries on as
  "connect once". Explicit saves (`Explicit` storage) still throw. Covered by `e2e-ssh.sh`
  ("unwritable INI does not abort the connection").
- **source/core/Terminal.cpp** — the `LogEvent` `inline` guard is now `#if defined(_WIN32)` (was
  `_WIN32 || __APPLE__`): macOS Release builds do not keep the weak out-of-line copy either.
- **libs/neon/src/ne_socket.c** — `ne_sock_sspi_init()` (new upstream entry point for delayed SSPI
  initialisation) calls `ne_sspi_init()` unconditionally; guarded with `#ifdef HAVE_SSPI`, returning
  0 otherwise (SSPI is Windows integrated authentication).
- **libs/libs3/src/request.c**, **source/core/FileBuffer.{h,cpp}**, **source/core/SessionInfo.cpp**,
  **source/putty/defs.h** — existing patches re-applied on top of upstream's rewritten lines
  (`TSafeHandleStream(NativeUInt)`, the new `HAVE_*` crypto switches, `static_cast<FILE *>`).
- **source/core/Common.h** — our `inline IsWideChar` fix is gone: upstream turned it into a macro.
- **source/filezilla/AsyncProxySocketLayer.cpp** — `sin_addr.S_un.S_addr` → `sin_addr.s_addr` (two
  remaining places; the others vanished with upstream's removal of proxy listen support).
- **source/core/NeonIntf.cpp** — `SetNeonTlsInit` / `ne_init_ssl_session` / `DestroyNeonSession`:
  upstream (6.7) stores the TLS-init `__closure` as its two `TMethod` words and rebuilds it with
  `MakeMethod`. A ported closure is a `std::function` and cannot be split that way (every HTTPS
  WebDAV / S3 connection trapped). Under `#ifndef _WIN32` the session keeps a heap copy of the
  callback instead.
- **source/core/HierarchicalStorage.cpp** — `EscapedBom` was a global initialised from `Bom`, a
  global of Common.cpp: link-order dependent, and with GNU ld it ran first and crashed at program
  start on Linux. Under `#ifndef _WIN32` it is a function-local static built from the literal.

## Feature round 2026-11-16

- **source/core/Configuration.cpp** — `TConfiguration::GetLocalEOLType()` returns `eolLF` under
  `#ifndef _WIN32` (was a hard-coded `eolCRLF`): local text files end lines with LF on macOS/Linux, so
  a text-mode download from a Unix server must not add a CR, and an upload to a CR/LF server must
  convert LF -> CR/LF.
- **source/core/Common.cpp** — `DoRecursiveDeleteFile` enumerates `IncludeTrailingBackslash(FileName) + L"*"`
  under `#ifndef _WIN32` instead of `FileName + L"\\*"`: the literal backslash ended up inside the
  paths of the files to delete, so Synchronize could not remove a local directory with content.
- **source/core/FtpFileSystem.cpp** — REMOVED our earlier `#ifdef _WIN32` guard in
  `TFTPFileSystem::PreserveDownloadFileTime`: the FileZilla compat `CFile` now hands over the same
  fd-packed `HANDLE` as `CreateFile`, and `SetFileTime` is implemented, so the upstream line runs
  unchanged (FTP downloads keep the file time). The file is back to upstream at that spot.

- **source/core/Common.cpp** — `DoRecursiveDeleteFile`, second guard (`#ifndef _WIN32`): an entry that
  is a symbolic link (`FileGetSymLinkTarget`) is deleted as a file. The attribute the port reports
  follows the link, so a link to a directory was entered and its target emptied.
- **source/filezilla/FtpControlSocket.cpp** — `CFtpControlSocket::Cancel` (`#ifndef _WIN32`): when a
  transfer is cancelled in `FILETRANSFER_WAITFINISH`, `m_skipReply` is set only if the final reply
  has not been received yet (`nGotTransferEndReply & 1`). Upstream sets it unconditionally; if the
  226 was already consumed, the reply to the NEXT command is skipped and the session stalls until
  the time-out. (The same race exists upstream; kept guarded so the Windows tree is unchanged.)

## 2026-11-25 - password encryption on 64-bit Unix

- **source/core/Cryptography.cpp** - `hmac_sha1_data()` / `hmac_sha1_end()` xor the HMAC pads into the
  64-byte key through an `unsigned long *`, 16 words at a time. `unsigned long` is 32 bits on Windows
  (LLP64) and 64 bits on Linux and macOS (LP64): there the loop wrote 64 bytes past the key (the
  stack protector aborted the process) and the MAC was wrong. The pointer type is now the typedef
  `hmac_pad_word` = `unsigned int` under `#ifndef _WIN32`, `unsigned long` on Windows (unchanged
  there). This code is WinSCP's AES password protection (master password, `AES256EncyptWithMAC`) and
  its file encryption (`TEncryption`); nothing in the port had called it before the master password
  was added. The result is checked against an independent PBKDF2-HMAC-SHA1 / AES-256-CTR / HMAC-SHA1
  computation in `e2e-features.sh` (section "security"), i.e. it matches what Windows produces.
  Upstream `dev` still has the `unsigned long *`.

## 2026-12-20 - FTPS trusts the system's CAs; neon on http:// sessions

- **source/core/FtpFileSystem.cpp** - `TFTPFileSystem::GetOption(OPTION_MPEXT_CERT_STORAGE)`: when no
  `CertificateStorage` is configured, `UnixSystemCertificateFile()` (`native/core/UnixCertificates.cpp`:
  `$SSL_CERT_FILE`, OpenSSL's default file, the distributions' bundles) under `#ifndef _WIN32`.
  On Windows FileZilla's OpenSSL has no CAs either, but a certificate it cannot verify is then
  checked against the Windows certificate store (`WindowsValidateCertificate`); the port had a stub
  there returning false, so every FTPS server - Let's Encrypt included - was "not known". The
  fallback is deliberately here and not in `TConfiguration::GetCertificateStorageExpanded`: neon
  reads that too (next entry). `WindowsValidateCertificate` itself is now real as well (SecTrust on
  macOS, OpenSSL's default store elsewhere), in `native/core`.
- **source/core/NeonIntf.cpp** - `SetNeonTlsInit` hands the configured `CertificateStorage` to
  neon only for an `https` session (`#ifndef _WIN32`). `ne_ssl_set_certificates_storage`
  dereferences the session's TLS context, which an http:// session (S3 on a plain port, WebDAV
  over HTTP) does not have: with any CertificateStorage set - e.g. from an imported WinSCP.ini -
  such a connection crashed. Found when the first version of the fallback above was put in
  `GetCertificateStorageExpanded`. Upstream has the same latent crash.

- **source/core/Terminal.cpp** — on POSIX, `SynchronizedFileCheckModified` consults the
  thread-local hook in `winscp/SyncRetry.h` before deciding which side is newer.
  The Qt bridge installs it during SCP comparison when the folder pair has an
  interrupted binary transfer. A matching source path and size with a shorter
  destination selects the original source, even if the partial copy is newer.
  The selected sync direction and file masks still apply.

- **source/core/ScpFileSystem.cpp** — on POSIX, a scoped hook in
  `winscp/SyncRetry.h` routes SCP retry verification blocks to a comparison
  callback for the matching copy parameters. The usual file lifecycle leaves
  an empty temporary file. Normal downloads retain the stream writer.

## FTP restart markers

- **source/filezilla/FtpControlSocket.cpp** uses a POSIX-only restart marker from
  the serialized queue operation. Require a matching offset and a 350 response
  before sending RETR or STOR. Do not fall back to APPE or a new transfer after
  rejection. Ordinary transfers retain the original state machine.

## FSC-321 · POSIX transfers and conflict handling

- `ad2d49783` (file operations only, credentials in FSC-320). SysExtra and
  source/core/Common.cpp treat slash as the native separator and keep literal
  colons and backslashes. Common.cpp rejects NUL and traversal components.
  source/core/Terminal.cpp guards skipped transfers, link traversal and line
  breaks. source/filezilla/FtpControlSocket.cpp rejects multiline commands.
  The fork uses transfer::Job::removeOriginal and VerifiedMove for source
  retention instead of the reference queue.
- `091b36963`. LocalKey and Terminal.cpp match macOS Unicode spellings.
  The Qt bridge checks directory ancestry and link entries. Local moves use
  exclusive rename except for changes to the spelling of the same entry.
  The local queue publishes a new file from a temporary sibling with exclusive
  rename. A confirmed replacement keeps QSaveFile. Unsupported exclusive
  rename fails safely. See tests/listnames.h and the rtlcompat tests.
- `65a554713`. The FileZilla compatibility layer looks up UTF-8 names and
  returns modification times. FtpControlSocket.cpp splits native paths on
  slash. tests/transfernames.py checks both FTP time directions and literal
  SFTP names. tests/servermove.py covers failed and cancelled moves.

## FSC-322 · Concurrent transfers and log rotation

- `cb8228238` and `2f54b2a88`: native WcsCompat includes PerThread after the
  standard time declarations. test_perthread checks address, resolver and
  time results. tests/ftppair.py checks two independent FTP roots through
  one bridge process on macOS and both Linux architectures.
- `75e30123a` and `d7ab4da64`: source/core/Terminal.cpp reserves automatic
  ports during authentication. source/core/SecureShell.cpp iterates a snapshot
  of forwarding sockets with a membership check. tests/recipients.py runs
  simultaneous uploads with just three ports for three connections.
- `71ea1932b`: source/core/SessionInfo.cpp checks the reopened file before
  writing. The fork uses a separate private session writer for the Qt app.
  tests/sessionlogs.py exercises that writer during two SFTP transfers, with a
  test-only directory blocking the reopen, then verifies recovery and payloads.

## FSC-323 · Interactive move suggestions

Adapted `fda3eebcc` to the fork's immutable preview and one-shot Session.
The interactive one-way SFTP mirror can pair individual new files with
planned deletions when the basename, byte count and modification time match.
This is a suggestion, not proof of equal contents. The user chooses each
pair and explicitly confirms it. No pairing is applied by scheduled runs.
Directory rows, unsupported backends, and groups exceeding the preview's
4096-pair limit retain the ordinary plan.

The bridge rechecks both files and parent paths, uses the existing exclusive
SFTP or native rename, and disables both checklist entries only after success.
An error consumes the preview. Recompare before trying any remaining actions.
`tests/syncmoves.py` uses the actual Qt dialog with a disposable SFTP server
and audits opens, removals and renames in both directions.

## FSC-324 · Transient sync selection

Adapted `493c54def` to the fork's interactive dialog. The deduplicated union
of exact top-level names is passed on a transient Options copy. No selection
is saved in profiles. Filters still apply inside a selected folder. Both
panels and the selected entries are checked again before applying.
TSynchronizeOptions.Filter scopes engine collection. The bridge also unchecks
out-of-scope rows before they reach the move planner. Local comparisons skip
unselected subtrees during both scans. A partial run cannot establish a full
history baseline. A prior baseline is invalidated before changes.
See tests/syncselection.py and tests/syncmoves.py for isolated SFTP checks.

## FSC-325 · F5/F6 destination names

Adapted `1f99aea42` to the fork's shared submit path. The directory keeps
its existing meaning. A separate optional field takes a literal name or a
star pattern. The stem and extension are expanded before queue creation
(`*.bak` keeps the stem, `*.*` keeps the name). Reject invalid, duplicated and
self-replacing destinations as a batch. The existing transfer settings,
queue serialization, conflict handling and bridge already support a literal
targetName per item. The pattern is never saved to a preset.
See tests/targetmask.py for the offscreen dialogs and local/SFTP checks.

## FSC-326 · Ordered file color rules

Adapted the compiled mask matcher of `e8074847b` to the fork's existing
FSC-219 labels. Preferences → Panels edits an ordered list of masks and
label colors. Apply only explicit matches. The first matching rule colors
the name and adds a label dot. A manual label takes precedence, and clearing
it reveals the matching rule. Selected rows retain the system selection
palette. tests/colors.py exercises persistence, ordering, edits, invalid
masks, folders, refresh and contrast on local and SFTP panels.

## FSC-327 · File mask editor

Adapted `cf98e4050` using the engine's split and compose operations.
Transfer masks, text mode masks and color rules share the four-list
editor. A second parse must recover the same four lists. Unrepresentable
or overlong results cannot replace field text. Unchanged edits and Cancel
retain the original spelling. The F5/F6 destination pattern is independent.
See tests/maskeditor.py for both matchers and their Qt dialogs.

## FSC-328 · Folder sorting

Only the optional folder ordering from `c75c03f5c` is adapted. When sorting by
a non-name column, directories can use ascending natural names independently
of file direction. Explicit name ordering, the existing comparator, selection
restoration and deferred reordering while renaming remain in place. The
default is off. tests/listnames.py exercises the preference across restarts
on the local and SFTP panels.

## FSC-329 · Permissions for new remote folders

Adapted only the mkdir part of `516183ca5`. Keep the inline draft from
FSC-313. A trailing action on capable remote connections allows an optional
octal mode. Validate before creating. Apply non-recursively only after
successful creation and separate chmod failures from creation failures.
Refresh and report observed rights. tests/listnames.py checks actual SFTP
modes, cancellation, invalid input, conflicts and a denied chmod.

## FSC-330 · Optional Dock count for all open jobs

Adapt the count from `e0a61795d` to the existing FSC-127 tile. Use the
live queue samples for the optional total, independent of retained history.
Keep the active count as default and use it for pause detection in both
modes. No new notification. The macOS dock-test driver checks both counts,
tile rendering, queue removal and persistence in an isolated guest.

## FSC-331 · Install one public key

Adapt the public-key installation from `4d16225ab` only. Reuse the existing
SCP command channel on POSIX hosts with /usr/bin/python3 and the default
authorized_keys location. SFTP-only servers are unsupported. Validate the
public blob locally, discard comments, preview the account and require
confirmation. Recheck file identity and content under an advisory lock.
Append without replacing existing lines. This does not serialize unrelated
writers ignoring advisory locks. No password changes or key generation.
Run tests/installkey.py against test_sync_ui with Docker and OpenSSH for
the disposable Alpine sshd fixture and both login checks.

## FSC-332 · Cloud storage via rclone

Port the native filesystem, private Unix socket daemon and dynamic provider form
from `993caaf63` and `3251c3057`. Keep existing protocol numbers and native
credentials separate. Native-only hooks in SessionData and Terminal leave Windows
unchanged. The app uses its bundled executable, no PATH fallback. FreeSCP stores
the remote name, while rclone owns and refreshes its own configuration. Protect
that file separately. Password obscuring alone is reversible. Provider labels
and help come from rclone. An existing rclone remote can be selected or a new
one created. Editing and removal of external configurations stay with rclone.

Ship rclone v1.76.1 from https://downloads.rclone.org/v1.76.1/ with the MIT
notice in native/rclone/COPYING.rclone. See rclonerelease.h for all four ZIP
SHA-256 values. The offline macOS inputs include both original ZIPs under
rclone-cache. get-rclone.py verifies them before unpacking, adjusts the Mach-O
deployment marker and combines them. The local signer signs the helper before
the outer app. Linux packages use their own architecture.

Run native/scripts/e2e-rclone.py with the build directory. It checks a loopback
WebDAV target, original profile persistence, provider changes and simulated
OAuth completion and cancellation. No live OAuth provider is exercised.
Stage case-only renames even on WebDAV backends that fail to advertise case
insensitivity. Check the destination again before the second move. Recovery
after failure is best effort on backends without atomic renames.

## FSC-333 · SFTP file encryption

Adapt the native-only changes from `6184cbcc2` for the existing WinSCP file
format. Cryptography validates file names. Terminal and SftpFileSystem
refresh mixed directory listings, prompt before writing an existing plain
file and stage local output until the transfer has succeeded. A confirmed
plain destination applies to one path and one attempt. Background operations
without that confirmation must stop. Existing files are never bulk converted.

Use the system credential service only when expressly selected. Store the
enabled flag and a keychain preference with the site. A missing key prevents
the connection. Keep a separate backup before changing keys. The WinSCP
format does not authenticate content. Successful decoding alone cannot
establish integrity or prove that a key is correct.

Run tests/fileencryption.py with test_sync_ui and AsyncSSH. The reference
in tests/winscp_reference.py is the independent format fixture from the
same commit using Python cryptography. No Windows application is required.
The Linux isolated secret-service test exercises protected key persistence.

## FSC-335 · Reversible destination names

The optional percent policies run once after top-level name pattern expansion
and separately for each child in the existing name review. Encode the percent
sign itself. Restore a single canonical mapping and reject separators,
traversal and unsupported controls. Existing underscore and dash policies
retain their original indices. The queue stores validated literal destinations.
The native-only LiteralTarget field in CopyParam prevents WinSCP from
expanding a restored question mark or star as another wildcard.
Run tests/names.py against test_sync_ui for local and SFTP round trips.
