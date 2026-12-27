# Port status — single source of truth for progress

Update this whenever a target starts/stops building. Verify by actually building.

_Last updated: 2026-12-19 — **v0.6.0** released: SSH host keys verified and remembered as in WinSCP (security fix: unknown keys were accepted), parallel connections / reconnects pinned to the verified key; Connecting window with Cancel and an interface that keeps painting while the engine waits; WinSCP's automatic reconnect (Preferences > Endurance), server response timeout and keepalives per site; Preferences > Editors (external editors for F4) (see the last section)._

_Previous header:_ Last updated: 2026-12-19 — **v0.5.2**: Open Terminal logs in with the session's key (.ppk converted), jump host key, one Terminal window on macOS; a site keeps its remote / local directories (GitHub issue #2; see the last section)._

_Previous header:_ Last updated: 2026-11-25 — **v0.4.0** released: engine at WinSCP stable `b56534410` (6.7.1 + issues 2487, 2489, 2492); UI fidelity round - WinSCP-style panels, Properties with owner/group, links, duplicate / move to, filter, reconnect, keep remote directory up to date, editor, master password (see the last sections).

_Previous header:_ Last updated: 2026-11-16 — **v0.3.0**: feature round on top of 6.7.1 + a pre-release bug hunt (see the last two sections): SSH tunnel, proxies, 2FA prompts, FTPS, Transfer Settings + resume, Find Files, directory sizes, Compare Directories, side-by-side file comparison — and the platform-layer bugs that end-to-end testing of those exposed (time zones / file timestamps, FindFirst, port forwarding, socket event loop). See "Feature round" at the end. **Verified on macOS arm64 only; the Linux build has not been rebuilt with these changes.**_

_Previous header:_ Last updated: 2026-11-13 — engine synced to **WinSCP 6.7.1** (+ post-release fixes; PuTTY 0.85, neon 0.37.1, Expat 2.10.0). All 5 protocols re-verified end to end on macOS arm64 after the merge; see "Upstream sync to 6.7.1 + bug-hunt" at the end. **Linux build NOT re-verified after this sync.**_

_Previous header:_ Last updated: 2026-06-22 (v0.1.0 public) — branded **FreeSCP** (native macOS/Linux port of WinSCP). All 5 protocols operational; GUI now has session tabs, directory tree, bookmarks, Copy/Move dialog, richer toolbar, app icon. See entries at bottom._

## Current phase: 1.5 — compiling engine .cpp bodies (RTL bodies on demand)
Phase 0 ✅ (foundation). Phase 1 ✅ (35/36 headers parse). Now: compile .cpp into libwinscpcore.

## Buildable native targets
| Target | Status | Notes |
|--------|--------|-------|
| `native/rtlcompat` (+ tests) | ✅ builds + ctest green | UnicodeString (1-based UTF-16) + Property<T> proxy proven on clang arm64, `-fshort-wchar` |
| expat (vendored) | ✅ builds | `libexpat.a` arm64 via cmake, out-of-source (`/tmp/expat-build`) |
| `native/ui-qt` skeleton | ✅ builds + launches | Qt6 dual-pane Commander silhouette; `winscp-qt.app` opens (verified offscreen) |

## Done
- Architecture analysis of engine / GUI / libs coupling (3 explorer passes).
- CLAUDE.md, PLAN.md, STATUS.md.
- `native/` CMake scaffold (top-level + rtlcompat + ui-qt).
- Phase 0 proofs: rtlcompat keystone test, expat native build, Qt window builds+runs.

## Toolchain (macOS arm64)
- clang 14 (Xcode CLT) ✅, cmake 4 ✅, make ✅, git ✅, brew ✅
- qt6 ✅ (`/opt/homebrew/opt/qt`), nasm ✅, autoconf/automake/libtool ✅, pkg-config ✅

## Build commands
```sh
cd native && cmake -B build -DCMAKE_PREFIX_PATH=$(brew --prefix qt)
cmake --build build && ctest --test-dir build
# run GUI skeleton: open build/ui-qt/winscp-qt.app
```

## Phase 1 progress (RTL compat layer)
- ✅ RTL umbrella headers: vcl.h, System.hpp, SysUtils.hpp, Classes.hpp, Contnrs.hpp,
  System.SyncObjs.hpp, System.Types.hpp, winscp/{rtldefs,wintypes,AnsiStrings,UnicodeString}.
- ✅ `__property` solved: `native/tools/genprops.py` rewrites it to clang
  `__declspec(property)` (`-fms-extensions`); CMake generates shadow headers for all 36 core
  headers into `build/geninclude/core` (searched before source/core). Field targets (`Fxxx`)
  get generated accessors; methods used directly; indexed + RO/WO handled.
- ✅ `Common.h` (gateway header) parses; `Global.cpp` compiles into libwinscpcore.a.
- ✅ Header-parse regression guard (`winscpcore_parsecheck`): **35/36** core headers parse
  in the real CMake build. Only `PuttyIntf.h` is excluded — it needs the PuTTY backend
  (putty.h assumes the Windows platform layer), which is Phase 3.
- winscpcore_flags adds vendored include dirs (neon/src, expat/lib, libs3/inc) so WebDAV/S3
  headers resolve.
- RTL surface now covers: full string family + numeric/ANSI ctors; TVarRec/PResStringRec +
  std exceptions + Variant; streams; DelphiSet `Set<>`; `System::DynamicArray` (TBytes);
  TNotifyEvent/TThreadFunc/TShiftState; System:: & Classes:: aliases; Win typedefs
  (UINT_PTR/WPARAM/LPARAM/INFINITE/VS_FIXEDFILEINFO/TShortCut); stubs Masks/Registry/
  SysInit/Xml.XMLIntf/TCustomIniFile.

## Build note for .cpp bodies (important)
A `.cpp` in `source/core` resolves `#include "Foo.h"` to its **sibling raw header** first
(C++ quote-include rule), bypassing the `__property`-rewritten shadow in `geninclude`. So to
compile bodies, also emit shadow **.cpp** copies into `geninclude/core` (via genprops, which
is a no-op on files without `__property`) and compile those, so their quoted includes hit the
shadow headers in the same dir. The parse guard avoids this because its stubs live in `build/`.

Per-file body surface is moderate (e.g. FileBuffer.cpp needs TStream ReadBuffer/WriteBuffer/
Seek + soFromBeginning/soCurrent, RaiseLastOSError, EReadError/EWriteError, THandleStream
ctor) — implement in rtlcompat on demand, leaf-first.

## Phase 1.5 progress — compiled rtlcompat + first .cpp bodies
- ✅ rtlcompat is now a **compiled static lib** (was header-only): Streams.cpp (full TStream
  family, POSIX-backed), SysUtils.cpp (RaiseLastOSError, FileRead/FileWrite),
  SysStrFuncs.cpp (IntToStr/StrToInt/Trim/UpperCase/SameText/...).
- ✅ UnicodeString fleshed out: Trim/Upper/LowerCase, Delete/Insert, LastDelimiter,
  IsDelimiter, Compare/CompareIC, SetLength, numeric+ANSI ctors. AnsiString Pos/Delete.
- ✅ .cpp body build pipeline (shadow .cpp in geninclude). `Global.cpp`, `FileBuffer.cpp`, `NamedObjs.cpp` compile into libwinscpcore.a.
- Added include for source/resource (TextsCore.h); StrUtils.hpp stubs.

- ✅ Delphi containers implemented (TList/TObjectList/TStrings/TStringList + True/False).
  NamedObjs.cpp compiles → 3 engine bodies in libwinscpcore.a (Global, FileBuffer, NamedObjs).

- ✅ Delphi RTTI shim: `__classid`/`InheritsFrom`/`ClassName` via typeid + dynamic_cast
  (winscp::classid<C>), no engine edits. String cross-conversions (UnicodeString<->Ansi/
  Raw/UTF8, real UTF-8 codec). HKEY_* consts, Abort, StrUtils (IsDelimiter/StartsStr/EndsStr/
  ReplaceStr/PosEx...). Windows-header stubs (shlobj/shlwapi/psapi/tlhelp32/windows/winsock).

### Immediate next — Common.cpp (the hub, ~370 compile errors, mostly repeats)
Needs, in order of leverage:
1. ✅ **Format / FmtLoadStr** implemented (TVarRec varargs, %s/d/u/x/f, width/prec/flags,
   positional) + ctest. Common.cpp 370->326 errors.
2. **LoadStr / resource strings** — map int ident -> string. Source tables in source/resource;
   start with a stub table, wire real strings later.
3. **SEH** (`__try/__except`) — Windows structured exception handling, unsupported on clang.
   Neutralize via macros (`#define __try if(true)` / `__except(x) ... `) or #ifdef.
4. Win shell/process funcs (GetShellFolderPath, process enum) -> platform-adapter stubs.
5. Date/time helpers (EncodeDate, Now, FormatDateTime) -> std::chrono.
Then leaf data models (RemoteFiles/FileMasks/CopyParam/Option) fall quickly. Survey:
`for f in /tmp/gi/*.cpp; do clang++ -fsyntax-only ...` (see build note above for the flags).

## Next up (Phase 1 → 2/3): compile .cpp bodies
1. Compile engine **.cpp bodies** leaf-first (FileMasks/CopyParam/RemoteFiles), implementing
   RTL method bodies on demand: UnicodeString Format/Trim/IntToStr/case ops, TStringList,
   TStream IO, TDateTime math.
2. Phase 2 platform adapters as config/threading/socket bodies demand them (registry→file
   storage, Winsock→BSD sockets, HANDLE→std::thread, FILETIME→chrono, FindFirst→std::fs).
3. Phase 3: PuTTY unix backend → unblocks PuttyIntf + SecureShell/Sftp/Scp runtime.

## Legend
✅ done · 🟡 in progress · ⬜ todo · 🔴 blocked

## Phase 1.5 update (.cpp bodies): 14/34 compile + link
Compiling into libwinscpcore.a: Global, FileBuffer, NamedObjs, Common, FileSystems, Option,
Usage, FileMasks, Bookmarks, FileInfo, CopyParam, FileOperationProgress, RemoteFiles,
Exceptions. genprops now handles every __property form (field/method/indexed/index=N/const)
+ try/finally->RAII. rtlcompat ~full SysUtils/Classes/strings/dates/Format/containers.

Remaining 20 split by workstream (NOT missing-RTL-symbol grind anymore):
- Threading: Queue (+) need TThread/CreateThread/event adapter (Phase 2 threading).
- Closures: Script needs __closure method-pointer fidelity.
- PuTTY backend (Phase 3): Configuration, CoreMain, Cryptography, HierarchicalStorage,
  SessionData, SessionInfo, SecureShell, SftpFileSystem, ScpFileSystem, FtpFileSystem,
  PuttyIntf, Terminal (include PuttyIntf.h / putty.h).
- neon/libs3 (Phase 4): NeonIntf, Http, WebDAVFileSystem, S3FileSystem.
- Edge: KeyGen (#included into another TU), Security (Windows CryptoAPI cert chain -> OpenSSL).

## Threading adapter done; __closure is the next deep blocker
- ✅ Phase 2 threading: winscp/WinThreads.h + src/Threading.cpp — Win32 thread/event API
  (StartThread/CreateEvent/SetEvent/WaitForSingleObject/ResumeThread/CloseHandle/...) over
  std::thread + condition_variable, via an id-keyed handle table. Verified by a standalone
  test (spawn/join/exit-code/event signal+wait). Queue's threading symbols now resolve.

- 
## __closure SOLVED (lightweight — no libclang needed)
The feared third nut has a regex+template solution in genprops:
- event typedefs `RET __fastcall (__closure *T)(ARGS)` -> `typedef std::function<RET(ARGS)> T`.
- handler binds `X->OnXxx = Method;` -> `X->OnXxx = winscp::MakeClosure(this,
  &remove_reference<decltype(*this)>::type::Method)` (no class name needed; decltype trick).
- event-to-event copies, F-prefixed event fields, nulls, `OnceDone...` (On+lowercase) are
  left alone; `On[A-Z]` distinguishes real events. Call-arg closures handled for known funcs
  (RunAction). MakeClosure binds receiver via a lambda; std::function is callable/nullable
  like the Delphi closure. Queue.cpp now compiles -> 15/34 in libwinscpcore.a.

## Phase 6 start: visual Qt Commander (local panel = real ported engine)
winscp-qt is now a dual-pane Commander. The local panel lists real directories via the
ported engine (FindFirst/TSearchRec/path helpers) through native/ui-qt/enginebridge — the
clean std-only boundary that isolates the engine's -fshort-wchar/UnicodeString ABI from Qt's
QString. enginebridge.cpp is the only UI TU built with engine flags; main.cpp is plain Qt.
This is the exact pattern the remote (SSH/SFTP) panel will use once the backend lands.
Verified: app launches; bridge enumerates real files (dirs-first, "..", sizes).

## Phase 3 START: PuTTY core compiles natively (149/150 C files)
- Unix native/putty/include/platform.h supplies the PuTTY platform contract (types, timing,
  THREADLOCAL, CRITICAL_SECTION->pthread, WPARAM/LPARAM, tree234 fwd, HELPCTX, clipboard
  consts) INSTEAD of source/putty/windows/platform.h — no source edit.
- libputtycore.a: 149 object files (all of crypto/ssh/utils/proxy/stubs) build on clang/arm64
  with -DWINSCP -DMPEXT -DNO_GSSAPI -include platform.h. Excluded: windows/* (Win backend),
  x86 hardware crypto (*-ni on arm), conf_data.c (one MSVC (int)"" const-init — revisit).
- Backslash include `ssh\gss.h` handled with a literal-backslash stub (macOS allows it);
  GSSAPI/Kerberos disabled for now.

### Phase 3 remaining (the runtime backend — makes it LINK + connect)
native/putty/src (not yet written): BSD-socket network.c (sk_new/connect/send/recv/close +
WinSCP MPEXT sk_new extras), do_select/select_result + socket iteration over select()/poll,
noise.c (/dev/urandom + rusage entropy), getticktime (mach_absolute_time), storage (random
seed file; host keys via WinSCP), callback_set pthread sync. Then compile PuttyIntf.cpp/
SecureShell.cpp (C++ engine side) and wire SecureShell's event loop to select() — at which
point the remote panel can do a real SSH/SFTP connect.

## Phase 3 backend: uxsupport/uxstubs/uxstore done (119 -> 31 undefined)
native/putty/src (libputtyplatform): uxsupport.c (getticktime/noise/entropy, get_username,
platform_default_*, CriticalSection->pthread, Filename/FontSpec), uxstubs.c (stricmp,
UTF-8 charset mb/wc, no-agent, platform_new_connection->NULL), uxstore.c (settings stubs —
WinSCP uses Conf; random-seed file real; host-key STUBBED -> Seat asks WinSCP). defs.h
guarded so HAVE_AES_NI is x86-only (arm uses software AES; UPSTREAM-PATCHES).

Remaining undefined when force-linking puttycore+puttyplatform: 31.
- 16 = NETWORK (sk_init/sk_namelookup/sk_new/sk_addr_*/...) -> the last platform file
  native/putty/src/uxnet.c (BSD sockets + Socket/Plug vtable + async connect + do_select).
- 15 = engine-side (get_callback_set/get_seat_callback_set/get_log_*, modalfatalbox,
  ldisc_echoedit_update, old_keyfile_warning, pinger_*, schedule_timer, expire_timer_context,
  sshver, putty_section, in_memory_key_data, argon2_internal_vs) — provided by WinSCP
  PuttyIntf.cpp/SecureShell.cpp/timing when the engine side compiles+links.

### Next: uxnet.c (the network backend) -> then compile PuttyIntf.cpp/SecureShell.cpp ->
wire SecureShell event loop to select() -> real SSH/SFTP connect from the remote panel.

## Phase 3 platform backend COMPLETE — uxnet.c (network) done
native/putty/src/uxnet.c: BSD-socket backend replacing windows/network.c — SockAddr via
getaddrinfo, NetSocket Socket/Plug vtable, non-blocking async connect (multi-candidate),
bufchain output buffering, set_frozen, select_result(fd,events) dispatch, do_select/
first_socket/next_socket/socket_writable, and winscp_net_select(ms) (one select() pass the
engine loop will call). Force-linking puttycore+puttyplatform now leaves only 16 undefined,
ALL engine-side (provided by WinSCP when PuttyIntf.cpp/SecureShell.cpp compile): get_callback_
set/get_seat_callback_set/get_log_callback_set/get_log_seat, modalfatalbox, ldisc_echoedit_
update, old_keyfile_warning, pinger_*/schedule_timer/expire_timer_context (WinSCP timing),
sshver/putty_section/in_memory_key_data/argon2_internal_vs.

### Phase 3 step 2 (next): compile the engine SSH side
PuttyIntf.cpp + SecureShell.cpp (+ Cryptography/HierarchicalStorage/Configuration/SessionData
which include PuttyIntf.h). They include putty headers via the engine flags + need genprops
(__property/__closure already handled) + putty include path. They supply the last 16 symbols
and call backend_init/backend_send/select_result. Then wire SecureShell's event loop to
winscp_net_select() -> real SSH/SFTP connect from the remote panel.

## Phase 3 step 2 START: PuttyIntf.cpp (engine<->putty bridge) compiles
The hardest C++ bridge file compiles (0 errors) under engine flags (-fshort-wchar -fms-
extensions) + putty include path. Key reconciliations:
- native/putty/include/windows/platform.h redirects PuTTY's <windows\platform.h> to the unix
  platform.h (clang normalises the backslash; -I native/putty/include precedes source/putty).
- platform.h gained REG_*/PUTTY_REG_*/_T/TEXT, CriticalSection decls, do_select(bool).
- ssh\gss.h backslash stub + uxstubs GSS no-op (ssh_gss_setup->empty liblist) +
  filename_from_utf8.
- Guarded source edits (see UPSTREAM-PATCHES.md): defs.h HAVE_AES_NI x86-only, SecureShell.h
  SOCKET, PuttyIntf.cpp HasGSSAPI under NO_GSSAPI.
- wchar_t note: putty libs currently build WITHOUT -fshort-wchar (4-byte) while the engine
  uses 2-byte; SFTP/SSH is char-based so the boundary is fine, but for full ABI safety the
  putty libs should also be built with -fshort-wchar before runtime use.

### Next: SecureShell.cpp (event loop -> winscp_net_select) + the PuttyIntf.h-including engine
.cpp (Configuration/SessionData/Cryptography/HierarchicalStorage), then link + real connect.

## Phase 3 step 2 progress: 6 SSH-side engine TUs compile+build (winscpcore_ssh group)
The build was RED at HEAD (SecureShell.h SOCKET typedef left the header-parse guard broken);
fixed (non-Windows `typedef int SOCKET` matching putty). New CMake `winscpcore_ssh` OBJECT lib
compiles PuttyIntf.h-including TUs with the putty include set + WINSCP/NO_GSSAPI, folded into
libwinscpcore. **Now compiling: PuttyIntf, Cryptography, Configuration, HierarchicalStorage,
SecureShell.** ctest green.

Landmark pieces this round (all no-source-edit except the SOCKET guard):
- **Storage backend** `native/rtlcompat/src/IniFiles.cpp`: real file-backed TCustomIniFile/
  TMemIniFile (case-insensitive, UTF-8, UpdateFile persist, GetStrings/SetStrings). TRegistry =
  honest absent-registry stub (Configuration picks INI on non-Windows). + TStrings SaveToStream/
  LoadFromStream/Equals/BeginUpdate/EndUpdate; escape_registry_key.c (portable putty util) into
  puttyplatform.
- **Winsock async-select emulation** `native/rtlcompat/{include/winapi/winsock2.h,src/WinSock.cpp}`:
  real BSD-backed WSAEventSelect/WSAEnumNetworkEvents over select() (one-shot FD_CONNECT/FD_CLOSE),
  FD_*/WSANETWORKEVENTS/SOCKADDR_IN/hostent/WSAIoctl/closesocket. Made SecureShell 44->11 errors.
- **handle-wait stub** `native/putty/{include/platform.h,src/uxhandlewait.c}`: empty wait list on
  unix (sockets via select) → SecureShell's EventSelectLoop waits only on its socket event.
- **genprops closure extensions**: `f(obj.Method)` call-arg + `X.OnXxx = &obj.Method` bind
  (TimeoutPrompt, CopyAlias.OnSubmit) — generalizes the __closure codegen beyond bare this-methods.
- RTL adds: HIWORD/LOWORD/MAKEWORD/DWORD_PTR, ParamStr, TPath::IsDriveRooted, StrToFloat/
  ForceDirectories/FileSetAttr/ExpandUNCFileName, free LastDelimiter, UnicodeString(char16_t,
  count=1) implicit single-char ctor + (const char*,int), KEY_WRITE/REG_*/ERROR_* consts.

⚠ RUNTIME UNVALIDATED: SecureShell's EventSelectLoop waits on FSocketEvent via WaitForMultiple-
Objects, but our WSAEventSelect emulation can't auto-signal that event on socket activity (Windows
ties them at the kernel). Compiles+links, but the loop won't wake on data until FSocketEvent is
wired to winscp_net_select(). This is THE first runtime task once a test SSH server exists.

### Remaining SSH .cpp (error counts w/ putty flags): ScpFileSystem 5 (sprintf 2-byte-wchar
formatter + TSafeHandleStream(THandle) + multi-arg closure ProcessDirectory), SftpFileSystem 39,
Terminal 49, SessionData 45 (Xml.XMLIntf surface: IXMLNode/IXMLDocument ChildNodes/Count/FindNode/
Get/Text/NodeName/GetAttribute — session import/export), SessionInfo 71, CoreMain 1 (FileZillaIntf.h
— FTP, deferred). Next best path to a connect: SftpFileSystem + Terminal + SessionData.

## Remote directory navigation WORKS — nav-crash fixed (rtlcompat property binding)
Double-clicking a remote dir (GUI) / `Terminal->ChangeDirectory()` (harness) segfaulted with a
stack overflow inside `TRemoteDirectoryChangesCache::GetValue` (RemoteFiles.cpp:1928). Root cause:
that engine class (`: private TStringList`) redeclares non-virtual `GetValue`/`SetValue` AND uses
the inherited `Values[]` property internally. In Delphi a property binds *statically* to the
accessor of its declaring class (TStrings), so `Values[]` -> TStrings.GetValue (no recursion). With
clang `__declspec(property)` the bare accessor name `GetValue` instead resolves in the *derived*
scope -> `TRemoteDirectoryChangesCache::GetValue` -> infinite recursion -> guard-page crash (lldb
mis-shows `this=NULL`; it's actually a stack overflow at the function prologue).
Fix (rtlcompat only, no source/ edit): bind `Names[]`/`Values[]` to non-shadowable forwarder
accessors `DoGetName`/`DoGetValue`/`DoSetValue` in TStrings (Classes.hpp). Replicates Delphi's
declaring-class binding; derived shadows can no longer capture the property. Verified: harness
`ChangeDirectory("/config/testdir")` now lists 3 entries; ctest green. NEXT: remote upload/download.

## Remote upload/download WORKS (F5) — engine transfer path + two wchar/ABI fixes
TTerminal CopyToRemote/CopyToLocal now run end-to-end over the live SFTP session. Validated via
the harness (upload /tmp file -> server, download server file -> /tmp, byte-correct) and wired into
the Qt GUI: doCopy branches local->local (copyFile), local->remote (uploadToRemote), remote->local
(downloadFromRemote); remote->remote is rejected for now. enginebridge gained uploadToRemote/
downloadFromRemote (download attaches the TRemoteFile* from the live listing as each entry's Object,
which TTerminal::ProcessFiles requires — a bare string list yields a NULL File and crashes).

Two root-cause fixes (rtlcompat only, no source/ edits):
1. **wchar single-char ctor**: `UnicodeString(L'/')` integral-PROMOTED the wchar_t arg to int and hit
   the numeric ctor -> "47" instead of "/". So UnixExtractFileName's `LastDelimiter(L'/')` returned 0
   and the download's local name became the full remote path ("/tmp//config/hello.txt"). Added an
   exact-match `UnicodeString(wchar_t, count=1)` ctor (UnicodeString.h).
2. **2-byte wcs* shims (WcsCompat.{h,cpp})**: the engine calls libc wcspbrk/wcschr/wcslen/wcscmp/...
   which were built for 4-byte wchar_t; on our -fshort-wchar 2-byte strings they misread memory.
   ValidLocalFileName's wcspbrk "matched" garbage and corrupted every download name ("hello.txt" ->
   "hello.txt01"). Force-included WcsCompat.h (-include via winscpcore_flags) redirects the wcs* names
   the engine uses to 2-byte-correct implementations in rtlcompat. **Audit class: any libc wide-string
   function on engine strings is unsafe under -fshort-wchar — route new ones through WcsCompat.**
ctest green. NEXT: remaining file ops (mkdir/delete/rename/properties) via TTerminal.

## Remote file ops WORK — mkdir / rename / delete (engine + Qt GUI)
TTerminal CreateDirectory / RenameFile / DeleteFile run over the live SFTP session. Harness-validated
(create /config/optest_dir -> rename -> delete, server ends clean). enginebridge gains
remoteMakeDir/remoteRename/remoteDelete (rename/delete look the entry up in the live listing via a
shared FindInListing helper; CreateDirectory gets a default TRemoteProperties, which it asserts
non-null). Local equivalents localMakeDir/localDelete/localRename (std::filesystem) added too, so the
GUI actions work on either panel. Qt GUI: toolbar + shortcuts F7 (new folder), F2 (rename, single
selection), Del (delete, with confirm); each dispatches remote-vs-local on the active panel.
ctest green; winscp-qt builds + launches. NEXT: ChangeFileProperties (rights/timestamp) + a
properties dialog; then -fshort-wchar on the putty libs (ABI safety) / SCP runtime.

## Remote file properties (chmod) WORK — TTerminal ChangeFileProperties
Changing unix permissions over the live SFTP session works (harness-validated: upload a
winscp-owned file, ChangeFileProperties octal 600, server reflects 600). enginebridge gains
remoteFileOctal (current octal from the live listing's TRemoteFile->Rights->Octal, for prefill)
and remoteChmod (builds TRemoteProperties{Valid<<vpRights, Rights.Octal=...}). Qt GUI: F9
Properties on the active remote panel -> octal input dialog prefilled with current perms.
Debugging note: an early test "failed" only because the seed files were created via `docker exec`
(root-owned) and the winscp SFTP user can't chmod root's files — the engine correctly sent
SETSTAT(flags=0x4, perms=0600) and the server correctly returned permission-denied. Test against
files the login user owns (e.g. uploaded ones). The wire path (AddProperties/AddCardinal, 4-byte)
was correct throughout. NEXT: -fshort-wchar on the putty libs (ABI), then SCP runtime.

## Investigated: -fshort-wchar on the putty libs — DEFERRED (clang poisons wcs*, off the SFTP path)
Attempted to build puttycore/puttyplatform/puttycrypto_vs with -fshort-wchar (2-byte wchar_t) to
match the engine. Blocked by design: under -fshort-wchar clang POISONS the libc wcs* identifiers
(`#pragma`-style) as soon as <wchar.h> is included in C, precisely to prevent the 4-byte/2-byte ABI
mix. PuTTY's wide-string utilities (utils/burnwcs.c, dupwcs.c, dup_{mb_to_wc,wc_to_mb}.c, the
utf8<->wide converters, stripctrl.c, settings.c) `#include <wchar.h>` and call wcslen/wcscpy, so they
fail to compile under -fshort-wchar; a macro-redirect doesn't survive because the later <wchar.h>
poison pragma clobbers our macro. Compiling them 4-byte while the rest is 2-byte would make putty
internally inconsistent. The only clean route is editing ~9 upstream putty files to use 2-byte-safe
replacements — high churn on vendored code for ZERO functional payoff: those utils are terminal/
charset/display helpers that are NOT on the SFTP path, which is char/UTF-8 based. Every SFTP feature
(connect, auth, host-key, listing, nav, upload/download, mkdir/rename/delete, chmod) works correctly
with the current 4-byte putty, i.e. no wide string is corrupted crossing PuttyIntf in practice.
Decision: keep putty at 4-byte wchar_t. Revisit only if a concrete UTF-16-crossing putty path
(e.g. GSSAPI principal names, certain key-file paths) is ever exercised. The wcs* class-bug on the
ENGINE side is already handled by WcsCompat.h (-include via winscpcore_flags). Made WcsCompat.h
include <stddef.h> instead of <wchar.h> in C mode (future-proof; avoids the poison if ever used in C).

## SCP protocol RUNTIME WORKS — connect + list (and fixed a latent TStrings::Assign no-op)
The SCP filesystem now connects, runs its shell-command startup (clear-aliases/detect-return-var/
pwd) and lists a real directory over an exec/shell channel. Validated via the harness with
FSProtocol=fsSCPonly (added a WINSCP_SCP=1 env toggle to native/harness/main.cpp): connects, lists
/config (10 entries incl. hello.txt). Same Docker server (the winscp user has /bin/bash, so SCP's
shell commands run).
Root-cause fixed (rtlcompat, no source/ edit): **TStrings::Assign was a no-op stub** in the base
TPersistent — TSCPFileSystem::ReadDirectory does `OutputCopy->Assign(FOutput)` then reads
`OutputCopy->Strings[0]`, which on the empty copy went out of bounds and crashed in
basic_string::__is_long. Implemented TStrings::Assign (clear + copy strings & objects via the
virtual interface). This was a LATENT bug affecting ~13 Assign call sites across the engine, not
just SCP. NEXT: wire SCP into enginebridge/GUI as a protocol choice (engine side proven); then
Phase 4 (FTP/S3/WebDAV) and Phase 7 (Qt dialogs).

## GUI: protocol choice (SFTP / SCP) in the Connect dialog
The Connect dialog gained a Protocol dropdown (SFTP default, SCP). enginebridge::connectSftp now
takes an engine::Protocol and sets FSProtocol = fsSFTPonly / fsSCPonly accordingly. Both engine
paths are runtime-proven (harness); the GUI now lets the user pick. winscp-qt builds + launches.

## SCP upload + download WORK — two more porting-class fixes (field-property lvalue, swscanf)
SCP file transfer now round-trips correctly (harness WINSCP_SCP=1 WINSCP_XFER=1: upload /tmp file ->
server with mode 0644, download back byte-identical). SFTP transfers unaffected (regression-checked).
Two root causes, both rtlcompat/genprops (no source/ edit):
1. **genprops field-backed property lvalue.** A `__property T P = { read=FFld, write=FFld }` was
   codegen'd with a by-VALUE getter (`__pg_P() const { return (T)FFld; }`). So `obj->P.member = x`
   mutated a throwaway copy — e.g. TCopyParamType::Default's `Rights.Number = rfDefault` was silently
   lost, and SCP sent file mode **0000** (upload created unreadable files; download then failed
   "Permission denied"). In Borland, `read=Field` is a direct lvalue. Fix: for pure field-backed
   props (read==write==same field, non-indexed) genprops now emits a non-const reference getter
   (`T & __pg_P() { return FFld; }`) plus a const by-value getter, so `obj->P.member = x` mutates the
   field. This is a CLASS fix — any `fieldProperty.member = x` across the engine was silently a no-op
   before. Full engine recompiled clean; ctest green; SFTP regression clean.
2. **swscanf under -fshort-wchar.** SCP's T (timestamp) control-record parse used libc `swscanf`,
   which reads 4-byte wchar_t and failed on our 2-byte strings -> "SCP protocol error: Illegal time
   format". Added a numeric-only `winscp_swscanf` to WcsCompat (ASCII wide->narrow, vsscanf); it's
   the only swscanf in the engine. (swprintf: none.)
Harness gained an optional transfer self-test (WINSCP_XFER=1) and now prints query MoreMessages.
NEXT: Phase 4 (FTP/S3/WebDAV) or Phase 7 (Qt dialogs).

## Phase 4 (WebDAV/S3) SCOPED — compile is close; link needs neon/libs3 built natively
Surveyed the deferred protocol TUs against the real geninclude shadow set (genprops each into
/tmp/gi4, compile with -I native/build/geninclude/core + neon/expat/libs3/openssl includes,
-DWINSCP -DNO_GSSAPI). Real COMPILE error counts (NOT link): NeonIntf 1, Http 1, S3FileSystem 2,
WebDAVFileSystem 13 — all small RTL gaps, same flavor as the SFTP grind. Inventory:
- **neon header**: `libs/neon/src/ne_defs.h:44` uses `off64_t` (Linux-ism) — macOS has only off_t.
  Add `#ifdef __APPLE__ typedef off_t off64_t;` via a guarded fix or a -Doff64_t=off_t. (UPSTREAM
  candidate; affects every neon-including TU.)
- **rtlcompat adds**: `UTF8String::vprintf` (NeonIntf:415); Win CRT `_close`, `O_BINARY`,
  `FILE_BEGIN` (WebDAV file I/O); a `FormatDateTime` overload (WebDAV:1483).
- **codegen/closure**: WebDAV:1253 `winscp::MakeClosure` not resolved in one context (genprops
  call-arg closure case — like the ProcessFiles/RunAction ones); WebDAV:310 & Http:82 "reference to
  non-static member function must be called" (a `&obj.Method` / event-bind genprops needs to handle).
- **string-literal width**: WebDAV:1113 `char32_t[2]` and :1882 `wchar_t[2]` vs UTF8String — a U""/
  L"" literal concatenated with the wrong string type (fix the operator+ or the literal).
- **S3 only**: `System.JSON.hpp` not found (S3 uses Delphi System.JSON) — needs a small JSON
  shim/DOM like XmlDoc.cpp, or compile S3 last.

THE BIG CHUNK is LINK, not compile: neon (autotools, needs OpenSSL+expat+zlib) and libs3
(GNUmakefile, needs libcurl+libxml2) must build as native static libs first, then the 4 TUs join a
new CMake group (mirror winscpcore_ssh) and Terminal.cpp's `Open()` WebDAV/S3 branches (currently
`#ifdef _WIN32`-guarded to throw "not supported") get un-guarded. Suggested order: (1) build expat
(already proven) + neon static; (2) fix the ~15 WebDAV/Http/NeonIntf compile gaps above; (3) link +
runtime-debug WebDAV against a test server (e.g. a dockerized `bytemark/webdav` or rclone serve);
(4) then S3 (build libs3 + JSON shim) against MinIO. FTP (FileZilla) remains the hardest, last.

### Phase 4 neon build — SCOUTED (configure works; 15/26 .c compile; 11 need fork-porting)
Out-of-tree autotools configure works and detects everything we need:
```sh
mkdir /tmp/neon-build && cd /tmp/neon-build
sh <repo>/libs/neon/configure --with-ssl=openssl --without-zlib --disable-shared \
   --enable-static --with-expat CFLAGS="-I$(brew --prefix openssl)/include -I<repo>/libs/expat/lib" \
   LDFLAGS="-L$(brew --prefix openssl)/lib"
# config.status dies on a missing test/Makefile.in (test dir not vendored) AFTER making
# src/Makefile but BEFORE config.h — generate config.h directly:
sh ./config.status config.h   # -> HAVE_EXPAT, NE_HAVE_SSL, HAVE_OPENSSL_SSL_H, NEON 0.34.2
```
Compiling the 26 src/*.c with that config.h: **15 compile clean, 11 fail** — all because this is
the WinSCP-PATCHED neon (Windows assumptions). The 11 + cause:
- printf length macros expand to nothing → `%" NE_FMT_TIME_T`, etc (ne_auth/basic/request/session/
  utils). **ROOT CAUSE FOUND**: the neon .c do `#include "config.h"`, which quote-include resolves
  to the SIBLING `libs/neon/src/config.h` (NOT our generated /tmp/neon-build/config.h — a sibling
  always wins over -I). That sibling is a WinSCP hand-written config that gates everything under
  `#if defined(_WIN32)` (`NE_FMT_TIME_T`, `#include <io.h>`, ...), so on macOS the macros are empty
  and Windows headers leak. THE FIX for the whole neon build: add a `#ifndef _WIN32` branch to
  `libs/neon/src/config.h` (guarded source edit -> UPSTREAM-PATCHES) that pulls the autotools-
  generated values (NE_FMT_*, HAVE_EXPAT, NE_HAVE_SSL, sized-int types, errno/headers), OR have the
  CMake compile neon-source COPIES with our config.h as their sibling (genprops-style shadow). This
  single fix unblocks most of the 11 (and the `errno`, `ne_md5` 32-bit-type, `ne_xml` parser, and
  `ne_openssl`/<windows.h> ones are all the same _WIN32-gated-config symptom). ne_207's
  NE_207_LIBERAL_ESCAPING is a separate WinSCP-added flag.
- `ne_openssl.c` `#include <windows.h>` (WinSCP added Windows crypto-store code) — needs an
  `#ifndef _WIN32` guard / unix branch.
- `ne_xml.c` "need an XML parser" — HAVE_EXPAT set in config.h but ne_xml selects via a different
  macro (NE_HAVE_EXPAT / EXPAT vs LIBXML2). Set the macro it actually checks.
- `ne_md5.c` "Cannot determine unsigned 32-bit data type" — define the size macro it wants.
- `errno` undeclared in ne_locks/ne_socket — add `#include <errno.h>` (config gap).
- `NE_207_LIBERAL_ESCAPING` undeclared (ne_207) — a WinSCP-added flag; provide it.
Plan: capture a working `config.h` into `native/neon/` + a small `ne_defs_compat.h`/extra-defines
header, guard the 2-3 WinSCP Windows-isms (#ifndef _WIN32, listed in UPSTREAM-PATCHES), then a
`native/neon/CMakeLists.txt` (mirror expat) compiles libneon.a. Then the 4 engine TUs (their ~15
compile gaps are inventoried above) + link + un-guard Terminal.cpp. This is multi-session.

### Phase 4 neon — libneon.a NOW BUILDS (all 26 .c compile on clang/arm64)
Resolved the _WIN32-gated-config root cause: `native/neon/neon_config_unix.h` (captured autotools
config) is pulled by a guarded `#else` in `libs/neon/src/config.h`; built with `-DWINSCP
-DHAVE_CONFIG_H`; the 3 WinSCP-Windows branches (`ne_openssl` <windows.h>, `ne_socket`
ioctlsocket/FIONBIO ×3) are now `_WIN32`-guarded (UPSTREAM-PATCHES.md). `native/neon/CMakeLists.txt`
(in the build via add_subdirectory) produces `build/neon/libneon.a` (591 KB); full build + ctest
green. NEXT Phase 4 steps: (1) expat as a CMake target (neon's XML dep, needed at link);
(2) fix the ~15 WebDAV/Http/NeonIntf compile gaps (inventory above) + add a winscpcore_neon CMake
group; (3) link (libneon + expat + OpenSSL) and un-guard Terminal.cpp Open() WebDAV branch;
(4) runtime-debug against a WebDAV test server. Then S3 (libs3 + System.JSON shim) and FTP last.

### Phase 4 progress — NeonIntf + Http compile AND link into the engine
2 of the 4 WebDAV/S3 TUs are now in the build (winscpcore_neon OBJECT group, folded into
libwinscpcore): **NeonIntf.cpp, Http.cpp**. Both compile and the harness/qt exes link them with
libneon + libexpat. Fixes this round:
- rtlcompat: `AnsiStringBase::vprintf(const char*, va_list)` (NeonIntf's neon debug forwarder).
- genprops: slot rules for `InitNeonTls`/`SetNeonTlsInit` (TNeonTlsInit closure in arg slot 1).
- link: neon was pulling GSSAPI -> set `/* #undef HAVE_GSSAPI */` in native/neon/neon_config_unix.h
  (matches the engine's NO_GSSAPI). Added `neon expat` to the harness + qt link lists (on-demand).
  NeonIntf.cpp now provides CertificateSummary/CertificateVerificationMessage/NeonWindowsValidate-
  CertificateWithMessage, so those interface_stub.cpp stubs were removed (were duplicates); added a
  `WindowsValidateCertificate` stub (Security.cpp not compiled). Full build + ctest green; SFTP
  regression clean.
Remaining for the WebDAV/S3 group (re-enable in CORE_NEON_NAMES): **WebDAVFileSystem.cpp** ~6 gaps —
UTF-32 literal `U"\U0001F512"` + UnicodeString (needs a char32_t ctor/operator+), genprops wrongly
wrapping the `CalculateFilesChecksum` DEFINITION (slot rule matched a method def, not a call — needs
a def-guard), neon `off64_t` in ne_defs.h (NE_LFS path; define off64_t or force the off_t branch),
`_close`/`O_BINARY`/`FILE_BEGIN` (rtlcompat winapi stubs), a `FormatDateTime(fmt, dt, FormatSettings)`
overload, and a const-qualifier assign (Uri.path). **S3FileSystem.cpp** also needs a System.JSON shim.
Then link (libs3 for S3) + un-guard Terminal.cpp Open() + runtime-debug vs a WebDAV server.

### Phase 4 — WebDAVFileSystem.cpp compiles + links (3/4 WebDAV/S3 TUs in the build)
WebDAVFileSystem.cpp now joins NeonIntf+Http in winscpcore_neon (compiles AND links into harness/qt
with libneon+libexpat). Fixes this round:
- rtlcompat: `_open_osfhandle`/`_close`/`SetFilePointer` + `O_BINARY`/`FILE_BEGIN`/`FILE_CURRENT`/
  `FILE_END` (WebDAV upload/download fd path, over our fd-packed-HANDLE); `AnsiStringBase::c_str()
  const` now returns `char*` (Embarcadero fidelity — `ne_uri.path = Path.c_str()`); free
  `operator+(const wchar_t*/char*, AnsiStringBase)`; `UnicodeString(const char32_t*)` ctor (UTF-32
  literal `U"\U0001F512"` -> UTF-16 surrogates); a 3-arg `FormatDateTime(fmt, dt, TFormatSettings)`
  overload (NOTE: still ISO-format, not the Delphi picture — HTTP-date header wrong until a real
  picture formatter; TODO).
- genprops: slot-rule guard skipping `T…Event` type tokens (an unnamed event-type PARAM in a method
  definition, e.g. WebDAV's CalculateFilesChecksum override, was being wrapped as a closure).
- neon: `libs/neon/src/ne_defs.h` off64_t typedef for non-Windows under NE_LFS (UPSTREAM-PATCHES).
Full build + ctest green; SFTP/SCP regression clean. REMAINING: S3FileSystem.cpp (needs a
System.JSON shim + libs3 built) — then un-guard Terminal.cpp Open() WebDAV branch + runtime-debug
against a WebDAV server (FormatDateTime picture + the upload fd path are the likely first runtime
issues).

## WebDAV WORKS END-TO-END — third protocol live (neon, native)
The ported engine connects to a real WebDAV server over neon (native libneon+libexpat), authenticates
(HTTP Basic), and lists a directory. Validated via the harness: `WINSCP_DAV=1
./native/build/harness/winscp-harness 127.0.0.1 8086 winscp winscp123` -> CONNECTED, lists `/`
(hello-dav.txt). Two final wiring fixes: harness/bridge must call `NeonInitialize()` (ne_sock_init;
normally done by CoreInitialize) — added after PuttyInitialize; and Terminal.cpp's WebDAV Open()
branch un-guarded (UPSTREAM-PATCHES). SFTP+SCP regression clean; full build + ctest green.
Test server: `docker run -d --name winscp-test-dav -p 8086:80 -e AUTH_TYPE=Basic -e USERNAME=winscp
-e PASSWORD=winscp123 bytemark/webdav` (PUT/GET/PROPFIND verified with curl).
NEXT: wire WebDAV into enginebridge/GUI (protocol dropdown already exists — add WebDAV + host/path);
real FormatDateTime picture formatter (HTTP-date header is currently ISO — affects upload timestamps);
WebDAV upload/download + file ops runtime shake-out; HTTPS (ftpsImplicit/TLS) cert path. Then S3
(libs3 + System.JSON) and FTP (FileZilla) last.

### WebDAV upload + download WORK (validated)
WebDAV file transfer round-trips over neon (harness WINSCP_DAV=1 WINSCP_XFER=1: upload /tmp file ->
server, download back byte-identical). The native fd path (_open_osfhandle/_close/SetFilePointer over
fd-packed-HANDLE) works at runtime. Fixed the harness self-test to target Terminal->CurrentDirectory
(protocol-agnostic) instead of a hardcoded /config (WebDAV root is /). SFTP+SCP xfer regression clean.

### WebDAV file ops WORK — SFTP/SCP/WebDAV now at feature parity
WebDAV mkdir/rename/delete (MKCOL/MOVE/DELETE) validated via harness WINSCP_OPS=1. All three
protocols now pass the same self-tests: connect, list, upload, download, mkdir, rename, delete.
(Harness WINSCP_OPS uses Terminal->CurrentDirectory too, so it's protocol-agnostic.) ctest green.

### Phase 4 — S3FileSystem.cpp COMPILES (System.JSON shim + RTL/XML adds); link pending libs3
S3FileSystem.cpp now compiles clean in the winscpcore_neon group (verified by building the object;
excluded from the engine LINK until libs3 is built, since it pulls S3_* symbols). Added:
- **System.JSON shim**: native/rtlcompat/include/System.JSON.hpp + src/JsonDoc.cpp — a compact
  recursive-descent JSON parser + the tiny Delphi DOM S3 uses (TJSONObject::ParseJSONValue,
  Values[name], Value(), GetEnumerator/MoveNext/Current, TJSONPair JsonString/JsonValue). Only the
  AWS instance-metadata credential path; arrays/numbers kept as text.
- rtlcompat: AnsiStringBase::data() + static AnsiString::Format (byte Format via the wide Format);
  SysExtra FileAge (stat mtime->TDateTime) + ISO8601ToDate (sscanf YYYY-MM-DDThh:mm:ss).
- XML DOM (XMLIntf.hpp/XmlDoc.cpp): IXMLNodeList::FindNode(Name, Namespace) 2-arg; IXMLDocument
  LoadFromXML(str) + ParseOptions (TParseOptions/poPreserveWhiteSpace, stored/ignored);
  XmlDocImpl::LoadString (parse from buffer, refactored out of Load).
REMAINING for S3 runtime: build libs3 natively (17 src/*.c; needs libcurl + libxml2 — brew has both;
its own config like neon), add it to the neon link, re-enable S3FileSystem.cpp in CORE_NEON_NAMES,
un-guard Terminal.cpp Open() S3 branch, then runtime-debug vs MinIO (docker). FTP (FileZilla) last.

### Phase 4 libs3 — SCOUTED (compiles as C++ with neon+expat; 10/13, 3 need small edits)
Key finding: the WinSCP libs3 fork uses **neon (HTTP) + expat (XML)**, NOT curl/libxml2 (simplexml.c
includes <expat.h>; request.h uses ne_session/ne_request/NeonCode), and is compiled as **C++**
(request.c uses `new[]`; libs3.h uses bare struct-tag-as-type `ne_session_s *`). So build with
`clang++ -x c++ -std=gnu++17 -DWINSCP -Ilibs/libs3/inc -Ilibs/neon/src -Inative/neon
-Ilibs/expat/lib -I$(brew --prefix openssl)/include`. Exclude `s3.c` (CLI tool), `testsimplexml.c`,
`mingw_*`. Result: 10/13 compile; the 3 remaining need:
- response_headers_handler.c: `strnicmp` -> add `-Dstrnicmp=strncasecmp`.
- request_context.c: `memset` undeclared -> add `-include cstring` (C++ build needs it).
- request.c: (a) `SYSTEMTIME`/`GetSystemTime` (a WINSCP "inspired by PuTTY ltime" block ~line 1567)
  — guard `#ifdef _WIN32` and use `gmtime_r` on unix, OR provide SYSTEMTIME+GetSystemTime; (b)
  `ne_set_request_body_provider(..., neon_read_func, ...)` — `neon_read_func` returns `int` but
  `ne_provide_body` is `ssize_t(*)(...)`; C++ rejects the return-type mismatch. Change neon_read_func
  to return `ssize_t` (correct everywhere) or cast `(ne_provide_body)`. (Guarded source edits ->
  UPSTREAM-PATCHES.)
THEN: native/libs3/CMakeLists.txt (static libs3, links neon+expat+OpenSSL) like native/neon; add it
to the engine link; re-enable S3FileSystem.cpp in CORE_NEON_NAMES; un-guard Terminal.cpp Open() S3
branch; runtime-debug vs MinIO (`docker run -p 9000:9000 minio/minio server /data`). FTP (FileZilla)
remains last + hardest.

## S3 builds + links + CONNECTS — at the AWS SigV4 frontier (libs3 native)
libs3 builds natively (native/libs3/CMakeLists.txt -> liblibs3.a, 404 KB; neon+expat-based, compiled
as C++; 3 guarded request.c edits — UPSTREAM-PATCHES). S3FileSystem.cpp re-enabled in
winscpcore_neon and LINKS into harness/qt (libs3+neon+expat); Terminal.cpp S3 Open() un-guarded;
removed the now-duplicate S3 env stubs from interface_stub. Full build + ctest green; SFTP/SCP/WebDAV
regression clean.
RUNTIME FRONTIER: `WINSCP_S3=1 ./native/build/harness/winscp-harness 127.0.0.1 9100 minioadmin
minioadmin123` (MinIO: `docker run -p 9100:9000 -e MINIO_ROOT_USER=minioadmin -e
MINIO_ROOT_PASSWORD=minioadmin123 minio/minio server /data`, bucket seeded via mc) reaches the
server and attempts a signed request, then fails: **"Access denied — There were headers present in
the request which were not signed"** (AWS Signature V4). Next: debug the SigV4 header signing — a
header is in the HTTP request but absent from SignedHeaders. Suspects: a neon-added default header
(e.g. our ne adds something WinSCP's didn't), the request-date path, or path-style/region wiring.
This is the S3 equivalent of the SFTP "userauth frontier" — characterized; needs a focused runtime
session (use the MinIO server log + a temp trace of the headers libs3 signs vs sends).
The S3 session uses s3usPath + region us-east-1 + ftpsNone (harness WINSCP_S3).

## S3 WORKS — FOURTH protocol live (libs3 native); SigV4 frontier was a one-liner
S3 connects to MinIO, authenticates (AWS SigV4), and lists buckets: `WINSCP_S3=1
./native/build/harness/winscp-harness 127.0.0.1 9100 minioadmin minioadmin123` -> CONNECTED, lists
`/` (testbucket). The "headers present which were not signed" frontier was `AnsiStringBase::data()`
returning a non-null "" for an empty string: S3FileSystem passes `SecurityToken.data()` and libs3
adds x-amz-security-token only when non-NULL — Embarcadero's data() returns NULL for empty, ours
didn't, so an empty signed security-token header was sent and MinIO rejected it. Fixed data() to
return NULL when empty (Embarcadero fidelity). GUI: Protocol dropdown gains S3 (s3usPath + region
us-east-1 + ftpsNone). All four protocols (SFTP/SCP/WebDAV/S3) connect+list; ctest green; full build
+ GUI launch OK. NEXT for S3: bucket/object nav + upload/download/ops runtime; then FTP (FileZilla).
Test server: `docker run -p 9100:9000 -e MINIO_ROOT_USER=minioadmin -e MINIO_ROOT_PASSWORD=minioadmin123 minio/minio server /data`.

## Phase 7 START — WinSCP-faithful GUI skeleton (Login dialog + Commander)
The Qt GUI now mirrors WinSCP's Commander interface so the working protocols can be exercised by
eye/hand: an iconic **Login dialog** on startup (sites tree + "Session" group: File protocol combo
[SFTP/SCP/FTP/WebDAV/Amazon S3], Host name + Port number, User name, Password, Tools/Manage +
Login/Close); the **dual-pane Commander** with per-panel title bars (Local / user@host — PROTOCOL),
address bars (path + Up/Refresh), the **Name | Size | Changed | Rights | Owner | Group** columns (Group added 2026-12-10, as WinSCP's uvGroup; the default window is 1280x760, bounded to the screen, so the six remote columns fit) (Name
stretches, others fixed; Rights/Owner populated for remote via DirEntry.rights/owner from
TRemoteFile RightsStr/Owner.DisplayText), per-panel status ("N directories, M files" / "K selected"),
and the classic bottom **function-key bar** (F2 Rename / F5 Copy / F6 Move / F7 Create Directory /
F8 Delete / F9 Properties / F10 Quit). Plus a Disconnect action, a toggleable Session log dock
(Ctrl+L; shows connect steps/errors), and protocol-aware default ports (SFTP/SCP 2222, WebDAV 8086,
S3 9100 — the local test servers). Engine wiring unchanged (connect/copy/mkdir/rename/delete/chmod
through enginebridge). winscp-qt builds + launches; verified by an offscreen render (WINSCP_SHOT=path).
NEXT GUI: real transfer progress + queue pane, context menus, drive/bookmark bar, faithful Properties
dialog (rights checkboxes), wire the menu bar actions; FTP backend later.

## Phase 7 cont. — Properties dialog, context menus, menu bar, transfer feedback
GUI faithfulness round 2: a WinSCP-style **Properties dialog** (Owner/Group/Others x R/W/X checkbox
grid synced to an octal field) replaces the bare octal prompt; **right-click context menus** on each
panel (Upload/Download, Rename, Delete, Create Directory, Properties); the **menu bar** is wired
(Local/Files/Session/Options/Remote/Help -> the same ops); transfers show a wait cursor + status.
Verified by offscreen renders (Login dialog + Commander both read as WinSCP). All four protocols are
now testable end-to-end through the GUI. NEXT GUI: real per-file transfer progress/queue pane,
drive/bookmark bar, synchronized-browsing, faithful site manager (save sessions).

## Phase 7 GUI — usable WinSCP-faithful file manager (testable end-to-end)
The Qt GUI is now a working WinSCP Commander, all four protocols exercisable by hand:
- Login dialog + **Site Manager** (save/load/delete sessions, QSettings).
- Dual panes, each with a WinSCP nav toolbar (**Back/Forward/Up/Home/Refresh** + path) + history,
  Name/Size/Changed/Rights/Owner columns (Rights/Owner real for remote), per-panel status.
- Function-key bar fully wired: **F2 Rename, F5 Copy, F6 Move, F7 Create Directory, F8 Delete,
  F9 Properties, F10 Quit** (+ shortcuts, + right-click context menu, + menu bar).
- WinSCP-style **Properties** dialog (rwx grid) and **transfer progress** dialog (engine OnProgress).
- Session log dock (Ctrl+L), Disconnect, About.
Verified by offscreen renders incl. a live SFTP connection showing real /config listings with
rights/owner. Dev affordances: WINSCP_SHOT (render) + WINSCP_AUTOCONNECT (connect-then-render).
NEXT GUI toward full fidelity: background transfer **queue pane**, synchronized browsing, F3 View /
F4 Edit, toolbar icons, the remaining WinSCP dialogs (preferences, copy-options, etc).

## FormatDateTime now interprets the Delphi picture (was an ISO stub)
Implemented a real Delphi-picture FormatDateTime in rtlcompat (yyyy/yy, m/mm/mmm/mmmm,
d/dd/ddd/dddd, h/hh, n/nn, s/ss, 'literal', am/pm; English names). Previously it ignored the
format and always returned ISO — wrong for WebDAV's HTTP-date header
("ddd, d mmm yyyy hh:nn:ss 'GMT'" -> "Sun, 21 Jun 2026 07:29:07 GMT" now) and for any
date routed through FormatDateTime (logs/display). Fixes the documented WebDAV upload-timestamp
TODO. Full build + ctest green; all protocols regression-clean.

## S3 upload/download WORK — SubString off-by-one fixed (bucket name truncation)
S3 file transfer now round-trips (harness: cd /testbucket, upload -> bucket has the object,
download -> byte-identical). Root cause: UnicodeString::SubString clamped a start<1 by SHRINKING
count (std::string style), but Delphi Copy/SubString clamps start to 1 and KEEPS count.
S3FileSystem::ParsePath does `BucketName = Path.SubString(0, P-1)`, so "testbucket" became
"testbucke" -> MinIO "specified bucket does not exist". Fixed SubString to Delphi semantics
(start<1 -> 1, count unchanged). CLASS fix (any SubString(0/negative, n) across the engine).
All four protocols now do connect/list/transfer; ctest green; regression clean.

## S3 ops checked; Tab-switch added
S3 file ops: mkdir (create bucket) and delete (remove bucket) WORK at root; rename returns
"Operation not supported" — correct S3 behavior (no bucket-rename API), not a bug. Object-level
inside buckets uses copy+delete. So S3 is functionally complete for connect/list/transfer + the
ops S3 actually supports. GUI: Tab now switches the active panel (Norton/WinSCP classic).

## WebDAV HTTPS/TLS WORKS — fifth transport verified
WebDAV over TLS connects via neon's OpenSSL path: harness `WINSCP_DAVS=1` (Ftps=ftpsImplicit)
against an rclone https WebDAV server (self-signed) -> cert-verification prompt fires
(OnQueryUser, auto-accepted) -> CONNECTED -> lists files. enginebridge::connectSftp gained a `tls`
flag (Ftps=ftpsImplicit for WebDAV/S3); the GUI Login dialog gained an Encryption combo
(No encryption / TLS-SSL) shown for WebDAV/S3. Plain WebDAV/S3 regression clean.
HTTPS test server: `docker run -p 8443:8443 -v data -v cert -v key rclone/rclone serve webdav
/data --addr :8443 --cert /cert.pem --key /key.pem --user winscp --pass winscp123`.

## Phase 7 GUI round 3 — queue dock, sorting, TLS, prefs, polish (all 4 protocols GUI-verified)
GUI is now a well-rounded WinSCP file manager, every protocol exercised through the actual GUI
process (SFTP/WebDAV download + S3 connect rendered live via WINSCP_AUTOCONNECT/AUTOXFER):
- **Transfer queue** dock (Copy + Move feed it; live queued->active->NN%->done/failed; Ctrl+Q).
- **Column sorting** (click header, arrow indicator, dirs-first within key).
- **WebDAV/S3 over TLS** (Login Encryption combo; ftpsImplicit).
- **Tab** switches panels; **synchronized browsing**; navigation history (Back/Forward).
- **Show hidden files** toggle + **Preferences** dialog (persisted in QSettings); window geometry +
  splitter persisted.
- Native toolbar icons; directory operations (recursive); F3/F4 open/edit.
Build reproducible from scratch; ctest green; Windows tree untouched. FTP backend is the remaining
protocol (deferred to last). Other future work: true background (threaded) queue, Linux build,
remaining WinSCP dialogs.

## Linux-readiness audit (toward the macOS→Linux goal)
Audited native/ + the putty unix backend for macOS-only APIs. Findings: the platform code is
already POSIX/__APPLE__/__linux__-clean — getticktime/noise use clock_gettime (portable), ParamStr
is __APPLE__(_NSGetExecutablePath)/__linux__(/proc/self/exe)-guarded, paths via getenv. One real
Linux blocker fixed: the harness + winscp-qt whole-archive link used macOS-ld64 `-Wl,-force_load`,
which GNU ld/lld don't understand — now `if(APPLE) -force_load else --whole-archive/--no-whole-archive`
(macOS link byte-unchanged + verified; the Linux path is in place but UNTESTED — no Linux box here).
Remaining for an actual Linux build: build the vendored libs (neon/expat/libs3 already CMake; putty
already portable) on Linux, install Qt6/OpenSSL, and shake out any link-order issues GNU ld is
pickier about than ld64. MACOSX_BUNDLE degrades to a normal executable on Linux (harmless).

## Background transfer queue (threaded) — multi-file transfers no longer freeze the UI
F5 Copy / F6 Move now run the batch on a worker std::thread; the queue dock updates live (progress
marshaled to the UI thread via QMetaObject::invokeMethod) and the UI stays responsive (local
browsing works during a transfer). Engine safety: it's single-connection/non-thread-safe, so (a)
every bridge entry point now takes a recursive engine mutex (g_engineMutex), and (b) remote UI
actions (connect/disconnect/remote-nav/remote-ops) are gated by gTransferRunning for the batch's
duration. Verified in the GUI process: a 3-file background download (hello/owned/xfer-up ->
/tmp/dlq) completes "done" with "Transferred 3/3", no crash, files byte-present. ctest green;
harness (single-threaded) unaffected by the mutex. Note: still ONE connection -> transfers are
serial and remote browsing is blocked mid-batch (WinSCP uses a 2nd connection for true parallelism;
that's a future enhancement).

## FTP (FileZilla) — phase started: engine side compiles, lib is the mountain
- `FtpFileSystem.cpp` compiles clean (RTL gaps filled). Cannot link — needs the FileZilla lib.
- FileZilla lib scoped in docs/porting/FTP-SCOPE.md. Key finding: `stdafx.h` (524 lines) pulls
  `<afx.h>` (MFC → windows.h) AND `FileZillaApi.h` → `AsyncSslSocketLayer.h`, so the header chain is
  tightly coupled — even the "simple" TUs (ServerPath/structures) transitively need the afx shim +
  OLE + socket headers to parse. So the first compilable TU requires building most of the shim layer
  at once (CString/CTime/CFile/collections/CCriticalSection + a POSIX CAsyncSocketEx replacing the
  WSAAsyncSelect/hidden-helper-window message pump). This is a dedicated multi-session effort; doing
  it piecemeal yields no runnable increment until the whole chain parses. Groundwork + map committed.

## FTP: libwinscpfilezilla.a BUILDS (entire FileZilla backend compiles natively)
All 16 source/filezilla TUs + the compat runtime (afx_format/afx_statics/winmsg) compile and archive
into libwinscpfilezilla via native/filezilla/CMakeLists.txt (links rtlcompat for -fshort-wchar; compat
shims first on the include path; genprops engine headers). afx_statics.cpp defines the CStringA
empty-string statics (_afxDataNilA/_afxPchNilA). Remaining for working FTP: build the engine FTP TUs
(FtpFileSystem.cpp + CoreMain.cpp) into winscpcore, link the lib into harness + winscp-qt, wire
Protocol::Ftp in enginebridge + un-guard the FTP branch of TTerminal::Open(), then runtime-test vs a
Docker FTP server (and tune the select-loop edge-trigger semantics in winmsg.cpp).

## FTP WORKS: connect + login + directory listing + upload (native FileZilla)
Native FTP via the ported FileZilla backend now connects, authenticates (server: OK LOGIN), lists
the remote directory (3 entries with sizes), and uploads a file (verified on the server). The async
socket emulation is functional: control + PASV data channels connect, the message pump delivers
events, and the select-loop fires FD_READ (level, drives the FTP state machine) + FD_CLOSE on a real
peer EOF (peeked with MSG_PEEK|MSG_DONTWAIT to detect end-of-listing without blocking the select
thread or racing FileZilla's reader). Remaining FTP polish: download + remote ops (mkdir/rename/
delete) stall after upload — a follow-on data-channel nuance to chase. SFTP/SCP/WebDAV/S3 unaffected.

## FTP COMPLETE — all 5 protocols fully functional (connect/list/transfer/ops)
Native FTP (ported FileZilla) now does the full set: connect, login, list, upload, download, mkdir,
rename, AND delete (incl. directory delete). Last two fixes: (1) PreserveDownloadFileTime guarded on
non-WIN32 (FileZilla's CFile FILE* handle is incompatible with the platform SetFileTime; the
mismatch faulted the worker and hung downloads); (2) FTP DeleteFile falls back to TRemoteFile->
FileName when a directory's FullFileName carries a trailing slash (UnixExtractFileName then returned
"", and FileZilla's RemoveDir rejected the empty name -> INVALIDPARAM).

Full matrix (harness, vs local Docker servers): SFTP/SCP/WebDAV(+TLS)/S3/FTP all connect+list+
transfer; SFTP/WebDAV/FTP also do mkdir/rename/delete; S3 bucket-level ops. Build from scratch +
ctest green; Windows tree untouched (FTP source edits #ifdef-guarded, in UPSTREAM-PATCHES).

## Transfer queue: rich + parallel (the "cola + paralelas" milestone)
The queue dock is now a real WinSCP-style queue: Operation/File/Size/Progress/Speed/Time-left/Status,
a Cancel button (aborts via the engine progress sink -> SetCancel(csCancel)) and Clear-finished.
Engine progress sink reports TransferProgress {file, transferred, total, cps} and returns bool to
cancel. Parallel transfers: a >1-file plain remote copy fans out over 2 concurrent connections
(enginebridge parallel pool: per-ParConn TTerminal + own mutex, so no global-lock serialization).
Verified byte-perfect (MD5) for SFTP over 2 connections, repeatable. FTP and FTPS coverage is documented under FSC-225 below.

## GUI polish + real-world hardening (drag&drop, editor, auth, and two critical crash/stall fixes)
The GUI is now a daily-usable WinSCP Commander, and two bugs that only appeared against REAL servers
(invisible on localhost) were tracked down and fixed.

GUI/features this round:
- **Drag & drop**: inter-panel (copy/upload) AND external Finder→panel (import local files/folders,
  recursive). Resizable+persistent table columns (set once, render only swaps rows). Native file-type
  icons (QFileIconProvider). Compact transfer-queue rows. Status bar shows selected count + size.
- **Internal editor** (the classic WinSCP notepad): Find (Ctrl+F), Ln/Col, word-wrap, Save&Close,
  unsaved-changes prompt. Double-click a file opens it (F3 = OS editor). **Edit-and-watch**: opening
  a remote file in any editor watches the temp copy (QFileSystemWatcher) and auto-re-uploads on save,
  shown in the transfer queue. Folder upload (recursive) via drag.
- **Auth**: SSH **public-key** login (Login key picker; OpenSSH keys auto-converted to .ppk via
  PuttyTools, temp deleted after connect; password field = passphrase). **Host-key verification**
  prompt (fingerprint Yes/No, was auto-accepting). **Overwrite confirmation** before transfers
  (Overwrite/Skip/Cancel). Transfer/delete/mkdir/rename failures now reported (were silent "done").
- **Open Terminal** (Ctrl+T) launches the system terminal with `ssh user@host -p port`.
- **Diagnostics**: always-on per-op log /tmp/winscp-native.log + SIGSEGV/SIGABRT crash handler with
  backtrace (Options > Open diagnostics log file). Opt-in full SSH/SFTP protocol log via
  WINSCP_SESSIONLOG=1 -> /tmp/winscp-session.log.

Two critical fixes (both localhost-invisible, found via the new logging):
1. **Random delete/chmod crash** — `TTerminal::FOperationProgress` was never initialized in the
   constructor; `TryStartOperationWithFile` (delete/chmod/move/calc-size) dereferenced the garbage
   pointer -> nondeterministic SIGSEGV. Init to NULL in the ctor (UPSTREAM-PATCHES; upstream relies on
   NULL via a DebugAssert but never sets it).
2. **Upload stalls at ~3% then "Timeout waiting for server to respond"** — native/putty/src/uxnet.c
   `ns_try_flush` never called `plug_sent`. PuTTY's `ssh_sent` unthrottles AND queues the next output
   chunk when the socket send backlog drains; without it, once the socket backlogs (any real/slow
   network) the first burst went out and the rest never did. Never reproduced on localhost (loopback
   never backlogs); reproduced by forcing a tiny SO_SNDBUF, fixed, verified byte-perfect (MD5).
Supporting: GetGlobalOptions() null-guard (logging crashed on native), WaitForMultipleObjects INFINITE
bug (1ms -> real infinite), g_confirmCb gated to connect-only (no GUI calls from worker threads),
TSessionLog per-line fflush. Full build + ctest green; Windows tree untouched (source edits guarded
or correct-everywhere, in UPSTREAM-PATCHES.md).

NEXT: WinSCP feature/UI fidelity batch — dark theme, file-mask filter + select-by-mask, clipboard
(copy path/URL), new file + duplicate, recursive chmod + richer Properties, swap panels, free space
in status bar; then tree view, tabs, the F5/F6 copy dialog (target + transfer mode binary/text).

## Branding + GUI fidelity batch (FreeSCP, tabs, tree, bookmarks, toolbar, icon)
The app is now branded **FreeSCP** (a native macOS/Linux port of WinSCP) and gained the remaining
high-visibility WinSCP UI:
- **Session tabs** — multi-session: the bridge went from a single TTerminal to a vector of sessions
  with an active index (call sites unchanged via g_terminal/g_sessionData/g_password/g_lastParams
  macros resolving to AS(), the active session). connectSftp pushes a new session/tab; a QTabBar (with
  a "+" button) switches/closes them, saving+restoring each tab's remote+local paths.
- **Directory tree** — toggleable, lazy-loaded per panel; remote tree restores the session CWD after
  probing a subdir; off by default (matches WinSCP Commander).
- **Bookmarks** menu (Ctrl+B add, jump, remove; persisted).
- **Copy/Move dialog** (editable target before transfer); **Properties** shows type/size/owner/
  modified + **recursive chmod**; **select-by-mask** (Ctrl++/-), **create file** (Shift+F4),
  **copy path/URL** (Ctrl+Shift+C).
- **Richer toolbar** (New folder / Delete / Properties / Queue+Log toggles).
- **App icon**: cleaned icon.png (black corners/border flood-filled to transparent) -> winscp.icns,
  bundled via CMake; CFBundleName=FreeSCP.
- **Settings**: all QSettings use the default ctor + an org chosen at startup (offscreen/test runs use
  an isolated "WinSCP-native-port-test" org) so headless test runs can never wipe the user's real
  saved sites; site Save syncs immediately. Visible strings say FreeSCP; internal names (QSettings
  org/app, logs, protocols) unchanged so saved sites/prefs keep working.

README.md rewritten for FreeSCP (the gap it fills, ported-engine-vs-rewritten-GUI explanation, build/
run). NEXT: drag OUT to Finder (export remote by dragging out — macOS file promises), recent-dirs
dropdown, dark theme, Find files.

## Public release: v0.1.0 (signed + notarized), public repo, website
FreeSCP shipped its first public macOS build and went public.
- **Release v0.1.0** — signed (Developer ID) + **notarized** + stapled; stable asset
  `FreeSCP-macOS-arm64.zip` at `releases/latest/download/...`. Build via
  `native/scripts/release-macos.sh` (macdeployqt bundles Qt, deep hardened-runtime codesign,
  notarytool, staple, zip). Self-contained .app.
- **Repo public** (github.com/oegea/FreeSCP, GPLv3) — LICENSE (GPLv3 + AI-icon exception),
  CONTRIBUTING (issues yes / code PRs no), .gitignore (build + signing secrets). Secret audit clean
  (tracked + history): no creds/keys/personal paths; only OpenSSL upstream test fixtures + public
  Team ID/authorship.
- **Website** (GitHub Pages, `gh-pages` branch) — https://oegea.github.io/FreeSCP/ — WinSCP-inspired
  landing: hero, Download-for-macOS (latest), Linux coming-soon, generic-content screenshot, features.
- **App polish** — app icon (cleaned, bundled, CFBundleName=FreeSCP), branded message boxes
  (FreeSCP icon, no empty icons), custom About (icon/repo/GPLv3/credit), drag-OUT to Finder (files),
  empty-host connect error fixed (was garbage), Login test-cred prefill removed, QSettings isolated so
  test runs can't wipe real sites.

Tomorrow: continue ROADMAP.md (drag-out of folders, recent-dirs dropdown, find files, transfer
settings binary/text, SSH tunnel). Engine/protocol parity is done; remaining work is GUI/UX + auth.

## Linux x86-64 BUILDS + RUNS — second native platform (same src, same repo)

FreeSCP now compiles and runs on **Linux x86-64** from the identical source tree, no macOS regression.
Toolchain: clang 18, CMake/Ninja, Qt6 (apt `qt6-base-dev`, libstdc++), OpenSSL 3, libc/libstdc++.
Build: `cd native && cmake -B build-linux -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
-DCMAKE_BUILD_TYPE=Release && cmake --build build-linux` → `harness/winscp-harness` + `ui-qt/winscp-qt`.
(Engine REQUIRES clang — `-fshort-wchar` / `-fms-extensions` / `__declspec(property)` / `-Wno-everything`;
gcc cannot build it.)

Validated on Linux x64: GUI launches + renders the full Commander (dual panes listing real dirs via the
ported engine's FindFirst, offscreen WINSCP_SHOT). **SFTP end-to-end** against a local sshd: connect,
auth (password), list, upload, download (byte-correct), mkdir, rename, delete — all green (harness
WINSCP_XFER/WINSCP_OPS, rc 0). **SCP** connect/list/upload/download works (one non-fatal "Illegal time
format" warning on a timestamp-preserve path — surfaces as a clean query, not a crash). WebDAV/S3/FTP
compile + link (their libs neon/expat/libs3/filezilla all build on Linux) but weren't runtime-tested
this session (no docker/test servers up); they share the same engine + RTL fixes.

What it took (detail in UPSTREAM-PATCHES.md "Linux x86-64 port"). Native-only (no source edit):
- **`__try`/`__except` macros removed** from rtlcompat/WinCompat.h (kept `__finally`). They collided
  with libstdc++'s internal `__try`/`__catch` in its standard headers ("expected expression" at every
  libstdc++ `catch`). The engine never uses `__try`/`__except` (0 sites); libc++ on macOS lacks those
  macros so it was invisible there. This was THE first blocker (100 errors → gone).
- **`<cstring>/<cwctype>/<cstdlib>/<math.h>` added** to the force-included WcsCompat.h. libc++ pulls the
  narrow str*/mem*/wctype/fabs decls transitively; libstdc++ doesn't, so WebDAV/S3/Configuration/Ftp
  TUs failed to find strcmp/memset/strncpy/towupper/fabs.
- **Case-exact shim headers** `native/filezilla/casecompat/{Ws2tcpip.h,FileZillaTools.h,
  transfersocket.h,asyncproxysocketlayer.h,filezillaapi.h}` forwarding to the real (differently-cased)
  files. macOS's case-insensitive FS hid these `#include` case typos; Linux is case-sensitive. Wired
  into the winscpcore_ftp group + the filezilla target include paths.
- **`AFX_COMDAT` → `__attribute__((weak))`** in native/filezilla/compat/afx.h (was empty). MSVC's
  selectany merges the duplicate `_afxDataNilA`/`_afxPchNilA` definitions (structures.cpp + afx_statics.cpp);
  GNU ld errors "multiple definition" where ld64 tolerated it. Weak makes the afx_statics defs win.

Source/ edits (guarded — Windows & macOS untouched; in UPSTREAM-PATCHES.md):
- **defs.h** `HAVE_AES_NI` guarded by `_WIN32`: native build (mac arm + Linux x86) uses software AES.
  The hand-built aes-ni.c garbles SSH decryption on x86 under clang ("Incoming packet was garbled on
  decryption"). Software AES is correct (what arm64 uses); AES-NI perf is a later revisit.
- **Exceptions.h** `FMoreMessages = nullptr` — uninitialized field (Delphi zero-init reliance) crashed
  the error path on Linux. THE ops-crash root cause.
- **Terminal.cpp** drop stray `inline` on 1-arg `LogEvent` on Linux only (link fix).

Build scripts: `native/scripts/build-linux.sh` (clang, x86-64) and `native/scripts/build-macos.sh`
(Apple Silicon, dev build) — both `cmake -G Ninja` + build, print the binary paths.

NEXT for Linux:
- **Verify the build on arm64 Linux** (future) — same source should compile; HAVE_AES_NI is already 0
  on arm so no AES-NI concern, but it's untested on aarch64-linux.
- Runtime-test WebDAV/S3/FTP (spin the docker test servers).
- Packaging (AppImage / .deb).
- x86 AES-NI correctness is the one known perf TODO (currently software AES).

## Upstream sync to 6.7.1 + bug-hunt (2026-11-13)

Branch `upstream-sync-6.7.1` (local). Base moved `74a8c03f4` → `82e192fff`; details in
UPSTREAM-SYNC.md, guarded edits in UPSTREAM-PATCHES.md, lessons in LEARNINGS.md §19.

**Builds (macOS arm64, Xcode 26 / Apple clang 21, Release):** `cmake --build` green for every target
(rtlcompat, puttycore, puttyplatform, expat, neon, libs3, winscpcore, winscpfilezilla,
winscp-harness, winscp-qt). `puttycrypto_vs` no longer exists (upstream folded the software crypto
back into the normal PuTTY build). `ctest` 2/2 — and the tests actually assert now.

**Fixed (all reproduced first, then verified):**
| Symptom | Cause | Where |
|---|---|---|
| Unreadable/garbage error text on connect (unresolvable host) | error string read after free | putty/src/uxnet.c |
| "Connection refused" surfaced as a 15 s timeout; no IPv6→IPv4 fallback | SO_ERROR consumed twice; later addresses never serviced | uxnet.c, rtlcompat WinSock.cpp |
| App killed when the peer closed mid-write | SIGPIPE not ignored | uxnet.c |
| macOS build broken since the Linux commit | recursive case shims; `inline LogEvent` | filezilla/casecompat, Terminal.cpp |
| `ExtractFilePath`/`LastDelimiter` returned nothing | libc++ wide builtins under -fshort-wchar | rtlcompat ShortWchar.h |
| Abort right after accepting a host key when the INI is not writable | throwing destructor | HierarchicalStorage.cpp (guarded) |
| INI + `wscp_*.tmp` written inside the .app bundle | engine default path; DELETE_ON_CLOSE ignored | enginebridge.cpp, SysExtra.cpp |
| Non-ASCII file names broken on FTP/S3/WebDAV; non-ASCII passwords rejected | UTF8String did not transcode | rtlcompat strings |
| FTP status/errors shown as `str#NN` | private resource ids | filezilla/compat/TextsFileZilla.h |
| GUI segfault starting a multi-file transfer (2nd connection) | TObject memory not zero-filled | rtlcompat Object.h |
| Crash report on every quit with a session open | static destruction order | enginebridge.cpp `shutdown` |
| Downloading a folder dumped its contents into the target | trailing "/" in FullFileName | enginebridge.cpp |
| Closing an FTP session: intermittent crash; with >1 FTP session, messages could reach the wrong worker | worker thread never got WM_QUIT (GetMessage always TRUE), its handle was not waitable, one message queue shared by all threads | filezilla/compat/winmsg.cpp, rtlcompat Threading.cpp |

**Verified end to end** (OpenSSH, vsftpd, Apache mod_dav, MinIO — Docker, host-mounted data):
connect/list, upload+download round trip, mkdir/rename/delete, 40 MB random file with a non-ASCII
name (byte-identical), directory tree round trip (`diff -r` clean) on **SFTP, SCP, FTP, WebDAV, S3**;
error paths (unknown host, closed port, black-holed address, wrong password, non-SSH port,
unwritable INI, server restart mid-session) all end in a readable message and a normal exit; the Qt
GUI offscreen: connect, 3-item queued download over parallel connections, exit code 0, render checked.

**Not done / known gaps after this sync:**
- **Linux**: not rebuilt (the Docker VM disk was full). `ShortWchar.h` only acts on clang; the
  libstdc++ side of `std::wstring` under `-fshort-wchar` is unreviewed.
- New upstream engine features are compiled in but **not exposed in the UI**: local↔local
  synchronization (its Windows-shell half is guarded out — needs a native implementation),
  OpenSSH-agent selection (the Unix agent client is still a stub), configurable checksum commands,
  WebDAV redirect policy options, large-file editor warning.
- SCP with a non-UTF-8 server locale shows non-ASCII names as Latin-1 (same as upstream "Auto");
  the UI has no "UTF-8 file names: On" switch yet.
- FTP timers are still stubs (`SetTimer`/`KillTimer` in filezilla/compat/winmsg.h): FileZilla's own
  keep-alive and timeout timers never fire. Two simultaneous FTP sessions are now isolated at the
  message-queue level but were not exercised; see FSC-225 for subsequent FTP pool tests.
- `DWORD` is `unsigned long` (8 bytes) in rtlcompat — no failure traced to it, but it is not the
  Windows width.
- Release artifacts (v0.1.1) predate all of the above; a new signed build has not been cut.

## Release pipeline for v0.2.0 (2026-11-13)

Four targets, three files (see the README download table):

| Asset | Built by | Tested by |
|---|---|---|
| `FreeSCP-macOS-universal.zip` (arm64 + x86_64, macOS 12+) | `.github/workflows/macos.yml` → `native/scripts/build-macos-universal.sh` (official Qt via aqtinstall, static OpenSSL from source); signed + notarized locally with `native/scripts/release-macos.sh <version> <FreeSCP.app>` | CI: ctest natively and under Rosetta, launch of the staged bundle on both architectures. Locally: `native/scripts/e2e-ssh.sh` on the signed app, natively and with `E2E_RUN="arch -x86_64"` |
| `FreeSCP-Linux-x86_64.AppImage`, `FreeSCP-Linux-aarch64.AppImage` (glibc 2.35+) | `.github/workflows/linux.yml` on `ubuntu-22.04` / `ubuntu-22.04-arm` → `build-linux.sh` + `package-linux.sh`; attached to the release on `v*` tags | CI: ctest, `e2e-ssh.sh` against a local sshd (SFTP + SCP round trips, tree, failure paths, offscreen GUI), then the AppImage itself under xvfb (connect + queued download) |

Why not Homebrew for the macOS release: its Qt/OpenSSL are single-architecture and built for the
build machine's macOS version — the v0.2 development build linked that way required macOS 26.
`build-macos.sh` (Homebrew) remains the quick developer build.

Release procedure: bump `FREESCP_VERSION` (native/ui-qt/CMakeLists.txt) → push → take the
`FreeSCP-macOS-unsigned` artifact of the macOS workflow → `release-macos.sh` → run `e2e-ssh.sh` on the
result → `gh release create vX.Y.Z --draft` with the two macOS zips → push the tag (the Linux workflow
attaches both AppImages) → publish the release → update the version strings on the website (`gh-pages`).

The app now shows a first-launch dialog (and Help → Support FreeSCP): free, GPLv3, no telemetry,
optional Ko-fi link. "No telemetry" is literal: the engine's usage counters are never sent anywhere.
(Until 0.3.0 the GUI had no network code at all; since 0.3.1 its only request is the version check
described at the end of this file, `native/ui-qt/updatecheck.cpp` - the only user of Qt Network.)

## Feature round: connection options, transfer settings, find / sizes / compare (2026-11-16)

### What is new in the GUI
| Feature | Where | Engine path |
|---|---|---|
| **SSH tunnel** (jump host; password or key) | Login > Advanced > Tunnel | `TSessionData::Tunnel*` -> `TTerminal::OpenTunnel` (PuTTY port forwarding) |
| **Proxy**: SOCKS4, SOCKS5, HTTP (with credentials) | Login > Advanced > Proxy | `ProxyMethod/Host/Port/...` (PuTTY, FileZilla, neon) |
| **Authentication prompts**: password, key passphrase, keyboard-interactive / 2FA, proxy password | dialog during login | `OnPromptUser` -> `engine::setPromptCallback` |
| **FTPS** explicit / implicit, **FTP active mode** | Login (Encryption), Advanced > Connection | `Ftps`, `FtpPasvMode` |
| **UTF-8 file names** Auto/On/Off, **server CR/LF** | Advanced > Connection | `NotUtf`, `EOLType` |
| **Transfer Settings**: binary/text/automatic, preserve timestamp, set permissions, name case, file mask, exclude hidden, newer only, resume (.filepart), speed limit | Options menu, Preferences > Transfer, Copy/Move dialog | `TCopyParamType` (`FillCopyParam`) |
| **Find Files** (local + remote, WinSCP masks, Focus) | Commands > Find Files (Ctrl+Alt+F) | `TTerminal::FilesFind` / `engine::localFind` |
| **Calculate Directory Sizes** | Files menu / context menu (Shift+Alt+Enter) | `TTerminal::CalculateFilesSize` |
| **Compare Directories** (by time and/or size) | Commands (Shift+F2), criteria in Preferences > Panels | `panelcompare.h` |
| **Compare Files** side by side, local vs remote | Files menu / context menu (Ctrl+Shift+D) | `textdiff.{h,cpp}` + `diffview.cpp` |
| Listing errors are shown (never an empty panel); Open Terminal uses `ssh -J` for tunnelled sessions | | `OnShowExtendedException` |

New UI sources: `logindialog`, `transferdialog`, `finddialog`, `diffview`, `textdiff`, `panelcompare.h`,
`uicommon.h`. New targets: `freescp-bridge-cli` (drives the bridge API without Qt), `test_uilogic`,
`test_wintime`.

### Bugs found by running the new features end to end (all fixed)
| Symptom | Cause | Where |
|---|---|---|
| Every upload stamped the remote file **2009-04-22**; downloads kept "now"; remote listings in UTC | `GetFileTime`/`SetFileTime`/`GetTimeZoneInformation`/`FileTimeTo*` were stubs ("local == UTC"), and `FILETIME` was 16 bytes while the engine reads it as an `__int64` | new `rtlcompat/src/WinTime.cpp`, `wintypes.h` |
| A timestamp at exactly midnight shown as `Dec 31 24:00:00` | day/time split of a double without rounding to the millisecond | `SysExtra.cpp` `Split` |
| Synchronize: local times were garbage; "delete local" could not remove a directory with content | `FindData.ftLastWriteTime` never filled; engine builds `dir\\file` paths | `SysExtra.cpp`, guarded `Common.cpp` |
| `FindFirst("<dir>/<name>")` returned the first entry of the directory for ANY name | mask/name part of the path ignored | `SysExtra.cpp` |
| WebDAV listings had no timestamps | `TFormatSettings` month names empty (RFC 1123 date parse) | `SysUtils.hpp` |
| FTP: server time zone never detected (files off by the UTC offset; sync re-uploaded everything) | `wcstol` not shimmed for 2-byte `wchar_t` (MDTM parse); `Variant` -> integer truncated instead of rounding | `WcsCompat`, `SysUtils.hpp` |
| SSH tunnel: crash, then "host key wasn't verified", then hang on disconnect | no listening sockets in `uxnet.c`; `GetCurrentThreadId` 64-bit vs the engine's `unsigned int`; `ResumeThread` returned 0; `StoredSessions` NULL | `uxnet.c`, `Threading.cpp`, `enginebridge.cpp` |
| A tunnel accepted only its first forwarded connection (S3 hung) | `SO_ACCEPTCONN` cannot be queried on macOS; listeners are now declared explicitly | `WinSock.cpp`, `uxnet.c`, FileZilla `winmsg.cpp` |
| **100% of a CPU core** while the engine waited on the network (permanent with a tunnel open) | `FD_READ`/`FD_WRITE` re-reported at level instead of Windows' edge semantics | `WinSock.cpp`, `uxnet.c` |
| SOCKS proxies got a garbage destination | `sk_addrcopy` copied the sockaddr instead of the address bytes; unresolved names not typed `ADDRTYPE_NAME` | `uxnet.c` |
| FTP through any proxy hung after login | FIONREAD wrote 4 bytes into an 8-byte `DWORD`; `recv` blocked where FileZilla expects `WSAEWOULDBLOCK` | FileZilla `compat/winsock2.h` |
| FTPS never completed its handshake | `SetLastError` was a no-op and FileZilla's `GetLastError()` returned 0 | `SysExtra.cpp`, FileZilla `compat/afx.h` |
| Speed limit ignored for a transfer in the program's first second | `GetTickCount` counted from process start | `SysExtra.cpp` |
| "Exclude hidden files" did nothing for local files | dot files not flagged `faHidden` | `SysExtra.cpp` |
| Text-mode downloads would gain a CR per line | `GetLocalEOLType()` hard-coded to CRLF | guarded `Configuration.cpp` |
| 2FA with two fields answered field 0 with the password and left the code empty | headless `IsPasswordOrPassphrasePrompt` stub broader than upstream | `harness/interface_stub.cpp` |
| Unreadable remote directory shown as an empty one; rename/mkdir errors lost | `OnShowExtendedException` not handled by the bridge | `enginebridge.cpp` |
| Synchronize listed deletions it would not perform | unchecked checklist items were shown | `enginebridge.cpp` |
| FTP download did not keep the file time | obsolete `#ifdef` guard (the handle is an fd now) | `FtpFileSystem.cpp` (guard removed) |
| Random() always 0 (tunnel port "randomization") | stub | `SysExtra.cpp` |

### Verified end to end (macOS arm64; OpenSSH x2, vsftpd x3, Apache mod_dav, MinIO, local proxies, asyncssh 2FA servers)
`native/scripts/e2e/servers.sh up <dir>` starts everything; `native/scripts/e2e-features.sh <build> <dir>`
runs **217 checks** (conn 12, auth 11, tunnel 14, proxy 20, ftps 4, xfer 48, resume 9, find 48, sync 20,
gui 31 — some need a LAN address / asyncssh and are skipped otherwise) and passes; so do `ctest` (4),
`e2e-ssh.sh`, and the LEARNINGS §19 matrix on FTP / WebDAV / S3 (40 MB non-ASCII file, tree round
trip) with its failure paths. Throughput after the event-loop change: 200 MB SFTP up + down in 6.7 s
direct, 7.7 s through a tunnel; an idle tunnelled session uses ~0.15 s CPU per 10 s.

### Not done / known limits
- **Linux not rebuilt** with any of this (the Docker VM disk was full again). `WinTime.cpp`, `uxnet.c`
  and `WinSock.cpp` have a Linux path by construction (`st_mtim`, glibc `tm_gmtoff`, `MSG_DONTWAIT`)
  but it is unverified; the CI workflow will be the first to compile it.
- Checked only offscreen + by rendering every dialog to PNG; nobody has clicked through the new
  dialogs on a real display yet.
- SFTP/SCP connections to `localhost` are never sent through a proxy (PuTTY/WinSCP default); there is
  no "proxy local addresses too" switch.
- FTP through an SSH tunnel: only the control connection is tunnelled (as in WinSCP); listing fails
  with the server's message.
- Resume was exercised on SFTP only. FTP resume (REST) and the S3/WebDAV paths were not tested.
- Site passwords (now also tunnel/proxy passwords) are still stored as typed in the settings store;
  there is no master password yet.
- Transfer Settings are global (as edited from the Copy dialog they become the new defaults), not
  per transfer or per site; no presets.
- Compare Files is read-only and loads both files in memory (text view up to 16 MB each).
- S3 "rename directory" in the harness ops test reports `rename ok=0` (unchanged, pre-existing).
- (FTP timers: implemented in the bug hunt below.) Two simultaneous FTP sessions in tabs work for
  listing and transfers (adversarial suite); see FSC-225 for subsequent FTP pool tests.


## Pre-release bug hunt for 0.3.0 (2026-11-16)

Method: an independent read-only review of the whole diff, a second build with **AddressSanitizer**
(every suite re-run under it), and an adversarial suite (`native/scripts/e2e-adversarial.sh`, 84
checks) aimed at what could break: time zones, cancellation, servers dying or freezing, descriptor
limits, symlinks, odd file names, several sessions in tabs, sites saved by 0.2.

| Found | Cause | Fix |
|---|---|---|
| **Every transferred file leaked a descriptor**, and closing local file N destroyed wait object N (another session's socket event -> that session hung) | `CloseHandle` only knew wait objects, and their ids shared the small-integer space of fds | `Threading.cpp`: ids start at 0x40000000, `CloseHandle` closes fds (500 files with `ulimit -n 256`: 5 fds before and after, all protocols) |
| Synchronize "delete local" **followed directory symlinks** and deleted the target's contents (reachable only since recursive delete started working) | attribute follows links | guarded `Common.cpp`: a link is unlinked |
| `winscp_wcslen` (and any hand-written wchar loop) compiled into a call to the system 4-byte `wcslen` with LLVM 20+ / Xcode 26: wrong lengths, out-of-bounds reads | loop-idiom recognition trusts `-fshort-wchar` to describe libc | `-fno-builtin-wcslen` wherever `-fshort-wchar` is used (found by ASan) |
| **FTP never timed out** (frozen server = endless wait) and never sent keep-alives | `SetTimer` was a stub | timers in `filezilla/compat/winmsg.cpp`, delivered low-priority like `WM_TIMER` |
| ...which exposed: crash in the FTP keep-alive; false "timeout" at the end of a long upload | `(rand()*4)/(RAND_MAX+1)` overflows with POSIX `RAND_MAX`; timer handled before the "transfer ended" message | `rand()`/`RAND_MAX` Windows-ranged for FileZilla; timer priority |
| FTP: cancel a download the server had already finished sending -> next command hung | FileZilla skips "the next reply" although the 226 was already consumed | guarded `FtpControlSocket.cpp` |
| Downloaded `what?.txt` saved as `what%3F.txt`; local `a%20b` uploaded as `a b` | Windows invalid-character replacement | `InvalidCharsReplacement = NoReplacement` |
| A local file whose name contains `*`, `?` looked up as a mask | `FindFirst` | an existing path is taken literally first |
| A tab returned to the directory it was opened in after another session was opened | tab state saved only on tab switch | saved before connecting |
| Copy/Move to a typed target that cannot be opened transferred into the previous directory | no check after navigation | cancelled with the error |
| PuTTY socket list shared by threads without a lock; `GetTickCount` 64-bit vs the engine's 32-bit copies; EOF kept signalling the event loop; quit during a background job touched freed objects; `TFileStream` narrowed non-ASCII paths; diff view rows shifted by lone CR / U+2028; shared error string between parallel workers; `wcstol` macro form (libstdc++) | review findings | fixed individually |
| Sites saved by 0.2 on port 443 lost their TLS setting | key did not exist before | inferred on load |

**Final verification of the release code (macOS arm64):** `ctest` 4/4 · `e2e-ssh.sh` ALL OK ·
LEARNINGS §19 matrix on FTP/WebDAV/S3 + failure paths OK · `e2e-features.sh` **217/217** ·
`e2e-adversarial.sh` **84/84** · `ctest`, `e2e-ssh.sh`, `e2e-features.sh` and `e2e-adversarial.sh`
again on an AddressSanitizer build: all pass, no report.

### Known limits (documented, not bugs of this port)
- **SCP** lists the server's own clock (no zone information in `ls`); WinSCP's "time zone offset"
  session setting is not exposed yet. Timestamps of transferred files are exact.
- **FTP servers without MLSD** (vsftpd): one detected offset is applied to every listed file, so a
  file dated on the other side of a DST change is shown, and downloaded, one hour off - upstream
  behaviour. Uploads are exact.
- A local file name containing a **backslash** is uploaded under the part after it (the engine
  treats `\` as a separator).
- A file explicitly selected but excluded by the Transfer Settings **file mask** is skipped
  silently and its queue row reads "done" (the engine reports success).
- Linux: built and tested only by CI.

### Linux (CI, 2026-11-16)
The feature suite now also runs on the x86-64 Linux runner (`linux.yml`), which until 0.3.0 only
exercised SFTP/SCP. First run: **FTP did not work on Linux at all** - every listing and transfer
timed out in passive mode. Linux reports a created-but-unconnected socket as writable and readable
(BSD/macOS report nothing), the `WSAAsyncSelect` emulation posted `FD_CONNECT` before `connect()`
and its one-shot latch dropped the real one. Fixed in `filezilla/compat/winmsg.cpp`: a socket is
watched only once it is connecting, connected or listening. The code involved predates this round,
so 0.2.0 on Linux was very probably affected too.
Result on the runner after the fix: 214/217, the three misses being a test-setup step that could
not overwrite a server-owned file on a Linux host (fixed in the script). The `v0.3.0` tag build:
**217/217** on Linux x86-64. aarch64 runs the unit tests, the SFTP/SCP end-to-end test and the AppImage smoke
test only (the test-server images are x86-64).

### Release v0.3.0 (2026-11-16)
Same pipeline as v0.2.0. The signed + notarized universal app was tested with `e2e-ssh.sh`
natively and under Rosetta (`E2E_RUN="arch -x86_64"`), with `E2E_QPA=native`: the staged bundle
ships only the cocoa platform plugin, so the default offscreen GUI run aborts in Qt start-up.
The MinIO test image is no longer downloadable; `servers.sh` falls back to `bitnamilegacy/minio`.

## 0.3.1: "a newer version is available" (2026-11-17)

On startup (at most once every 24 h) the app asks `api.github.com/repos/oegea/FreeSCP/releases/latest`
for the latest tag and, if it is later than its own version, shows a notice with **Update...** (opens
`freescp.com/releases.html#latest` in the browser) and **Close**. Nothing is downloaded or installed.
Preferences > Environment switches it off; Help > Check for Updates asks on demand.

- `native/ui-qt/updatecheck.{h,cpp}` (Qt Network, the app's only own request; User-Agent "FreeSCP"
  with no version, no identifiers), `versioncmp.h` (numeric comparison, unit-tested).
- Failure policy: any problem = no notice. Total time limit 12 s, answer limit 512 KB, at most 3
  redirects, a bad certificate ends the request, only a tag of the exact form `v1.2.3` is believed.
  Quitting with the request open cancels it. Nothing is written except two settings keys.
- Verified on macOS: newer / same / older / malformed answers, HTTP 404 and 500, refused
  connection, a server that never answers, one that drips, an endless answer, a redirect loop, a
  truncated answer, markup or control characters in the tag, quitting mid-request - normal and
  AddressSanitizer builds, exit code 0 and no report every time; plus one real request to GitHub.
  `e2e-features.sh` has seven checks for it (answers come from local files).
- Packaging: Linux AppImage bundles Qt's TLS plugin (`package-linux.sh`); macOS gets it from
  `macdeployqt`. Verified for the v0.3.1 release: CI runs the AppImage with an HTTPS test answer
  (`freescp.com/update-test.json`, step "Update check works inside the AppImage") on x86-64 and
  aarch64; the signed macOS app was checked against that file and against GitHub, natively and
  under Rosetta (the first translated run takes several seconds longer; later ones ~2 s).
- Released as **v0.3.1** (2026-11-17): Linux tag build 224/224 on `e2e-features.sh`.
- Test hook: `WINSCP_UPDATE_URL` (any URL, including `file://`). Scripted/offscreen runs never make
  the request unless it is set.

## 0.3.2: AppImage catalog (2026-11-24)

appimage.github.io opened a pull request by itself to list FreeSCP (AppImage/appimage.github.io#12101)
and its automatic test failed on 0.3.1. The test starts the AppImage under Xvfb, takes a screenshot of
the first window, reads it with OCR and fails on error words. The first window is the welcome dialog,
and "the one **exception** is a check for a newer version" matched `exception`. The app itself ran fine.

- Welcome dialog reworded (same meaning, `native/ui-qt/main.cpp`). Checked by rendering the dialog
  (`WINSCP_WELCOME_SHOT`) and running the catalog's own OCR step and word lists on it: no match.
  Keep that list in mind for any text on the first window (`code/check-screenshot.sh` in their repo:
  exception, fatal, glibc, "not installed", "could not load", "failed to start", ...).
- Desktop entry in the AppImage (`package-linux.sh`): one main category (`Network;FileTransfer;`),
  a `Comment`, and `X-AppImage-Payload-License=GPL-3.0`; the catalog reads the last two.
- Left as they are, all warnings only in that test: `Linux` in the asset name (renaming breaks the
  `releases/latest/download/...` links), no AppStream file (an invalid one would be an error, a
  missing one is not), bundled libraries on the AppImage exclude list (`libstdc++`, `libX11`,
  `libfontconfig`, ... - excluding them needs testing on several distributions), no update information.
- Released as **v0.3.2** (2026-11-24), same pipeline: Linux tag build 224/224 on `e2e-features.sh`;
  signed + notarized macOS app `e2e-ssh.sh` ALL OK natively and under Rosetta (`E2E_QPA=native`; for
  the Rosetta run the harness of a developer build is arm64 only, so it was started through a
  wrapper that runs it with `arch -arm64`).
- Website: version strings, and the headline now leads with the project's own name ("FreeSCP. The
  WinSCP engine, natively on Mac & Linux.") instead of "WinSCP." alone.

## Upstream sync + UI fidelity round (2026-11-25, released as 0.4.0)

### Upstream
Merged `winscp/master` up to `b56534410` (9 commits; in the engine: Issue 2492 SCP upload failure,
Issue 2487 failed configuration save, a double free in the FTP control socket). One conflict
(`TIniFileStorage` destructor: upstream fixed it its own way) and one regression the merge brought
in, found by `e2e-ssh.sh` and fixed with a guarded patch - see UPSTREAM-PATCHES.md and LEARNINGS 21a.
`winscp/dev` (6.8, unreleased) is not merged.

### What is new in the GUI
- **Panels like WinSCP's Commander**: per-panel navigation toolbar (directory drop-down with the
  path hierarchy and the recent directories, open directory, filter, back / forward, parent, root,
  home, refresh, find, tree) and operations toolbar (Upload / Download, Edit, Delete, Properties,
  New, select / unselect / select all); the path as a caption above the list (highlighted in the
  active panel, click to type); WinSCP's columns (local: Name, Size, Type, Changed - remote: Name,
  Size, Changed, Rights, Owner) with remembered widths; one timestamp format for both panels; status
  line `<selected> of <total> in <n> of <count>` with hidden / filtered counts; lock, protocol and
  session time in the main status bar; menus in WinSCP's order (Local, Mark, Files, Commands, Tabs,
  Options, Remote, Help); flat function-key bar. Files: `filepanel.h`, `icons.{h,cpp}` (own icon
  set, drawn in code - nothing of WinSCP's artwork), `panellogic.h` (pure logic, unit-tested).
- **Properties (F9)**: several files, owner / group where the server allows, special bits, "add X
  to directories", recursive; local files too (`propsdialog.cpp`, `localops.h`).
- **New > Link** (symbolic / hard), **Duplicate** (Shift+F5) and **Move To** (Shift+F6) - on the
  server for a remote panel -, panel **filter** by file mask, Select / Unselect dialog, select all /
  invert, **Open Directory** (Ctrl+O) with bookmarks and persisted recent directories, Tabs >
  **Sites**, **Server and Protocol Information** (protocol, encryption, capabilities, free space).
- **Reconnect**: a session whose connection is gone is offered to be reopened in the same tab, in
  the same directory (also when a transfer fails for that reason).
- **Login dialog** arranged like WinSCP's: captions above the fields, Save / Advanced inside the
  Session box, Manage (Rename, Delete) at the bottom left.
- **Keep Remote Directory up to Date** (Commands, Ctrl+U): watches a local directory and reflects
  every change on a remote one until stopped (`keepuptodate.cpp`, `keeplogic.h`).
- **Internal editor** rewritten (`editor.cpp`, `editorlogic.h`): keeps the file's encoding,
  byte-order mark and line endings; refuses binary files; find / replace bar, Find Next, Go to
  Line, Reload, word wrap; status bar with position, encoding and line endings.
- **Master password** (Preferences > Security; `secrets.cpp`): saved site / tunnel / proxy
  passwords stored encrypted with the engine's AES-256 scheme; opt-in, nothing changes without it.

### Bugs found by testing the new operations on every protocol (all fixed)
- **S3: no folder could be deleted from the panel** (present in 0.3.2): the key went out as `dir//`.
- SFTP: an owner / group *name* the session cannot translate to an id was sent as id 0.
- SCP: "permissions recursively + add X to directories" failed on its first command.
- SFTP: duplicating a directory failed and left an empty file under the new name; now refused up front
  (S3 likewise; S3 folder move / rename says so instead of "Error renaming file").
- A local directory that does not exist showed as an empty panel.
- **The editor damaged files that are not UTF-8 with LF** (present in 0.3.2): ISO-8859-1 letters became
  U+FFFD, CR/LF became LF, a byte-order mark was dropped, no-break spaces became spaces, and a
  binary file opened by mistake was rewritten as text on the first save.
- **Synchronize took a directory it could not read for an empty one**: an unreadable or missing
  remote directory compared as empty (mirror to local "with delete" would have listed every local
  file for deletion), a missing local directory likewise. Both are errors now.
- **Engine: password encryption crashed on 64-bit Unix** (`Cryptography.cpp`, an `unsigned long *`
  that is 32 bits only on Windows) and **`HexToBytes()` always returned an empty string**
  (`towupper()` returns `int` here): both latent since the port began, found by the master password.
- **An upload over a file that could be neither overwritten nor deleted never returned** (present in
  0.3.2): the engine's "delete and recreate?" was answered Yes for ever.
- From an independent code review of this round (each with a regression check in section **review**):
  the editor's Reload left the session listing another directory (the next Delete / Rename in the
  panel acted there); a file opened from one tab could be saved to the server of another; a failed
  upload still marked the text as saved; closing the main window discarded unsaved editor text;
  saving a site without the master password erased its encrypted passwords; a relative target of
  Duplicate / Move To meant "/"; a typed copy target ending in "/" was refused and a local one that
  did not exist was silently replaced by the previous directory; an error while keeping a directory
  up to date turned into a whole-tree synchronization (with delete); a tab could be changed in the
  middle of a transfer; "New file" emptied an existing file of that name; copies of remote files
  were kept in fixed, world-readable directories under /tmp (now a private directory per run).
- Upstream merge: an unwritable engine cache ended the connection ("Can't create file").
- Linux: "Open diagnostics log file" called macOS's `open`.

### Engine bridge additions (`enginebridge.h`)
`remoteSetProperties`, `remoteCreateLink`, `remoteDuplicate`, `remoteMoveTo`, `remoteCapable`,
`remoteSpaceAvailable`, `sessionInformation`, `matchFileMask`, `sessionLost` / `reconnect`; listing
entries carry owner, group, link flag and link target. `freescp-bridge-cli` has a command for each.

### Tests
- Unit: `test_uilogic` covers `panellogic.h` (path hierarchy, recent list, date patterns, permission
  strings - all 4096 modes round-trip).
- `e2e-features.sh` sections **ops** (all five protocols: capabilities, session information,
  directory delete, permissions / owner / group, links, duplicate, move, rename, free space,
  reconnect - every refusal text included) and **panels** (the app driven offscreen through the real
  dialogs: columns, status lines, filter, selection, sorting, navigation, bookmarks, Properties,
  links, duplicate / move, reconnect, server information, icons).
- Section **security** (27 checks: the encryption against an independent computation, saved sites
  with and without the master password, set / change / remove, every refusal).
- Section **editor** (16 checks: byte-identical round trips per encoding, binary refusal, find /
  replace, reload, remote files) and keep-up-to-date / safer-synchronize checks in **panels** / **sync**.
- **Linux in Docker from a Mac**: `native/scripts/linux-docker.sh <arm64|amd64> build|ssh|features`
  (source copied to a case-sensitive volume, runs as a non-root user). The full feature suite runs
  on Linux aarch64 this way - CI only runs it on x86-64.
- **Intel Macs under Rosetta**: `E2E_RUN="arch -x86_64"` with `e2e-ssh.sh` / `e2e-features.sh` on the
  universal build tree (`build-universal`).

### Local release build with Xcode 26
`build-macos-universal.sh` fails to link with the official Qt 6.8.3: it asks for the `AGL` framework,
which the macOS 26 SDK no longer has (`ld: framework 'AGL' not found`). CI (macos-15) is not affected.
`QT_VERSION=6.9.3 native/scripts/build-macos-universal.sh` works locally (delete
`build-universal/CMakeCache.txt` when switching: the Qt location is cached). The default in
`deps-macos.sh` is unchanged - changing the Qt a release ships with is a release decision.

### Verified end to end (commit `13ed09543`, 2026-11-25)
`e2e-features.sh` now has 15 sections (466 checks); `e2e-ssh.sh` 12; unit tests 4 programs.

| Platform | Unit | e2e-ssh | e2e-features |
|---|---|---|---|
| macOS arm64 (dev build, Homebrew Qt) | 4/4 | ALL OK | **466 / 466** |
| macOS x86-64 under Rosetta (universal build, official Qt 6.9.3) | 4/4 | ALL OK | **466 / 466** |
| Linux arm64 (Docker, Ubuntu 22.04) | 4/4 | ALL OK | **464 passed, 2 skipped** |
| Linux amd64 (Docker under emulation) | 4/4 | ALL OK | **464 passed, 2 skipped** |

The two skips on Linux-in-Docker need `docker exec` from inside the test container (an oversized
`.filepart`, a session killed by the server); both run on macOS and in CI. One earlier amd64 run
failed "an idle tunnelled session does not spin the CPU" once: a CPU-time threshold that the
emulator's overhead can exceed (it passed in the final run).
Not run: the signed / notarized bundle, the AppImage, and GitHub CI (nothing was pushed).

### Release v0.4.0 (2026-11-25)
Same pipeline as 0.2.0-0.3.2. `main` fast-forwarded and pushed; the macOS workflow's unsigned
universal bundle (official Qt 6.8.3, macos-15) signed + notarized with `release-macos.sh 0.4.0`.
- Signed app: `e2e-ssh.sh` ALL OK natively and under Rosetta (`E2E_QPA=native`, with
  `WINSCP_SETTINGS_ORG` so the run does not touch the user's settings), plus a scripted native run
  on both architectures through the new panels, Properties, the editor, server information and
  the icon set (57 icons, none blank). The zip downloaded back from GitHub: `spctl` accepted,
  notarization ticket stapled.
- Linux (tag build on GitHub, native runners): x86-64 unit 4/4, `e2e-ssh.sh` ALL OK,
  `e2e-features.sh` **466/466**, AppImage smoke test; aarch64 unit + `e2e-ssh.sh` + AppImage smoke.
- The first CI run on `main` failed one old check ("s3: download keeps the modification time") at a
  second boundary: the reference is MinIO's file on disk. The check now allows one second there.
- Website (`gh-pages`): version strings and a screenshot of the new interface.

## Group column, default window (2026-12-10, 0.4.1)

A user asked for the group of files and folders. Upstream has it (`uvGroup` in
`source/components/UnixDirView.cpp`); the bridge already delivered `DirEntry::groupName` and only the
Properties dialog used it.

- **Remote panel: Name, Size, Changed, Rights, Owner, Group.** Group is sortable; Owner now sorts by
  the owner alone (it compared the combined `owner/group` text). S3 and WebDAV have no group: the
  column is empty there, as in WinSCP. The local panel is unchanged.
- **Default window 1280x760** (was 1100x720), bounded to the screen it opens on; a saved geometry
  wins. At 1100 the Owner column was already cut and Group would have needed horizontal scrolling.
- **Changed column sized from the font**: with a fixed 132 px the remote panel cut timestamps on
  Linux ("10 Dec 2026 10:5..."). Name / Owner / Group defaults trimmed (180 / 66 / 60) so the six
  columns also fit on a 1280 px wide screen.
- Not done: show / hide columns (WinSCP has it); owner / group in the local panel.

### Tests
- `e2e-features.sh` **panels**: the Group cell of the SFTP row, sorting by Group both ways, and "on a
  first start every column of both panels fits" (`fit|<side>` scripted command). 468 checks now.
- The Group checks read `/opt/e2e-grp` in the sshd container, which `servers.sh up` creates (files of
  two groups). It is in the container's own file system on purpose: a bind mount from macOS shows
  every file as owned by whoever looks, so a `chgrp` there is invisible over SFTP. No `docker exec`
  from the test, so it also runs from the Linux test container.

### Verified end to end (2026-12-10, before the release)

| Platform | Unit | e2e-ssh | e2e-features |
|---|---|---|---|
| macOS arm64 (dev build, Homebrew Qt) | 4/4 | ALL OK | **468 / 468** (see below) |
| macOS x86-64 under Rosetta (universal build, official Qt 6.9.3) | 4/4 | ALL OK | **468 / 468** |
| Linux arm64 (Docker, Ubuntu 22.04) | 4/4 | not run | **466 passed, 2 skipped**; panels + gui again on the final widths |
| Linux amd64 (Docker under emulation) | 4/4 | not run | **466 passed, 2 skipped** |

macOS arm64: 468/468 before the Changed-width change; the run on the final code had one failure,
"WebDAV through the tunnel: 8 MB round trip" (`Error transferring file`), while two other builds were
running on the machine (load average ~25). The tunnel section passed 6 times in a row afterwards and
the check passed in every other run of the day; not reproduced, cause unknown.
Screens checked under Xvfb on Linux arm64 at 1440 and 1280 px wide: no horizontal scrolling, whole
timestamps. The two Linux skips are the old ones (`docker exec` from inside the test container).

### Release v0.4.1 (2026-12-10)
Same pipeline as 0.2.0-0.4.0. The workflows do not run on `main`: started by hand
(`gh workflow run`) before tagging.
- CI on `main` (native runners): macOS universal bundle built; Linux x86-64 unit 4/4, `e2e-ssh.sh`
  ALL OK, `e2e-features.sh` **468/468**, AppImage smoke test; aarch64 unit + `e2e-ssh.sh` + AppImage
  smoke. The tag build repeated all of it (468/468) and attached both AppImages.
- macOS: the CI bundle (official Qt 6.8.3, macos-15) signed + notarized with `release-macos.sh 0.4.1`.
  Signed app: `e2e-ssh.sh` ALL OK natively and under Rosetta (`E2E_QPA=native`), and a scripted
  native run on both architectures of the remote panel (six columns, the group of each file, sort by
  Group, nothing to scroll). The zip downloaded back from GitHub: 0.4.1, `spctl` accepted, ticket
  stapled.
- The published aarch64 AppImage, downloaded and run under Xvfb in Docker against the SFTP test
  server: Group column shown, whole timestamps, no horizontal scrolling. The x86-64 AppImage cannot
  be started in Docker's emulation on Apple Silicon (`Exec format error` on its static-pie runtime);
  it ran natively in CI only.
- Website (`gh-pages`): version strings. The screenshot is still the 0.4.0 one (no Group column).

## ssh-agent (2026-12-10, released as 0.5.0)

GitHub issue #1: log in with the keys of a running agent (`SSH_AUTH_SOCK`) - KeePassXC, 1Password,
Secretive, gpg-agent, hardware keys - instead of a private key file on disk.

The engine was ready (`TSessionData::TryAgent`, on by default; PuTTY's `userauth2-client.c` asks
the agent first); the port had stubs (`agent_exists()` = false) because WinSCP's PuTTY fork only
ships the Windows client (Pageant / named pipe).

- **`native/putty/src/uxagent.c`**: the agent protocol over the Unix socket. `agent_query()` answers
  synchronously (returns NULL with the reply - allowed by its contract): connect is a blocking call
  on this port and there is no handle-wait list to hang an asynchronous reader on. Bounded waits:
  5 s to connect, 15 s for a reply, 180 s for a signature (the agent may be asking its user: Touch
  ID, a hardware key). `agent_exists()` wants a socket file at the path, so a stale variable is not
  announced as an agent. Never starts an agent. `agent_connect()` (agent forwarding) is an error
  socket: not offered, `AgentFwd` is forced off in the bridge.
- **Bridge**: `ConnectOptions::useAgent` (default on) -> `TryAgent` (the tunnel's session inherits
  it); `engine::setAgentSocket()` / `agentSocket()` / `agentAvailable()`. "Too many authentication
  failures" with an agent gets a sentence saying what to do.
- **UI**: Advanced Site Settings > **Authentication** ("Attempt authentication using the SSH agent",
  with the socket in effect; saved per site as `useAgent`); Preferences > Security > **SSH agent**
  socket (`ssh/agentSocket`, empty = `SSH_AUTH_SOCK`, `~/` allowed).
- **Picking one key**: a public key file (`.pub`) as the site's private key - PuTTY then requests
  only that key from the agent. No engine change needed.
- macOS: launchd gives `SSH_AUTH_SOCK` to applications started from Finder / the Dock (checked with
  `launchctl getenv`). Linux desktops may not: hence the socket setting.

Behaviour change to know: every SSH site now offers the agent's keys first, as `ssh` and WinSCP do.
With more keys in the agent than the server's `MaxAuthTries`, a password site can fail with "Too
many authentication failures" where it logged in before (switch the agent off for the site, or name
the key).
Limits: the window does not repaint while the agent waits for its user (connect blocks the UI
thread, as it always did); no agent forwarding; no list of the agent's keys to choose from.

### Tests
- `e2e-features.sh` section **agent** (54 checks, real `ssh-agent` processes on private sockets):
  key only in the agent over SFTP / SCP / parallel connections / tunnel (also a WebDAV site's jump
  host), RSA (rsa-sha2), the per-site switch, the socket setting (wins over the variable, `~/`),
  8 keys with the right one last (fails, with the hint) and the `.pub` that fixes it, keys removed
  from the agent, `ssh-add -c` with an askpass that approves after 3 s or refuses, and agents that
  are gone / a file / a directory / dead / mute (15 s) / garbage / truncated / failing / not agents
  (`e2e/fakeagent.py`) - each ends in the password login or a clean failure. The app offscreen:
  connects with the agent, the Authentication page, saving the switch with a site, the socket in
  Preferences and across a restart.
- The suites now `unset SSH_AUTH_SOCK`: the developer's agent would otherwise be offered before
  every password (and a key that asks for confirmation would stop the run).
- `servers.sh`: `PerSourcePenalties no` on both sshd containers. OpenSSH 9.8+ refuses a source for a
  while after a few failed logins ("drop connection ... penalty: failed authentication" in the
  server log, "Server unexpectedly closed network connection" on our side); the suite fails logins
  on purpose, many in a row.

### Verified end to end (2026-12-10, working tree, not committed)
`e2e-features.sh` has 16 sections now (520 checks before the last two were added, 522 with them).

| Platform | Unit | e2e-ssh | e2e-features |
|---|---|---|---|
| macOS arm64 (dev build, Homebrew Qt) | 4/4 | ALL OK | **520 / 520** |
| macOS x86-64 under Rosetta (universal build, official Qt 6.9.3) | not rerun | ALL OK | **520 / 520** |
| Linux arm64 (Docker, Ubuntu 22.04) | 4/4 | not run | **518 passed, 2 skipped** |
| Linux amd64 (Docker under emulation) | 4/4 | not run | **517 passed, 1 failed, 2 skipped** |

After those runs the agent switch was also enabled for non-SSH sites with a tunnel (two more
checks); sections agent + gui + tunnel + auth were run again everywhere: 117 / 117 on macOS arm64,
under Rosetta and on Linux arm64; 116 / 117 on Linux amd64.
The amd64 failure, both times: "an idle tunnelled session does not spin the CPU" at 155 and 154 cs
against a limit of 150 (macOS 14, Rosetta 23, Linux arm64 29). It is the CPU time of two SSH
handshakes under emulation, the case already noted for 0.4.0; it passed in the amd64 run made for
0.4.1 earlier the same day. No agent is involved in that check.
Not run: GitHub CI, the signed bundle, the AppImages (nothing is pushed), and no real third-party
agent (KeePassXC, 1Password, Secretive, a hardware key) - only OpenSSH's `ssh-agent`.

Also by hand, against **gpg-agent 2.5.22** (an independent implementation of the agent protocol;
`--enable-ssh-support` in a throwaway home, keys added with `ssh-add`): SFTP, SCP, an RSA key picked
by its `.pub`, the tunnel, and the socket setting without `SSH_AUTH_SOCK` - all logged in. KeePassXC
needs no test of its own: it is not an agent, it loads keys into the system's OpenSSH agent.

### Release v0.5.0 (2026-12-10)
Same pipeline as 0.4.1 (workflows started by hand on `main`, then the tag).
- Committed tree, macOS arm64: unit 4/4, `e2e-ssh.sh` ALL OK, `e2e-features.sh` **522/522**.
- CI on `main` and again on the tag (native runners): Linux x86-64 unit 4/4, `e2e-ssh.sh` ALL OK,
  `e2e-features.sh` **522/522**, AppImage smoke test; aarch64 unit + `e2e-ssh.sh` + AppImage smoke.
- macOS: the CI bundle signed + notarized with `release-macos.sh 0.5.0`. Signed app: `e2e-ssh.sh`
  ALL OK natively and under Rosetta, and on both architectures a login with a key held only by a
  private `ssh-agent` (and no login without the agent). The zip downloaded back from GitHub: 0.5.0,
  `spctl` accepted, ticket stapled.
- The published aarch64 AppImage, run under Xvfb in Docker: login through an `ssh-agent` started
  in the container. The x86-64 AppImage ran natively in CI only (see 0.4.1).
- Website (`gh-pages`): version strings. Issue #1 answered with the release.

## Properties: owner and group as in WinSCP; three FTP crashes (2026-12-10, released as 0.5.1)
The Properties dialog now follows `source/forms/Properties.cpp` (`LoadRemoteToken`,
`StoreRemoteToken`) and `CustomScpExplorer.cpp` (how the lists are collected):
- Owner and Group are editable drop-down lists of the users / groups the session knows (the server's
  lists, the first 100 entries of the directory, the selected files). Read-only text when the server
  cannot change them, nothing when there is no value. Local files: read-only.
- A session that changes ownership by id only (`fcGroupOwnerChangingByID`: SFTP before version 4)
  shows `name [id]` (`[id]` without a name) and takes `name [id]`, `[id]`, a known name or a number.
  SCP shows and takes plain names.
- Several files: the value they share, else empty. An empty field = leave as it is.
- WinSCP's messages for an unknown name ("Current session allows changing ownership by UID only...")
  and for a bracket without a number ("Enter valid owner / group name.").
- Bridge: `engine::remoteOwnership()`, `TokenOf()` rewritten; test CLI `owninfo|<name>...`;
  `WINSCP_DIALOG_DUMP=1` prints a dialog's named fields.

Deliberate differences from upstream (safer): a name known without an id is refused instead of going
out as id 0; a typed name is resolved against the whole listing, not the first 100 entries; ids are
parsed with a range check (the `TryStrToInt` shim wraps: 4294967296 would have been uid 0).
An id above 2^31 reads negative (`[-2]`), as upstream, and is taken back that way.

Also fixed (in 0.5.0 as released): an agent socket setting too long for a socket address was
dropped silently and `$SSH_AUTH_SOCK` used instead; now the setting simply names no usable agent.

Found by an independent read-only review of the diff and of `uxagent.c` (no memory-safety or fd
defects in the agent client): the wrap to uid 0, the id-less name, blanks-only input, unusable
negative ids, per-file name resolution, and a GUI check that had become vacuous (a numeric preset
on an editable combo box was taken as an index).

Test environment: the sshd container runs a second sshd for `root` / `rootpw789` on port 2225
(`servers.sh`, forwarded by `linux-docker.sh`), so changing the OWNER is tested for real: by
`name [id]`, `[id]`, id; owner + group at once; recursively; two files of different owners keeping
theirs; through the dialog. `e2e-features.sh`: 549 checks.

### Three crashes found while testing this (all older than the change; all in 0.5.0)
A run of the `ops` section on a loaded machine (load average 14) failed two different FTP checks
with `Segmentation fault`. The macOS crash reports and a stress loop (`ftpstress`: N sessions, P at
a time) gave three separate defects:
1. **FTP worker thread started before it was set up.** `CreateThread(..., CREATE_SUSPENDED)` of
   the FileZilla shim ignored the flag. `CFileZillaApi::Init` fills in the thread object between
   create and resume; a thread that won the race built its control socket with no
   `TFileZillaIntern` (null dereference at the first 1 s timer tick, in
   `CFtpControlSocket::OnTimer`), and the creator could wait for ever for `m_Started`.
   Fix: `StartRoutineThread(..., Suspended)` + `ResumeThread` for it (`Threading.cpp`, `winmsg.cpp`).
2. **Crash on exit.** The FTP select thread was detached and still running while the globals it
   uses were destroyed. Fix: it is stopped and joined by an object destroyed before them.
3. **`std::terminate` when a `__finally` block throws.** `TFinallyGuard`'s destructor was
   implicitly `noexcept`. `TTerminal::DoStartup` ends its transaction in `__finally`, which reads
   the directory; a server closing the connection right then ("too many connections") aborted the
   program with "uncaught exception of type ESshFatal". Fix: `noexcept(false)`; reached normally,
   the exception leaves (Borland semantics); reached by another exception, the block's own is
   dropped (Borland would replace the first one; C++ cannot). Affects every `__finally` of the engine.

Stress, before: 2 segfaults in 400 FTP sessions (16 at a time); 8 aborts in ~900 refused logins.
After: 1800 FTP sessions (up to 48 at a time, the server's limit hit on purpose), no crash - the
failures are the server's refusals, reported as errors. SFTP 300: no crash (a few dropped by sshd's
MaxStartups).

The table below is the run made after these fixes.

| Platform | unit | `e2e-ssh.sh` | `e2e-features.sh` |
|---|---|---|---|
| macOS arm64 | 4/4 | ALL OK | 549/549 |
| macOS x86-64 (Rosetta, universal build) | - | ALL OK | 549/549 |
| Linux arm64 (Docker) | 4/4 | - | 547 + 2 skipped (no `docker exec`) |
| Linux amd64 (Docker, emulated) | 4/4 | - | 545 + 2 failed + 2 skipped |

Also: FTPS stress 300/300, `ftpstress` as above.

Linux amd64 ran while the host's load average was 60-70 (QEMU emulation next to other
containers). Its failures are timing checks: "an idle tunnelled session does not spin the CPU"
(333 cs against 150; 171 in the run before the crash fixes; the known emulation case) and one
"keep remote directory up to date" check, whose file change is made 4 s after the app is launched -
before the slow app had started to watch. `panels tunnel` again, twice, at load 8-17: the CPU check
failed both times (306, 177 cs); the keep checks all passed once, and another keep check
("without 'Update subdirectories'...") failed once. The same build measured on macOS: 15 cs
natively, 23 cs under Rosetta - the 0.5.0 figures (14 / 23), so the CPU use has not changed.
The native x86-64 CI runner is the verdict for that platform: **549/549** there (see the release).
Not tested: side by side with WinSCP on Windows; an SFTP server of version 4+ (names sent as
names); opening the drop-down with the mouse (the checks fill and read the field).

### Release v0.5.1 (2026-12-10)
Same pipeline as 0.5.0.
- CI on `main` and again on the tag (native runners): Linux x86-64 unit 4/4, `e2e-ssh.sh` ALL OK,
  `e2e-features.sh` **549/549** (so the amd64 failures under emulation were the emulation);
  aarch64 and the macOS universal build: success.
- macOS: CI bundle signed + notarized with `release-macos.sh 0.5.1`. Signed app: `e2e-ssh.sh`
  ALL OK 3/3 natively and 3/3 under Rosetta; a group change through Properties as root on both.
  The zip downloaded back from GitHub: 0.5.1, `spctl` accepted, ticket stapled.
- The published aarch64 AppImage (extracted, offscreen, Docker): group change through Properties
  as root. FTP was not exercised from that container. x86-64 AppImage: native CI only.
- Website (`gh-pages`): version strings.

`e2e-ssh.sh`, found during this release: its GUI check gave the app a fixed 3 s
(`WINSCP_AUTOXFER` + `WINSCP_SHOT`) and failed 4 times in 6 on a busy machine, the app being closed
in the middle of the 20 MB file (a `.filepart` left behind). It now drives the same transfer with
`WINSCP_UITEST` and `waitidle`. With the queue waited for, the signed app was right 12 times in 12.

## Open Terminal logs in like the session; a site's directories (2026-12-18, GitHub issue #2, released as 0.5.2)
Reported: with a site that logs in by private key, Commands > Open Terminal asked for a password,
and Terminal opened two windows.
- **Open Terminal** now passes the session's key to `ssh` (`-i <key> -o IdentitiesOnly=yes`). OpenSSH
  cannot read `.ppk`: those are converted (`terminalKeyFile` in the bridge, `uxkeyexport.c` →
  PuTTY's `export_ssh2`) to a 0600 temporary OpenSSH file, encrypted with the same passphrase; when
  the session's passphrase is not known (typed at the prompt) the app asks for it. A jump host with
  its own key is spelled out as a `ProxyCommand` (`-J` cannot carry a key). The command runs from a
  throwaway `.command` script opened with `open -a Terminal` (exactly one window; the old
  AppleScript `do script` opened Terminal's default window too). The script deletes itself and,
  when ssh ends or the window closes, the converted keys. Linux: the same script, run by the first
  terminal emulator found.
- The command is built in `terminallogic.h` (pure, unit-tested): a site may come from someone else,
  so host and user names that could become an ssh option (leading `-`) or a shell command are
  refused (no terminal is opened), file names are shell-quoted, and the destination follows `--`.
  ssh checks an `-i` file exists *before* expanding its %-tokens, so a key path with `%` cannot be
  given in any spelling: it is passed as a temporary link (removed like a converted key).
  The `-J` path and the destination had the same exposure before this change.
- **Advanced Site Settings > Directories** (WinSCP: Environment > Directories): remote and local
  directory, saved with the site; the panels open there on connect. A remote directory that cannot
  be opened is reported ("Error changing directory to ...") and the session stays in the home
  directory, as in WinSCP.
- Tests: unit tests of the command (`logic_test.cpp`: refused names; bash splits the command, and
  the ProxyCommand once more, into exactly the expected words for a key path full of `$( )`, quotes
  and `;`). New `e2e-features.sh` section `terminal` (18 checks: a key path with `$( )`, quotes and
  `%` through a jump host, nothing run and the key left in place; `.ppk` → OpenSSH conversion of the
  same key + passphrase + 0600, wrong passphrase, the app's script run for real against the test
  sshd with an encrypted `.ppk`, a `.ppk` in a path with spaces and a quote, an OpenSSH key, a jump
  host with its own `.ppk`, a password site unchanged; directories saved / opened / missing /
  edited in the dialog / page rendered). `freescp-bridge-cli` offline commands `toppk` (makes `.ppk`
  fixtures, as puttygen) and `termkey`; app UI-test command `terminal` (offscreen: writes the
  script and prints its path, opens nothing).
- Verified (working tree, 2026-12-19):

  | Platform | unit | `e2e-ssh.sh` | `e2e-features.sh` |
  |---|---|---|---|
  | macOS arm64 | 4/4 | ALL OK | 567/567 |
  | macOS x86-64 (Rosetta, universal build; `e2e-ssh` on the staged bundle, `E2E_QPA=native`) | 4/4 | ALL OK | 567/567 |
  | Linux arm64 (Docker) | 4/4 | ALL OK | 565 + 2 skipped (no `docker exec`) |
  | Linux amd64 (Docker, emulated) | 4/4 | ALL OK | 565 + 2 skipped (no `docker exec`) |

  Linux, the real launch (not offscreen; Xvfb, a stand-in `x-terminal-emulator` that runs what it
  is given): called as `-e bash <script>`, ssh logged in with a converted `.ppk`, directly and
  through a jump host with its own key; no key or script left.
  Not verified automatically: the single Terminal window (needs Terminal.app on screen) and the
  passphrase dialog of Open Terminal.

### Release v0.5.2 (2026-12-19)
Same pipeline as 0.5.1 (workflows started by hand on `main`, then the tag).
- CI on `main` and again on the tag (native runners): Linux x86-64 unit 4/4, `e2e-ssh.sh` ALL OK,
  `e2e-features.sh` **567/567** (section `terminal` included); aarch64 unit + `e2e-ssh.sh` + AppImage;
  the macOS universal build: success.
- macOS: CI bundle (0.5.2, x86_64 + arm64) signed + notarized with `release-macos.sh 0.5.2`
  (notary: Accepted; stapled). Signed app: `e2e-ssh.sh` ALL OK natively and under Rosetta
  (`E2E_QPA=native`). The zip downloaded back from GitHub: identical to the signed one, 0.5.2,
  `spctl` accepted (Notarized Developer ID), ticket validated, `codesign --verify --deep --strict` OK.
- Website (`gh-pages`): version strings.
- Not done for this release: the published AppImages run outside CI; Open Terminal on screen with
  the signed app (single window, passphrase dialog).

## 0.6.0 — host keys, Connecting window, automatic reconnect, external editors (2026-12-19)
**The server's host key was never verified** before this version (security fix), implemented
following WinSCP's own code.
- **Host keys** (`native/core/UnixHostKeys.cpp`): `retrieve_host_key` / `store_host_key` on the
  engine's storage (`[SshHostKeys]`, PuTTY's value names - the INI lines WinSCP writes). The old
  in-memory table in `uxstore.c` returned "found" / "not found" the wrong way round and the bridge
  only asked about *changed* keys, so unknown keys were accepted silently. Now: unknown key ->
  WinSCP's question (Accept / Connect Once / Cancel); another key -> "Potential security breach"
  (Update / Add / Connect Once / Cancel, Cancel by default); nobody to ask -> refused. FTPS
  certificates: Yes / No (once) / Cancel. Parallel transfer connections and reconnects use the
  fingerprint the session verified (`FillSessionDataForCode` -> `SessionData->HostKey`) and never ask.
- **Engine questions** (`engine::ServerQuery`, `askQuery` in `uicommon.h`): the engine's buttons
  with its aliases, timed questions with a countdown on the default button, questions answered by
  the engine's timer (data arrives again). On a worker thread a timed question is answered as an
  untouched WinSCP dialog would (timeout answer), reconnecting for at most "Keep reconnecting for"
  (2 min when unlimited, unattended).
- **Connecting window** (`connectwindow.h`): the engine's steps, elapsed time, Cancel (aborts the
  connection from the GUI pump, as WinSCP's `CheckCancel`). **GUI pump**: `::ProcessGUI()` serves
  Qt events while the engine waits on the UI thread; engine calls from inside it are logged as
  `REENTRANT` (tests check none) and the UI defers work with `afterEngine`.
- **Automatic reconnect**: WinSCP's error with "Reconnect" pressed after a countdown, repeated while
  within "Keep reconnecting for"; `engine::idle()` (`TTerminal::Idle`: keepalives, noticing a closed
  connection) from a 1 s timer; a lost background tab gets a warning icon and reconnects when
  opened. Preferences > **Endurance** (during transfer 5 s, while idle 9 s, stalls 60 s, keep
  reconnecting for Unlimited); Advanced Site Settings > Connection: **server response timeout**
  (15 s) and **keepalives** (SSH off / null packets / dummy commands; FTP off / dummy / + listing).
  Max parallel transfers 1-9 as in WinSCP.
- **Preferences > Editors** (`externaleditor.h`, a user's request): WinSCP's editor list - internal
  editor, external editor (command line; `!.!` is the file, appended when missing; a macOS `.app`
  is started with `open -a`), associated application - each with a file mask; F4 opens a file in
  the first editor whose mask matches. A remote file goes to a watched temporary copy that is
  uploaded on every save (as F3 already did). Add / Edit Editor dialog with WinSCP's labels.
- Linux: `<algorithm>` in `WcsCompat.h` (GCC 15); the AppImage's AppRun no longer adds an empty
  `LD_LIBRARY_PATH` entry and saves the original variables, which the app restores at start
  (`launcherenv.h`) so a terminal / editor / browser it opens does not load the bundle's libraries.
- Fixed on the way: labels showing a literal "&" (UTF-8 encoding, Keep up to date, free space path);
  "Connecting..." left in the status bar; the "**...**" markup in error texts.
- Tests: `e2e/switchfwd.py` (a forwarder whose server the test switches, drops or hangs). New
  `e2e-features.sh` sections `hostkey` (22 checks), `endurance` (16) and `editors` (9), `panels`
  reconnect checks updated; `logic_test.cpp` checks `launcherenv` and the editor list (masks,
  command splitting, `!.!`, `.app`). bridge CLI: `noquery=1`, `timeout=`, `ping=`;
  app UI-test commands `endurance`, `pumpcount`, `tabs` reports lost tabs.
- Verified (commit `5e19c10cd`, 2026-12-19):

  | Platform | unit | `e2e-ssh.sh` | `e2e-features.sh` |
  |---|---|---|---|
  | macOS arm64 | 4/4 | ALL OK | 613/613 |
  | macOS x86-64 (Rosetta, universal build) | 4/4 | ALL OK (staged bundle, `E2E_QPA=native`) | 604/604 before the editor list; then `editors agent security editor hostkey` 129/129 |
  | Linux arm64 (Docker) | 4/4 | ALL OK | 611 + 2 skipped (no `docker exec`) |
  | Linux amd64 (Docker, emulated) | 4/4 | ALL OK | 611 + 2 skipped (no `docker exec`) |
  | Linux x86-64 (CI, native) | 4/4 | ALL OK | 613/613 (on `main` and on the tag) |

### Release v0.6.0 (2026-12-19)
Same pipeline as 0.5.2 (workflows started by hand on `main`, then the tag).
- macOS: CI bundle (0.6.0, x86_64 + arm64) signed + notarized with `release-macos.sh 0.6.0`
  (notary: Accepted; stapled). Signed app: `e2e-ssh.sh` ALL OK natively and under Rosetta. The zip
  downloaded back from GitHub: identical to the signed one, 0.6.0, `spctl` accepted (Notarized
  Developer ID), ticket validated, `codesign --verify --deep --strict` OK.
- Linux: AppImages attached by the tag's CI (x86-64: unit, `e2e-ssh`, features 613/613). The
  published aarch64 AppImage run under Xvfb in Docker: starts, editor list / Endurance answer, an
  external editor is started with the user's own `LD_LIBRARY_PATH` (bundle variables restored).
- Website (`gh-pages`): version strings.
- Not verified automatically: a real BBEdit / `open -a` on screen; the Connecting window and the
  Reconnect countdown on a real display (rendered offscreen only).

## Silent defaults, round two - four bugs reproduced and fixed (2026-12-20)
A hunt for the class of 0.6.0's host-key bug: a stub or a default "yes" that hides a missing
decision. Each was reproduced first (the reproduction is now a regression check), then fixed.
See LEARNINGS §25.
- **Rename / Move To / Duplicate onto an existing name replaced it without asking** (data loss,
  present since rename existed). The engine asks "File 'x' already exists. Overwrite?" - for a
  directory "All files in the target directory will be deleted!" - and the bridge answered Yes.
  Questions on the user's thread now go to the user (WinSCP's message, its buttons); No keeps the
  target and the operation is reported as not done. The **local** panel's rename (`rename(2)`)
  replaced an existing file too; it now refuses, as on Windows.
- **FTPS: every certificate was "not known"**, Let's Encrypt included (confirmed against
  test.rebex.net). `WindowsValidateCertificate` was a stub returning false and FileZilla's OpenSSL
  had no CAs. Now FTPS loads the system's CA bundle (`native/core/SystemCertificates.cpp`:
  `$SSL_CERT_FILE`, OpenSSL's default, the distributions' bundles) and the "Windows store" check
  is real: SecTrust on macOS (keychain roots, e.g. a company CA), OpenSSL's store elsewhere. Host
  name mismatch, self-signed and unknown CAs are still asked about. Found on the way: neon crashed
  on any http:// session when a CertificateStorage is configured (guarded fix, upstream has it too).
- **Diagnostics log in the shared `/tmp`** (0644, followed a planted link): now
  `~/Library/Logs/FreeSCP` / `$XDG_STATE_HOME/freescp`, 0700 / 0600, `O_NOFOLLOW`, rotated at 10 MB;
  the protocol log (`WINSCP_SESSIONLOG`) goes there too. `FREESCP_LOG_DIR` overrides (tests).
- **Linux: settings file 0644** with the saved sites' passwords (no master password): created
  0600 in a 0700 directory.
- **A timed question that ran out answered with its button, not its timeout response** (since
  0.6.0): WinSCP returns `TimeoutResponse` (ConsoleRunner / `InitiateDialogTimeout`). For "Host is
  not communicating" that is the timeout error; we gave Abort, read as "Terminated by user". Both
  the dialog's countdown (`askQuery` returns -3) and the unattended path now give `TimeoutResponse`.
- Tests: test server `freescp-e2e-ftpsca` (certificate from a test CA); `e2e-features.sh`: hostkey
  +3, ops +5, panels +3 (app UI-test command `rename|<side>|<name>`), security +6; unit test
  `test_syscerts` (5 in ctest). `e2e-adversarial.sh` had not been run for 0.6.0: six checks still
  expected an error where WinSCP's automatic reconnect now completes the upload (checked against a
  build of 0.6.0: same six failures) - they now check the reconnected upload byte for byte, and a
  frozen server with a finite "keep reconnecting for" (bridge CLI `reopen=<ms>`). Test harness
  fixes: `linux-docker.sh build` reported a failed build as passed (pipe status) and did not
  forward port 2122; `e2e-ssh.sh` used the user's own host-key cache (a key from an older test
  server was - rightly - refused as changed); the recent-directories check assumed `/tmp/freescp-e2e`.
- Verified (working tree on top of `2a19fd972`, 2026-12-20):

  | Platform | unit | `e2e-ssh.sh` | `e2e-features.sh` | `e2e-adversarial.sh` |
  |---|---|---|---|---|
  | macOS arm64 | 5/5 | ALL OK | 630/630 | ALL OK |
  | Linux arm64 (Docker) | 5/5 | ALL OK | 628 + 2 skipped (no `docker exec`) | not run |

  Not run this round: macOS x86-64 (Rosetta), Linux amd64, the signed release bundle.

### macOS Keychain keeps the saved passwords by default, one item per site (2026-12-20)
Without a master password the passwords of saved sites (also proxy and tunnel passwords) were
stored as typed - below WinSCP, which at least obfuscates them. Now, on macOS, each password is a
**keychain item of its own** (as Cyberduck / Transmit): generic password, service `FreeSCP` /
`FreeSCP proxy` / `FreeSCP tunnel`, account = the site's name, shown in Keychain Access as
"FreeSCP: <site> (user@host)". The settings keep only the marker `keychain:`. (A first version kept
one random key in the keychain and the passwords encrypted in the settings; replaced before release,
for transparency: the user sees, changes and deletes each password in Keychain Access.)
- **Site lifecycle**: save writes / updates the items (a cleared password deletes its item); rename
  moves them (saved under the new name, then the old site and its items deleted); delete deletes them.
- **Migration**: at start, passwords stored as typed go into the keychain (all or nothing).
- **Never falls back to plain text**: a keychain that cannot be read gives no password (one message
  per run; the form filled without it is saved without deleting the item; a rename that would have
  to move an unreadable item is refused); a password that cannot be written is not saved and the
  site is not saved. An item deleted in Keychain Access: that site has no password, the others keep theirs.
- **Master password** stays as the alternative: setting one moves every password into the settings,
  encrypted, and deletes the items; removing it moves them back into the keychain.
- Preferences > Security: "Keep saved passwords in the macOS Keychain" (default on). Turning it off
  moves them back into the settings as typed. Linux unchanged (file 0600); libsecret later.
- Code: `native/ui-qt/keychain.{h,cpp}` (Security framework; `FREESCP_KEYCHAIN=off|default|<file>`;
  scripted runs never show a keychain dialog and never use the user's keychain unless told to),
  `secrets.cpp` (stored forms plain / `enc:` / `keychain:`, `recodeAll` moves between them),
  `logindialog.cpp` (`saveSite` / `renameSite` / `deleteSite`). App UI-test commands `keychain`,
  `renamesite`, `deletesite`.
- Tests: `e2e-features.sh` section **keychain** (23 checks, macOS) in a throw-away keychain file,
  taken out of the user's search list again and deleted; the last checks verify the user's keychains
  were not touched. Checked by hand against the real login keychain with an isolated settings store
  (saved, read back with no prompt, renamed, deleted - no item left).
- **Signed smoke test** (Developer ID, hardened runtime, not notarized - notarization does not
  change the keychain's access check), isolated settings store, the real login keychain:
  0.6.0 (installed, signed) saved a site as typed -> build A, started as a normal app, moved both
  passwords into the keychain at start without a question -> A reads them -> **build B (same
  signature, other version, other CDHash = an update) reads them without a question**. Control: the
  unsigned dev build is refused (it would have been asked) - the probe runs with the keychain's
  dialogs off, so "would ask" shows as an error instead of a dialog. Items deleted afterwards.
- Unsigned dev builds: macOS asks once per item after each rebuild ("Always Allow").
- **Release notes**: going back to 0.6.0 after this version shows the sites without their passwords
  (0.6.0 does not know the `keychain:` marker: the login fails, the passwords stay in the keychain).
- Verified, with the keychain and the silent-defaults fixes above (working tree on `2a19fd972`, 2026-12-20):

  | Platform | unit | `e2e-ssh.sh` | `e2e-features.sh` |
  |---|---|---|---|
  | macOS arm64 | 5/5 | ALL OK | 648/648 (keychain section: 18, first design) |
  | macOS x86-64 (Rosetta, universal build) | 5/5 | ALL OK | 648/648 (same) |
  | Linux arm64 (Docker) | 5/5 | ALL OK | 628 + 3 skipped (2 no `docker exec`, keychain: macOS only) |
  | Linux amd64 (Docker, emulated) | 5/5 | ALL OK | 628 + 3 skipped (same) |

  `e2e-adversarial.sh` ALL OK on macOS arm64 (before the keychain, which it does not touch).
  Not run: the signed release bundle (its keychain access list follows the Developer ID signature).
- Verified, final (per-site keychain items; working tree on `2a19fd972`, 2026-12-21):

  | Platform | unit | `e2e-ssh.sh` | `e2e-features.sh` | `e2e-adversarial.sh` |
  |---|---|---|---|---|
  | macOS arm64 | 5/5 | ALL OK | 653/653 | 84/84 |
  | macOS x86-64 (Rosetta, universal build) | 5/5 | ALL OK | 653/653 | - |
  | Linux arm64 (Docker) | 5/5 | ALL OK | 628 + 3 skipped (2 no `docker exec`, keychain: macOS only) | - |
  | Linux amd64 (Docker, emulated) | 5/5 | ALL OK | 628 + 3 skipped (same) | - |

  Then the "access was not allowed" message text: `security keychain review conn` 81/81 on macOS arm64.

### Release v0.7.0 (2026-12-21)
Same pipeline as 0.6.0 (workflows started by hand on `main`, then the tag).
- CI on `main` and on the tag: macOS universal bundle; Linux x86-64 unit 5/5, `e2e-ssh` ALL OK,
  features 630 + 1 skipped (keychain: macOS only); aarch64 unit + `e2e-ssh`; AppImages attached.
- macOS: CI bundle (0.7.0, x86_64 + arm64) signed + notarized with `release-macos.sh 0.7.0`
  (notary: Accepted; stapled). Signed app: `e2e-ssh.sh` ALL OK natively and under Rosetta. The zip
  downloaded back from GitHub: identical to the signed one, 0.7.0, `spctl` accepted (Notarized
  Developer ID), ticket validated, `codesign --verify --deep --strict` OK.
- Keychain across updates: checked before the release with two Developer ID builds (see the
  keychain section above); the 0.6.0 -> 0.7.0 migration with the installed 0.6.0.
- Release notes say: going back to 0.6.0 shows the sites without their passwords.
- Website (`gh-pages`): version strings.

## Fork dialogs (FSC-187, FSC-188)
The About dialog reports the fork version, numeric build and source revision separately
from the upstream base. See [login controls and test coverage](LOGIN-CONTROLS.md) for
the selection-specific property pages and persistent splitter.

## Command line (FSC-178)
[Headless information and profile checks](CLI.md) run before GUI initialization.

## Scripted transfers (FSC-179)
[Upload and download](CLI.md#upload-and-download) support preview and explicit unattended execution.

## Headless synchronization (FSC-180)
[Saved pairs](CLI.md#synchronize-a-saved-pair) support read-only comparison and execution bound to a reviewed plan.

## Background schedules (FSC-181)
[Optional user service](CLI.md#scheduled-runs-without-a-window) with per-profile grants and shared slot claims.

## Automated tasks (FSC-182)
[Run history and schedule controls](CLI.md#automated-tasks) are available under Commands.

## Webhooks (FSC-183)
[Optional HTTPS notifications](CLI.md#https-webhooks) report delivery independently of job state.

## Notification rules (FSC-184)
[Per-profile automation alerts](CLI.md#notification-rules) combine matching channels once per event.

## Linux desktop (FSC-185)
Install with CMake into a prefix on PATH and XDG_DATA_DIRS (e.g. /usr/local).
The desktop entry offers Open With for folders and local files without setting defaults.
A single folder opens locally. Files require upload confirmation. The first window on
the session bus receives subsequent selections. Remove only the three entries from
the install manifest for this target. User settings and MIME defaults are separate.
The AppImage uses the same entry. The offline test in tests/desktop-linux.sh
uses GNOME GMenu, KDE KService, a temporary bus and separate offscreen profiles.

## Portable profiles (FSC-186)
[Explicit portable startup](CLI.md#portable-profiles) isolates settings and local state.
The offscreen portable test covers two stores, relocation and return to the default store.

## Fork updates (FSC-190)
[Update package contract and rollback](UPDATES.md) replace the former upstream check.
Automatic installation needs separate consent and a build-time public verification key.

## Update channels (FSC-191)
[Stable, Beta and Dev](UPDATES.md#channels-and-build-numbers) share a catalog.
The installed build and the selected channel are separate.

## First LAN login on macOS (FSC-287)
[Local network permission wait and isolated reproduction](LAN-ACCESS.md).

## Local starter (FSC-289)
[Setup and migration](GITHUB-APP.md#stable-sidebar-launcher). Isolated macOS trials
with signed fixtures covered two link changes, older versions, equal and newer
builds, normal quit cancellation, changed targets and invalid signatures.
The accepted Sidebar 2.3.2 pin test covered builds 100, 200 and 300 and
a Sidebar restart. The subsequent URL comparison fix was checked separately
in an isolated guest with both spellings of the app directory URL.

## Version history (FSC-192)
[Offline notes and compatible intervening builds](UPDATES.md#version-history).

## Local diagnostic package (FSC-193)

Options → Diagnostic package previews the exact UTF-8 text saved in a chosen
directory. Version, build, OS and architecture are always included. Runtime
versions and logging level are selectable. Recent events are opt-in. Only
complete, recognized event categories from the last 16 KiB of the current
session log are included. Timestamps, free text, file paths and site settings
are omitted. The package uses a generated neutral name and an atomic save
without a direct write fallback. There is no upload step.

### FSC-194 — Optional crash reports

Help → Crash reports controls local capture per profile. It is disabled by default.
When enabled, the application prepares a private file with the release and build in
its name. A fatal SIGABRT, SIGBUS, SIGILL or SIGSEGV can leave a one-byte marker.
There is no stack dump. Empty files after a forced exit are ignored. System crash
reporting is independent. The next interactive launch previews the newest valid
report with the current OS family, architecture and Qt version. Closing keeps it.
Saving a copy or discarding the original works without a destination. Disabling
capture stops new records. Existing reports remain available in Help.

The optional recipient must be an HTTPS URL without credentials, query or fragment.
Confirmation shows the encoded recipient and exact plain-text body. Only a 2xx
response removes the marker. No redirect following or scheduled retries. A timeout
can occur after delivery, so a manual retry could duplicate a report.

Run CTest crashreports and diagnostic offscreen. Run tests/crashreports.py with
the test_sync_ui executable for the additional temporary loopback TLS receiver
(OpenSSL required). The test build accepts only loopback for this operation.

### FSC-195 — Keyboard and assistive technology

Tab switches file lists in two-pane mode. Shift+Tab leaves a list for the
preceding controls. The directory history, navigation tools and path segments
participate in tab order. Space activates a segment or opens the hidden path
menu. The current segment opens the path editor. Escape cancels editing.
The focus indicator has a black and a white edge. Selection totals are the
table description. Storage share includes a numeric percentage or an explicit
stale/incomplete status. Queue labels expose the translated state separately
from the persisted state code.

The offscreen accessibility CTest exercises German and English with enlarged
type and contrasting palettes. It opens a synthetic saved profile without
connecting, checks password protection, switches panes, enters a local folder,
starts F5 copy and skips an existing file via keyboard. It checks the focus
indicator, restored focus, queue cells, tab state and directory buttons.
Separate native probes in disposable guests verified the enabled file table
and its translated name through macOS AX and Linux AT-SPI. These probes cover
the platform bridge, not speech output. Both macOS launches quit normally.

### FSC-202 — Context commands

See the [action inventory and test matrix](CONTEXT-MENUS.md). The offscreen
accessibility test includes both translated menus, changed and cleared
shortcuts, preserved multiple selections, failed jobs and Escape. Loopback
integration suites cover file clipboard operations, FTP session tabs and
SFTP/FTP server copies and moves.

### FSC-196 — Large lists

The file table now creates presentation cells on demand with a 2048-cell
cache, sorts indices, batches selection ranges and caches directory totals.
Selection follows surviving names within the same listing. A superseded
listing cannot overwrite a newer navigation. Completed queue rows are
cleared in contiguous groups. See the [load benchmark](LARGE-LISTS.md).

### FSC-198 — Embedded user guide

Help → User guide opens the versioned English or German guide embedded in
the executable. Login, copy/move, queue, synchronization and automated tasks
link directly into it. F1 keeps the configurable About command. The viewer
uses plain chapter data with local anchors and never opens external links.

Run tests/handbook.py with the installed binary. It verifies both languages,
search, links, back navigation, missing-topic fallback and the command examples
against the packaged CLI. On macOS point QT_QPA_PLATFORM_PLUGIN_PATH at the
matching Qt SDK platforms folder when the bundle contains only Cocoa. The
Linux package check runs in an offline container without the source tree.

### FSC-203 — Search connections, commands and settings

The Commands menu opens a grouped keyboard search. The default is Command+K
on macOS and Ctrl+K on Linux when available. A prior assignment wins.
Search indexes only site and folder names, registered main-window command
labels and a static list of preference fields. It never opens a connection
or reads a profile password to filter results. Enter checks lock state and
availability again. Commands reuse the registered action and its existing
confirmation flow. A changed selection cancels dispatch. Settings jump to
the actual control. Escape restores focus without executing the result.

The quicksearch CTest runs in English and German. The optional SFTP path
in tests/quicksearch.py --sftp uses a temporary server. Tests include
colliding labels, hidden private data, a lock while the search is open,
disabled commands, conflicting shortcuts and cancellation of a rename.

### FSC-204 — Quick filter
Shift+Tab from the list reaches a per-tab substring filter. Escape clears it. Counts, masks, hidden entries, selection and navigation are exercised by tests/panels.py on local and SFTP listings, including a server audit during typing.

### FSC-206 — Favorites
The list toggles a single target. Folders reuse directory bookmarks. File favorites in the Bookmarks menu only select a file. Remote files require the saved profile. tests/bookmarks.py exercises separate SFTP endpoints, local paths, restart, removal and stale or filtered targets.

### FSC-210 — Synchronized browsing
The pause banner records the expected destination and offers retry, stop or confirmed creation after rechecking the parent. tests/panels.py drives both directions, refusal, nested return, file collisions and SFTP permission errors.

### FSC-211 — Directory completion
The path editor reuses the loaded listing or requests one level after a short pause. Arrows choose, Tab replaces the segment, Enter visits and Escape dismisses before cancelling. tests/bookmarks.py covers Unicode, whitespace, delayed SFTP, superseded edits and denied access.

### FSC-212 — Breadcrumb transfers
Drag an internal selection onto a labelled segment (including root) to copy, or hold Shift to move. The outlined segment and tooltip identify the destination. The dialog locks that path. Listing changes invalidate the drop. Server pairs reuse the verified relay and normal deletion rules.
Offscreen tests/servercopy.py drives simulated Qt events for local cancellation and copy, root uploads with multiple files and a move between two SFTP endpoints. tests/servermove.py checks interrupted and changed transfers. This covers internal drops, not native Finder integration.
The navigation group passed all 42 non-sync CTests on macOS plus focused Linux regression tests.

### FSC-205 — Saved search and list criteria
The Find dialog stores masks, size ranges and units, date ranges and type. Loading keeps the current target, clears the content query and waits for Start. Filter saves both mask and partial name. tests/search.py checks create, explicit update, rename, collision handling, removal and repeat results across two processes including the SFTP content warning.

### FSC-207 — Recent files and folders
Files lists up to 30 distinct successful opens and directory visits. Remote entries require the matching profile and endpoint fingerprint. Selecting a recent file locates it without launching. Recording, forgetting and clearing are independent of bookmarks and navigation. tests/bookmarks.py uses a stub opener and disposable SFTP profiles across restarts.

### FSC-208 — Return selection
Per-tab navigation keeps marked names and the focused row in memory, scoped by listing owner and path. tests/panels.py exercises back, forward, parent, tab isolation, changed sorting, deletion, empty selection and masks. Explicit selections override restored rows.

### FSC-213 — Saved folder views
Use the header menu to save a view for this folder. Subsequent column changes stay scoped to that path and connection until the general view is restored. The persisted settings contain column identifiers, widths, order, visibility and sort only. tests/panels.py checks local and SFTP folders, second server, restart, usage column without a scan and restoring general defaults. The group also passed 42 macOS CTests and four Linux smoke tests.

### FSC-209 — Scroll anchors
Restore the first visible name per listing or use its former position when missing. Restore synchronously after automatic selection so later user movement wins. tests/panels.py exercises 250-row local and SFTP directories with tab changes, insertion, deletion, masks and explicit targets.

### FSC-219 — File color labels
The context menu adds five named colors and removal. The name column exposes accessible text and a bordered marker, independent of links and storage bars. Only successful operations relocate or remove mappings. tests/panels.py checks local and independent SFTP endpoints, light and dark selected rows, restart, sort, filtering, rename, copy, move and recreation after deletion.

### FSC-215 — Undo file actions
Files offers a separate session-only preview for the last recorded operation. Rename (including batches), moves to a free path on the same filesystem and server trash use exclusive rename on undo. A collision or changed snapshot leaves the path alone. Retry skips completed steps. Permanent deletion has no inverse.

Local snapshots use device, inode, mode, change time and modified time. SFTP verification is opt-in per active session because it reads file bytes into a streaming digest after changes and again before undo. SFTP provides no portable inode identity. An identical replacement with identical observable metadata cannot be distinguished. Unsupported sessions, links, inaccessible or incomplete snapshots, over 256 entries or 32 levels and SFTP trees over 16 MiB per item are excluded. Verification and rename are separate operations, so avoid concurrent writers. No fallback copy or deletion is attempted.

tests/trash.py exercises disposable local and SFTP trees, a second session to the same server, permission denial, batch rename, conflict with partial success, retry, equal-length changes with restored timestamps, cancellation and trash receipts. tests/panels.py exercises the normal file actions with verification off.

### FSC-216 — File operation history
Files → File operations groups results by action with endpoint, path, timestamp and filters. The latest supported group can open the guarded undo preview. A completed transfer links by its history ID when transfer history is enabled. Clearing either log leaves the other alone. The file log is session-only by default (500 entries, adjustable 1–5000). Local retention stores redacted paths and operation metadata, never undo authority.
tests/history.py has a distinct transfer-history-test command and a dedicated operationhistory CTest. It checks grouping, retention, redaction, filters and exact transfer navigation across two launches. tests/trash.py exercises two SFTP sessions plus local changes and rollback from history.

## Active macOS window title (FSC-290)

The main window uses the full active tab label followed by “ — FreeSCP”.
With no tab it uses “FreeSCP”. Changing the title of an inactive tab leaves
the window title unchanged. No other connection fields or paths are appended.
The application name and launcher remain unchanged. A custom tab name can
be visible to other applications that list windows.

The rename and reopen tests compare the main window title offscreen. On
the Cocoa platform in a disposable macOS guest they also read the title of
the underlying NSWindow. The Sidebar 2.3.1 window list was not verified
because the guest lacked a valid license.

## macOS Trash (FSC-217)

Regular local Delete, F8 and the file menus use the macOS Trash. The Files
and context menus offer a separate permanent command that always prompts.
A trash error leaves the affected entry in place. Operation history records
each outcome and the returned destination. FreeSCP can undo the last group
during the same session for verified items with an unoccupied original path.
The existing snapshot limits apply. Links are moved as links, never followed
for undo. Restore these or unverifiable items manually in Finder.

In a disposable macOS guest, run the offscreen test_sync_ui command
`local-trash-test` with SYNC_ROOT=/Users/admin/fsc217 (fresh folder with
.sync-test) and FREESCP_KEYCHAIN=off. Other test profiles use a simulated
trash. The guest verified both FreeSCP restore and Finder restore. Finder
disabled **Put Back** in this test. Selecting the file in Trash, copying
and using **Move Item Here** in the original folder restored the exact
contents and removed the Trash entry. No Finder settings are changed.

## SFTP trash retention (FSC-218)

Automatic cleanup is off by default. In Server trash, save an existing folder
on the active saved SFTP profile, inspect the age preview and choose a number
of full 24-hour periods. Enabling or changing the rule requires confirmation.
The age preview includes unverified receipts, which cleanup skips. Only moves
made with verification enabled receive content evidence. Changing the configured
folder clears the policy and its evidence. Disabling stops scheduled cleanup.

An active session is checked at most hourly while visible and idle, or on
request with the saved rule. No connection is opened for cleanup. The local
clock at successful move defines the start. Verification reads at most 16 MiB
per root item per pass into a streaming digest and covers at most 256 entries
and 32 levels. It rejects links, incomplete listings, incomplete timestamps,
changed trees and missing evidence. Unknown files in the bin stay untouched.
The operation history records results, skips and failures.

As with undo, SFTP has no portable identity for an identical replacement.
Verification and removal are separate operations. Use a private trash
directory with no concurrent writers. Entries are removed children first
without recursive deletion, so new children prevent removal of their parent.
A failure can leave a partially removed tree. Inspect it manually.

## Local item notes (FSC-220)

Open Properties on one file or directory, then Local note. OK saves
the plain text in local profile settings and Cancel discards edits.
Remove note clears the draft. Do not put credentials here. Portable
profiles also carry their settings when moved. A yellow note indicator
and accessible label show that a note exists without revealing the text.

The same path and profile rules as color labels apply. Renames and
same-scope moves carry annotations, including descendants. Copies do
not inherit them. Confirmed deletion clears them. Changes made outside
FreeSCP cannot be tracked. Notes are separate from file attributes and
are excluded from transfers, session logging and diagnostic exports.

## Protected directories (FSC-221)

Files → Protected directories manages absolute local paths or absolute
server paths across **all** connections in the current FreeSCP settings.
A rule protects the directory and direct entries. Include subdirectories
extends it to every depth. Removing protection requires confirmation.
FreeSCP also blocks operations on ancestors that could move or remove
the protected path. A panel label indicates protected directories.
Names are compared by components with case folding and Unicode normalization.
Changing the rule affects future execution, including existing queue items,
CLI sync and scheduled runs. It cannot recall a write already in progress.

With rules on the relevant side, ambiguous targets, traversal, link
components and unchecked recursive merges into existing target directories
are refused. Use a new directory for a whole-tree transfer. Server rules
use the active session to inspect components, so detached transfers are
disabled while such rules exist. These are application checks. They do not
change server permissions, stop external programs, control arbitrary shell
commands or prevent a concurrent writer from exchanging a checked path.

### FSC-222 — Production profiles

Select a saved site in Login and toggle **Production** in the actions menu.
The tree, tab, remote panel and message boxes identify production sessions.
Use the remote panel button to grant writes for ten minutes to the displayed
host, user and session, or lock immediately. Directory rules still apply.
Loss of connection, reconnect, close and screen lock revoke access. Scheduled
sync cannot borrow a grant. Detached transfers and automatic trash cleanup
are disabled on these profiles. Integrated terminal starts and arbitrary
server commands require a grant. An existing shell, an external program or
an operation already dispatched to the server cannot be recalled. The flag
belongs to the saved site ID. Direct connections and independently created
profiles for the same host do not share it.

The offscreen panels suite uses two disposable SFTP roots, equal tab titles,
a duplicated session, a simulated clock offset and screen lock callback,
an actual reconnect and a second process with the saved profiles.

### FSC-223 — Review large deletions

Preferences sets the inclusive item count and known size in MiB for an
additional confirmation (defaults 100 entries or 1024 MiB). The scan counts
folders and links once, without descending into links. A partial listing
also requires review. The details include paths and session IDs (0 local).
Changes to the selection invalidate the action. After approval the listing
is checked again. This is a scope check, not an atomic filesystem snapshot.
Concurrent writes and inaccessible contents cannot be fully detected.

Direct deletion, moving to trash, purging tracked items and interactive
synchronization share the limits. Unattended cleanup and mirror actions
skip a batch requiring confirmation. CLI sync reports
`deletion-review-required` even with explicit delete permission. A write
lock takes precedence. Tests cover threshold boundaries, a changed tree
and selection, incomplete permissions, SFTP links, cleanup and CLI sync.

### FSC-224 — Batch property changes

For a selection or directory, choose **Properties → Batch rules…**. Set
and clear disjoint octal masks separately for files and directories.
Blank fields preserve each item's values. Ownership controls require
server capability. Select recursion explicitly. The regular multi-item
and recursive property changes also show a per-path preview before Apply.

The preview reuses the deletion inventory, keeps links and protected paths
out of the write set and visits children before parents. The operation
rechecks state before each write. The server may still refuse a change or
modify a path concurrently. Cancellation takes effect between items.
The operation history records each outcome. A retry shows a new preview
for failed or interrupted rows only. Completed changes are retained.

Offscreen file operations tests cover local and SFTP masks, times, virtual
SFTP identities, denied updates, changed state, exclusions, unchecked
rows and a separately approved retry.

### FSC-225 — Parallel FTP and FTPS queue transfers

Independent queue copies use one private terminal per active job, retaining
the original profile, port, TLS mode, trust and full paths. FileZilla pump
threads inherit their own connection lock. Pausing a job only fences that
socket pump. Global and per-server active limits continue to apply. Two
parallel jobs can use two data sessions in addition to the browser login.
A rejected worker login disables extra logins for the rest of that tab.
The queue reuses an available session or the original connection serially.
There is no downgrade to plaintext. Verified FTP REST of a partial file
still uses the original connection exclusively.

Run `tests/ftpparallel.py <test_sync_ui>` with pyftpdlib and pyOpenSSL.
It measures payload intervals on loopback FTP and explicit FTPS, compares
bytes for same-name transfers, checks pause, resume, cancellation, limits,
changed certificate and refused connections. `tests/ftprestart.py` covers
the separate interrupted-file workflow.

### FSC-226 — Adaptive queue concurrency

The optional per-server control in Limits starts with one active job.
After three two-second saturated intervals with work waiting, it tries one
additional slot within manual limits. Three more samples must show a 15%
aggregate throughput increase to keep it. A flat trial or two overload
responses within 30 seconds lower the limit and impose a 30-second cooldown.
This controls admissions only. Paused jobs and priorities still use the
ordinary dispatcher. Disable to restore manual limits. The queue shows
the server key, active ceiling and reason. The limits driver covers the
clock model, two loopback servers, runtime reductions, pause and restart.

### FSC-227 — Optional content verification

Transfer presets and individual copies can request SHA-256 verification
for regular files. A preset requirement remains in force. Use individual
files rather than a recursive folder job. The queue reserves the foreground
session during checked jobs, prefers native server hashes and asks before
each additional full remote read. Converted files require the expected
output bytes, including LF and CRLF conversion according to the session.
FTP text conversion cannot be predicted reliably and remains unverified.
The check compares the two endpoints of a server relay directly.

A mismatch, a cancelled check or an unavailable proof leaves a move source
in place. Server moves retain their mandatory verification. The operation
column and transfer history show the check result. Use **Verify again
without copying** on a retained row to compare current contents without
rewriting the target or removing the source. The original sessions must
still exist. Tests use isolated SFTP fixtures, timestamp-preserving
single-byte edits, consent refusal, text and binary transfers and a relay.

### FSC-228 — Scheduled bandwidth limits

Choose **Limits → Bandwidth schedules**. Select local weekdays, start
(inclusive), end (exclusive) and a positive rate in KiB/s. Leaving the
connection box clear applies the window globally. Connection windows
require a saved site. Overnight windows belong to the starting weekday.
The smallest active cap applies together with the manual job, site and
global budgets. Disable by clearing the check beside a window, or remove
it. Confirm the schedule and the enclosing limits dialog to save.

The queue displays active names and the next change. Re-evaluation every
two seconds and at dispatch uses local civil time, including repeated
hours and wake from sleep, without opening sessions or submitting jobs.
The limits test with `--rates --windows` measures live SFTP traffic and
checks restart, overlapping windows, week boundaries and DST.

### FSC-229 — Queue statistics

**Transfer statistics** plots upload (solid) and download (dashed) from
existing absolute progress counters. Select a session number or all
connections. The chart and the text legend use the same rolling period
(up to 120 complete seconds). Rates are MiB/s. The average covers elapsed
time, including pauses. Gaps have no interpolated value. Pauses and lost
connections are flagged in the legend for the displayed period.

Traffic includes retry bytes. Completed payload counts known successful
file sizes at completion. A server relay counts the two directions on
their respective sessions. Local copies are excluded. Samples are in
memory only. The limits driver exercises a simulated clock and compares
real queue totals to five one-MiB files across three SFTP sessions.

### FSC-230 — Queue time remaining

The queue samples absolute byte counters once per second. It waits for
three intervals and uses the median of the latest five. A gap over three
seconds, a pause or a new attempt restarts measurement. Active byte caps
also constrain the estimate. Waiting jobs use the observed per-stream
rate for their server, with slots reserved under global and server limits.
The calculation is approximate when the connection mix changes.

The queue lists exclusions for pauses, approvals, delayed retries and
unmeasured jobs. Without measurable work the time is unknown. An empty
queue clears the estimate. The limits driver checks serial and parallel
100 MiB jobs, sustained changes, isolated spikes, pauses and exclusions.

### FSC-231 — Scheduled queue items

Pause the queue before adding a transfer. Select one waiting item, open **Start at or after…** from its context menu and choose local date and time. Resume the queue and any individually paused item. Reopen the dialog to change or remove the time or start now. A global pause still applies. DST gaps and folds are rejected. The saved instant stays fixed across zone changes. After sleep or restart, the next dispatch checks the source snapshot, destination, write rules and conflicts. A restored remote job needs its matching connection. Interrupted jobs require review.

Closed-app copies require explicit service consent per item. The existing user timer can claim one eligible regular binary copy per tick, locally or via a saved SFTP profile usable without prompts. Normal permissions, trusted host and profile identity are required. No moves, folders, portable profiles, conversions, production profiles or optional content verification in this mode. A queue lock excludes concurrent execution. The service consumes the grant before I/O and publishes through a temporary file without replacement. Failures leave an interrupted job for review, including conflicts. Source identity uses size and modification time, so avoid concurrent edits. A hard stop can leave staged files.

Offscreen process checks in tests/timedqueue.py cover the clock, DST, editing, cancellation, immediate and delayed copies, later runnable work, restart, a loopback SFTP open log, and actual CLI ticks in an isolated profile with simulated service registration. The closed-app cases use local files, including changed source, conflicting target, pause and a new write lock. Also run tests/recovery.py and tests/scheduleagent.py with test_sync_ui.

### FSC-232 — S3 folder operations

Select a single prefix for Duplicate, Move To or Rename in one bucket. The native adapter shares the generated S3 engine and uses its authenticated request context. No Windows source changes. Paginated ListObjects with a trailing slash includes markers and descendants. The preview counts exact key collisions and blocks any overwrite. Cancel is the default. Large deletions need additional confirmation. Server-side CopyObject preserves the default metadata copy behavior. No download fallback. Single copies are limited to 5 GiB. HEAD checks require matching ETag, length, content type and exposed custom metadata. Changed ETags (including multipart or encryption changes) can prevent completion.

After verification, moving requires a fresh complete source inventory and another source and destination check. Deletes use If-Match, copies request If-None-Match. Use a compatible service and exclude concurrent writers. This is not a transaction. Providers may ignore conditions, and checks cannot detect identical replacements. Cancellation takes effect between requests. Per-object history records attempts. Retry in the current dialog retains successful steps, verifies prior destinations again and stops on an unexpected target. After closing, inspect partial results before starting a new operation.

Offscreen tests/s3prefix.py against a loopback proxy exercises the real bridge, preview cancellation, two-page listings, markers, a spaced key, sibling isolation, copy/move, conflict, cancellation, changed source and destination, integrity failure and retries after copy and delete errors. The proxy refuses object downloads and checks conditional headers. tests/s3.py covers profiles, endpoints and TLS.

### FSC-233 — S3 object details

Open Properties on one object, then **S3 object details**. HEAD, GetObjectTagging and paged ListObjectVersions are independent. Unavailable sections are labelled separately from empty results. No object download. Review the tag diff before saving. The client checks the tag set and current HEAD again, targets the specific version where available, sends only the tagging subresource and reads back the result. No ACL update is sent. A native build adapter captures the storage class and version ID headers and appends the encoded version to the signed CopyObject source. It fails the build on an unexpected vendor layout.

Restore requires an enabled versioned bucket, permission to read its versioning state, a live object with an identifiable current version, and a readable earlier non-null version up to 5 GiB. Delete markers are display-only. Confirming makes a new copy under the current key. Bucket defaults apply to the new ACL. The client verifies a distinct new version and compares the old content attributes. Avoid concurrent writers. These requests are not atomic, and unsupported conditional headers or changed ETags may leave a result requiring inspection. Reopen to refresh after writes.

Offscreen tests/s3object.py uses a private HTTP proxy with synthetic unversioned and versioned buckets. It checks empty and denied sections, cancellation, tag edits and deletion, refused writes, stale versions, paged history with a delete marker, and version-specific restore. Object GET and ACL changes are prohibited by the fixture. Also run tests/acl.py, tests/s3prefix.py and tests/s3.py.

### FSC-234 — Integrated terminal proxy routes

See PROXIES.md for prerequisites. tests/terminalproxy.py runs real OpenSSH
PTYs, an isolated SSH jump server and loopback SOCKS4, SOCKS5 and HTTP CONNECT
listeners. Checks include parallel tabs, exceptions, denied credentials,
offline proxy, changed host key, cleanup, secret-free arguments, screen and
logs, and continued SFTP operation. tests/panels.py checks the production
gate. Also run tests/terminal.py and tests/proxyroutes.py.

### FSC-235 — Server dashboard

Open Server dashboard in the session tab menu. The window follows the selected tab. A memory-only cache holds the latest resource snapshot and load sample for up to 64 immutable session IDs. Opening does not start SSH work. Refresh uses the existing read-only resource probe. Start live uses the existing load sampler. CPU usage needs two samples. Resource and load times are separate. Values older than two minutes (or dated in the future) are flagged. The overview shows the first filesystem. Click a row to expand details, including the full list of mounts. Closing stops sampling and ignores pending results. A started probe may finish in the background.

tests/resources.py with test_sync_ui runs against isolated shell and restricted SFTP fixtures. The driver covers reuse, explicit refresh, missing values, live metrics, disclosure, late replies, close and simulated session changes and disconnects. Optional DASH_SHOT captures the offscreen dashboard with synthetic values at 430 and 640 pixels.

### FSC-236 — Compare servers

The tab menu lists open remote sessions by immutable session number and endpoint.
Check the rows to refresh together or refresh the focused row. Filtering hides
rows without clearing checks. Activate a row to open its dashboard. Each
requested SSH probe independently samples CPU over a second, RAM and the
first reported filesystem. Failures retain dated prior readings. Offline and
locked sessions are skipped. Closing discards pending work and cancels probes
at the next checkpoint. A network call already in progress can finish.

tests/serverviews.py runs two disposable SSH containers with distinct free-space
fixtures and a restricted SFTP endpoint under the same display name. Offscreen
checks cover independent results, sorting, filtering, navigation, locked access,
a slow simulated reply and cancellation. tests/resources.py covers the dashboard.

### FSC-237 — Server processes

The tab menu opens a read-only Linux process table. A fixed ps request
asks for PID, user, state, average CPU percentage over the process lifetime,
RSS in KiB and comm. No arguments or environment. The list is limited to
visible processes and 8192 output lines. Select Start live to refresh at
five-second intervals. Switching tabs or closing stops the reader.
tests/serverviews.py with the processes argument checks a fixed ps fixture
on a private Linux SSH server, numeric order and filters, changing IDs,
manual and live refresh, stale results and restricted SFTP access.

### FSC-238 — Systemd service list

Open System services from the tab menu. The read-only SSH command requests
loaded service states and unit-file enablement separately. Unloaded files
are labelled unloaded in the inactive filter. Some files have no loaded
description. Switching sessions clears the table. Refresh reads the selected
server without installing tools or requesting elevated access. The probe
allows 15 seconds for a network response and captures up to 32768 lines.

For the optional arm64 fixture, build tests/systemguest with Docker under
the local tag freescp-system-guest:238. Run tests/serverviews.py with the
test_sync_ui path and services. A disposable Debian guest runs under QEMU
in a container without host mounts or privileged mode, with a restricted
guest network, one loopback SSH port and generated per-run credentials.
The client as test reads running, inactive, failed and disabled services.
Only the fixture control stops its own worker to simulate an external change.
Separate targets have no systemd or no shell.

### FSC-239 — Confirmed service actions

Select a single systemd service. Start, Stop and Restart bind the confirmation
to the active SSH session, account, name and displayed state. A fixed command
checks the canonical ID and state on a separate pinned connection. The client
checks the production lease again immediately before dispatch. No sudo, package
installation, enable or disable operation. Success requires a matching follow-up
state and unchanged unit-file state. Restart also needs a new invocation ID.
A missing reply leaves the outcome unknown. Refresh only reads state.
Systemd dependencies and administrator-configured unit hooks still apply.

tests/serverviews.py with the actions argument uses the disposable Debian
guest described above. Its generated administrative and unprivileged accounts
exercise start, stop, restart, denial, production locking and expiry, cancellation,
a tab switch and a simulated missing reply after an actual restart.

### FSC-240 — Docker containers over SSH

Tabs → Docker containers reads the Docker CLI list on the selected SSH server.
It targets unix:///var/run/docker.sock explicitly. No local fallback, environment
dump, privilege escalation or Docker context switching. The full ID appears in
the tooltip and confirmation. Start, stop and restart operate on the full ID only,
after checking the original name, state, active session and production grant.
Restart requires a changed start time. An ambiguous result needs manual refresh.
Concurrent external changes after validation remain possible. Docker policies,
hooks and the privileges of the remote socket account still apply.

Build the disposable ARM64 test image with docker build --build-arg
GUEST_PACKAGES=docker.io -t freescp-docker-guest:240 native/ui-qt/tests/systemguest.
Run tests/serverviews.py with the test_sync_ui path and containers argument.
Two separate Debian guests run their own Docker engines without the host socket.
Their test containers have no network and no published ports. The test covers
matching names across servers, a replacement by rename, a missing reply, the
production lock and a shell-less server. The SSH action timeout is 55 seconds
to allow cold starts in emulation. No automatic replay on timeout.

### FSC-241 — Container logs

The selected container opens a memory-only rolling window on demand, limited
to 200 lines and 64 KiB. It polls the pinned SSH connection every two seconds
with one read outstanding at most. The remote shell needs tail, base64 and
fold. No session logging. The ID is fixed and a changed name stops the view.
Polling can miss bursts. Restart, interrupted reads, resume and lost overlap
warn of possible gaps. Up to four additional reads are allowed for temporary
log errors on the same live connection. Closing stops polling and discards
pending output. An in-flight SSH read can finish within its timeout.

tests/dockerlogs.py takes the test_sync_ui path and uses the FSC-240 guest.
It checks split UTF-8, multiline order, filter, pause, search, a real restart,
interrupted SSH via a local proxy and continued operation after closing.

### FSC-242 — Personal crontab

Tabs → My crontab targets only the SSH login account. Requires Python 3 with
subprocess support, a compatible crontab CLI and no session logging. UTF-8,
newline-terminated tables up to 24 KiB. Numeric five-field expressions and
common @ aliases are editable. Unknown syntax, comments and assignments are
preserved. Disabled entries use the reserved "# FreeSCP disabled: " prefix.
Review the full line difference before installation. Treat commands as sensitive.
The remote helper checks the original digest just before invoking crontab and
reads back the exact result. There is no atomic crontab compare-and-swap.
Avoid concurrent editors. Installed jobs run independently of FreeSCP locks.

Build tests/cronguest as freescp-cron-guest:242 and run tests/cron.py with
the test_sync_ui path. Debian SSH fixture, cron daemon stopped. Includes
concurrent edits, denial, missing CLI, cancellation and production rules.

### FSC-243 — Server file systems

Tabs → Server file systems reads Linux findmnt JSON on demand. The first
pass lists mount points, including the VFS read-only flag. It does not
indicate per-user permissions. A second pass uses GNU timeout for capacity
data. Unmatched or missing values remain unknown. Stop discards the result
without waiting for SSH. Opening a selected path uses normal pane navigation.
No mount changes or recursive scans. An unresponsive kernel file system can
outlive the remote timeout. The SSH view can differ from a chrooted SFTP view.

tests/mounts.py uses test_sync_ui and the FSC-242 image with nested temporary
mounts. Covers spaces, read-only flags, inaccessible directories, cancellation,
a delayed findmnt, the longest segment match and navigation.

### FSC-244 — Compare storage

Tabs → Compare storage uses checked sessions and the Linux mount query from
FSC-243. Values older than 120 seconds and failed reads are unknown. Free-space
limits apply by endpoint, profile and longest lexical mount prefix, without
resolving links. Folder size rules and recursive scans are independent.
The per-session sum uses one entry per matching major/minor device with the
same type and measurements, before filters. Conflicting or incomplete entries
suppress the sum. This measures file system availability, not physical capacity
or shared backing pools across hosts. Select Open to navigate the remote pane.

The storagecompare phase of tests/serverviews.py checks fixed measurements
on isolated sessions, duplicate devices, conflicts, failures, stale data,
thresholds, sorting, filtering and actual target navigation.

### FSC-245 — Dashboard layouts

Customize dashboard selects and orders seven sections by drag, buttons or
Alt+Up/Down. Named views copy an ordered set of section IDs into the selected
saved profile. Later changes and Reset affect only that profile. Direct
connections use an in-memory override. No server readings, commands, log
content or credentials in the layout. Use non-sensitive view names.

System and load retain the existing cached presentation. Additional panels
read counts on demand and open their dedicated tools separately. The services
count covers loaded units, the cron count excludes comments and assignments.
No automatic live sampling on restore. The scroll area keeps all sections
reachable at narrow widths. The layout phase of tests/serverviews.py uses
two launches in a private home and independent shell and SFTP-only sessions.

### FSC-197 — Eight-hour recovery test

See [the measured run and reproduction steps](SOAK.md).

### FSC-246 — Optional local Git column

Enable Git from the local pane header. Manual refresh and folder changes
request a background snapshot. Git porcelain v1 with NUL separators reports
staging and working tree changes separately. Only tracked files with an
available index and successful status can appear unchanged. Folders have
no aggregate badge. Ignored files, unavailable Git and failed reads show
a dash. A listing change drops the old reader and its results.

The reader uses /usr/bin/git with optional locks, transports, lazy fetch,
hooks and filesystem monitor disabled. It does not load global or system Git
configuration and skips repositories with external clean/process filters or
partial clone configuration. Per command bounds are 20 s and 64 MiB. This
is a snapshot across multiple commands. Refresh after concurrent edits.

Run tests/gitstatus.py and tests/panels.py with the test_sync_ui path. These
use disposable repositories, an unresolved conflict, non-ASCII rename,
10,000 files, isolated SFTP panes and index/content timestamp comparisons.

### FSC-247 — Upload Git changes

Commands → Upload Git changes compares two locally available commits from
the repository containing the left pane, default HEAD~1 to HEAD. The preview
shows the repository root, resolved IDs, destination and rename sources.
Committed blobs use binary transfer. Working files and untracked files require
explicit selection. The dialog accepts semicolon-separated glob exclusions.
Git ignored untracked files are omitted. Existing transfer profile masks
still apply. Former paths are never deleted. Symlinks and submodules are
skipped. Conflicts, unsafe names, missing objects, partial clones and external
filter configurations block review.

The private staging tree is handed to the normal transfer queue and cannot
be replayed after exit. Bounds are 5,000 rows, 64 MiB per file or Git command
output, 512 MiB per selection and 20 seconds per Git command. Working inputs
are hashed again before dispatch. Changes after dispatch do not modify the
snapshot. No atomic transaction with concurrent editors or remote writers.

tests/gittransfer.py exercises test_sync_ui over isolated SFTP and compares
the exact inventory and bytes after cancellation, changed input and dispatch.

### FSC-248 — Deployment profiles

Commands → Deployment profiles stores a project directory, environment,
saved site UUID and endpoint fingerprint, absolute destination, optional
preset ID and exclusions. The fingerprint covers host, user, port, protocol
and TLS settings. Missing, duplicate or changed references cannot be opened
by display name. Saving a production environment requires confirmation before
marking its saved connection. The mark stays even if the deployment profile
is renamed, reclassified, copied or removed. Open folders only establishes the
connection and navigates, without initiating any transfer.

tests/deployment.py runs test_sync_ui three times using isolated SFTP roots.
It verifies independent same-name profiles, project data retention, production
protection and missing or changed references for projects with and without Git.

### FSC-249 · Deployment preview

From a saved deployment profile choose Preview with the SFTP destination
already present. The source is the on-disk working tree including untracked
files. Review secrets and exclusions before confirming. Git administrative
directories are excluded. The preset only contributes file masks and hidden
file filtering. Transfers use binary mode, preserving ordinary mode bits on
replacement and requesting 0600 for new files. Only required parent folders
are created. Empty directories are not mirrored. Target-only files require
opt-in and a second confirmation for permanent removal.

Comparison reads both trees synchronously (16 MiB per file, 128 MiB combined,
10,000 names and 32 levels). Read failures and ambiguous names cannot be
selected. The side-by-side viewer accepts UTF-8 up to 512 KiB per side and
marks differing line positions in the first 10,000 lines. A fresh scan checks
the selection and each operation rechecks content and access. Replacements
require SFTP rename support. Use an exclusive maintenance window. This is not
an atomic transaction and concurrent writers or server changes between checks
can cause partial updates. Review the refreshed state before retrying.

Run tests/deploypreview.py and tests/deployment.py with test_sync_ui offscreen
and AsyncSSH. The fixture covers conflicts, link and mask handling, changed
source/target bytes, new locks, cancellation, selected nested binary uploads,
deletion consent and exact final contents. Also run the native non-sync suite.

### FSC-250 · Local SFTP deployment backups

Production connections require backups. Other profiles can choose Always.
Review the selected paths, estimated space, retention and storage directory
before confirming. Treat the data as sensitive. The owner-only directory
(0700) contains unencrypted JSON files (0600) under application data, or
portable state. Keep that state private, local and separate from both trees.

One file per run records the profile, endpoint, environment, destination,
timestamps (engine local seconds), mode, original bytes or absence, and
SHA-256 values. ACLs, ownership and extended attributes are not copied.
Verification uses a digest in local settings and a second scan before writing
to the project. Protect both settings and files. These checks address damage,
not tampering by a local account with access to both. A verified prefix count
advances after each successful operation. Incomplete runs are retained.
A successful backed-up deployment prunes matching intact completed backups
after 30 days. Changed profiles or damaged files can require manual cleanup.

Run tests/deploybackup.py, deploypreview.py and deployment.py with test_sync_ui.
They exercise injected zero available space, SFTP read denial, interruption
before commit, retention, corruption, inventory and independent profiles.

### FSC-251 · Restore deployment files

Choose Restore a deployment in Preview and select a verified run of the
same profile, site, endpoint, environment and destination. Files require a
record of successful application and matching content, mode and timestamp.
Earlier runs without that record are ineligible. Incomplete runs expose only
the verified prefix. Files already restored are checked but never replayed.
New files require explicit selection and separate permanent deletion review.
Empty directories remain. Commands and database changes are outside rollback.

Restore stages and verifies bytes, mode and modification time before rename.
Use exclusive access. Identical replacements within timestamp precision
cannot be distinguished. Interrupted writes without a verification record,
ambiguous times and inaccessible paths may require manual reconciliation.
tests/deployrollback.py uses isolated SFTP, a simulated partial journal,
a real mid-restore conflict, retry, stale metadata, a foreign target,
corrupt backup and a final byte inventory. Also run the other three deployment
scripts and the native non-sync tests.

### FSC-252 · Per-run deployment commands

Choose at most one existing custom command before and one after the file
transfer. The choices reset and require a separate review of the ordered
argument arrays. They are never read from the project. The working directory
is the local project or remote deployment root. Selection includes all
confirmed paths, even those that may not exist at that phase. The name
placeholder receives just the basename. Prefer absolute path arguments.
Use trusted programs and avoid interpreters that execute filename arguments
as code. Programs run with account privileges and are not sandboxed.

A required backup must verify before the first command. A fresh comparison
checks the preview inventory after the command. Only verified transfers
reach the second command. Remote calls use a separate pinned SSH connection,
with protocol logging disabled, and no local fallback. Deployment reports
omit command output. Do not put secrets in arguments or command names.
Cancellation cannot undo dispatched commands. Check the remote state before
retrying. Limit 128 calls with a bounded preview and SSH command length.

tests/deploycommands.py exercises an AsyncSSH SFTP-only server, isolated
OpenSSH in Docker, local and remote exit codes, changed input, missing shell,
literal special characters and an output marker. Run alongside the four other
deployment scripts and native non-sync suite with Qt offscreen.

### FSC-253 · Deployment history

Commands → Deployment history filters by profile name, environment, inclusive
local dates and outcome. Detail timestamps are UTC. Settings keep 50 runs by
default (1–200). The log contains names and paths, a target fingerprint, a
Git revision and working-tree status when safely available, ordered paths,
verified progress, command phase status and backup or original run IDs.
It excludes file contents, credentials, argument lists and command output.
Use non-sensitive profile and file names. Git status may include ignored
files. It describes the working tree, not a deployment of that commit.

An interrupted record without an end time is unknown. Check the destination
before retrying unverified operations. Restore opens the linked preview from
a matching writable session. History removal does not prune backups.
tests/deployhistory.py exercises filters, retention, simulated interruption,
clean and dirty Git states across restarts. tests/deployrollback.py checks a
real interrupted rollback and its link after restart. Also run the remaining
deployment scripts and native non-sync tests.

### FSC-254 · Deploy to multiple servers

Open one matching saved SFTP tab per destination. Unlock each production tab
independently. With the transfer queue idle choose Commands → Deploy to
multiple servers. Select profiles, review the expanded file lists and confirm.
The same working root and filtered file inventory are required. Overlapping
destinations on the same configured host and port are rejected. Do not use
server aliases for the same destination. Combined snapshot limit 128 MiB.
This path uploads new and changed files only, without hooks or deletions.

Sequential by default. Opt-in parallel mode admits a bounded group using
the global and per-server transfer limits. The first temporary upload for
a destination may overlap the next destination using a separate pinned SSH
session. Verification and publication stay on the owning session. A server
may refuse an extra login. Stop admitting destinations on failure and allow
already started work to finish. Review each result before closing. Successful
rows are deselected. Preview pending rows again to retry. Use Deployment
history for each target's separate restore preview when a backup exists.

tests/deploymulti.py covers three isolated SFTP servers, overlap, protection,
admission limits, a denied write at the second destination, a skipped third
server and a two-server retry with a barrier proving concurrent uploads.
Run the other six deployment scripts and the native non-sync suite as well.

### FSC-255 · Per-target deployment checks

In Deployment profiles choose Deployment checks, approve any URL and save
the profile. Enter up to 64 relative file paths (8 KiB total), optionally
prefixed by a 64-digit SHA-256 digest and two spaces. Checking a digest can
read the entire remote file. The optional HTTP(S) HEAD request has a 1–60 s
timeout and checks one exact status code. No redirects, URL credentials,
queries or fragments. Use a trusted endpoint, prefer HTTPS and do not put
secrets in paths. HEAD does not validate application content.

Checks run after verified transfers and post-commands, also on unchanged
multi-server targets. Failures stop new destinations. History records checks
and UTC times. Recheck only in the single-target preview performs no transfer
or command. Restore remains a separate action. tests/deploychecks.py uses
three loopback SFTP servers and a local HTTP server for status, redirects,
timeouts, missing files, SHA-256, no-transfer recheck and continuation rules.
Run with the seven other deployment scripts and the non-sync suite.

### FSC-256 · SMB shares

Use Tabs → SMB shares. Save a server (DNS name or IPv4), share, optional
relative folder and account name. Choose Open to reuse a matching mount.
System login sends a password-free smb URL to the desktop handler. Complete
the OS prompt there and choose Open again. On Linux this requires a handler
that exposes the signed-in share through GVfs with user identity, or a
single-user CIFS mount. Missing or ambiguous identities cannot be opened.
Closing the share window does not unmount it. Profiles do not contain
passwords. Account names, paths and hostnames are visible locally.

The dedicated file window pins directories by descriptor and checks the
live mount before modifying entries. Copy regular files to new names only.
Links and special files are omitted. Deletion is permanent, single-item
only, after confirmation. On macOS, if exclusive rename is unsupported,
regular files use exclusive copy and byte comparison before removing the
original. This fallback is not atomic and does not preserve metadata. Avoid
concurrent edits. A failed copy can leave a partial destination. SMB calls
can wait for the system timeout. Reopen after reconnecting.

Test with tests/networkshares.cpp linked to Qt Widgets in isolated guests
only. Set QT_QPA_PLATFORM=offscreen, SHARE_HOST and SHARE_FIXTURE pointing
to a private /tmp folder containing .fixture. Prepare Samba write/test and
read/reader shares (second mounted read-only), both exposing sub/Grüße File
containing the four bytes seed. Run with save, then again without arguments.
For detach on Linux, lazily unmount after ready and signal detached in the
fixture directory. Verify no underlying local file. Tested with real CIFS
in Debian arm64 QEMU and smbfs in macOS Sequoia Tart, separate temporary
accounts and Qt 6.4 / 6.8.3. System prompts were not driven interactively.

### FSC-257 · NFS mounts

Use Tabs → NFS mounts for existing kernel mounts only. Save an export with
its local mount point and optional relative subfolder. Refresh reads the
mount table. Open checks server, export and local path. Directory descriptors
stay on the mounted filesystem. No mounts, configuration changes or unmounts
are performed. Upload and download take an absolute local filename and never
overwrite an existing file. Deletion is permanent after confirmation.

Listing and file operations run on workers. Cancel discards that request's
view, including late replies. In-flight system calls can outlive the window
and dispatched writes can still finish. Four pending requests are allowed.
The OS mount flag does not itself grant write permission.

tests/nfsshares.cpp with Qt Widgets offscreen in isolated Debian arm64 QEMU
uses NFSv4.1 127.0.0.1:/alpha (rw) and :/beta (ro) at /mnt/a and /mnt/b,
each with sub, the first containing file. Run as an unprivileged test user
with /tmp/f/.fixture and /tmp/f/input. Run seed, then normal, compare output
and run reject after unmounting and again after substituting beta at /mnt/a.
A delayed worker simulates a stalled request while another view loads.

### FSC-258 · Ordered SSH jump servers

SFTP connection tests, sessions, reconnect and the integrated terminal
support up to six explicitly pinned OpenSSH hops. See PROXIES.md for
requirements, unsupported combinations and isolated test procedures.

### FSC-264 — Nextcloud

With a direct, system-trusted HTTPS WebDAV session under
`/remote.php/dav/files/USER/`, select a file and open Tabs → Nextcloud.
Uses the session's Basic credentials (prefer an app password). No proxy,
tunnel or certificate overrides. The modal dialog probes
[capabilities](https://docs.nextcloud.com/server/stable/developer_manual/client_apis/OCS/ocs-api-overview.html) on demand. Requests run sequentially
with up to 15 seconds per call and a 4 MiB response limit.
Ordinary WebDAV sessions and local favorites are unchanged.

[Server favorites](https://docs.nextcloud.com/server/stable/developer_manual/client_apis/WebDAV/basic.html) are separate from local ones.
For owned files, confirm creation of an expiring public read link.
[Sharing](https://docs.nextcloud.com/server/stable/developer_manual/client_apis/OCS/ocs-share-api.html) is subject to server policy.
Double-click to select the URL. No automatic copying or sending. The rights
column shows the server bitmask (1 or 17 observed for read links).
Confirm revocation individually. Refresh before retrying an uncertain change.

[Nextcloud trash](https://docs.nextcloud.com/server/stable/developer_manual/client_apis/WebDAV/trashbin.html) lists native top-level entries.
The dialog never deletes files or empties the trash. Existing WebDAV deletions
remain subject to the server's retention policy. FreeSCP server trash moves
are independent. Restore requires a missing target, matching trash entry and
permitted path. The virtual restore endpoint always exists. The name check
and MOVE are separate requests. Avoid concurrent changes. Verify the original
file ID after restoration.

Run native/ui-qt/tests/nextcloud.py with test_sync_ui and sibling
freescp-bridge-cli. Set NC_PORT and NC_SECRET only for a disposable loopback
Nextcloud with alpha and beta users sharing that temporary password.
The fixture writes, shares, revokes, deletes and restores its own random test files.

### FSC-265 — Encrypted internal editor drafts

Files → Save encrypted editor drafts is opt-in. The first pending text or
format change starts a 25 second timer. Subsequent typing does not postpone
it. As with any GUI timer, a suspended process or blocked event loop can
delay delivery. Only changed documents are captured. An independent random
key per user/profile is kept in Keychain or Secret Service. Portable mode
disables these backends. A missing or locked store or failed write gives a
warning and no plaintext draft. The last complete record survives a failed
atomic replacement. Each AES-256-GCM record uses a fresh random nonce and
binds the profile and record ID. JSON payloads including format and original
digest must fit within the 256 MiB envelope limit.

At normal startup or via Files → Recover editor drafts, open a snapshot
without reading or updating the original. The first explicit save compares
the original digest and requires the matching remote profile and endpoint.
Ordinary editor staging for an explicit remote save still uses a temporary
working file. A failed upload with drafts enabled retains encrypted recovery
instead of making a separate plaintext recovery copy. Saving, confirmed
reload or discarding clears the record. Disabling the timer leaves existing
records for explicit recovery or discard.

Run native/ui-qt/tests/drafts.py and editguard.py with test_sync_ui and the
SFTP test environment. Includes injected key and timer, process kill,
missing store, ciphertext modification, conflicts and failed upload.
DRAFT_VOLUME can point to a private empty test directory on a disposable
filesystem of at most 32 MiB to verify actual write failure and preservation.
The test key does not exercise an interactive login keychain.

### FSC-266 — Resume internal editors

Files → Reopen internal editors on startup is off by default. Regular exit
captures the last open internal windows, their geometry, selection point,
scroll offsets and last active editor. For unchanged files this stores paths,
profile names and IDs, endpoint fingerprints and original digests in local
settings in plaintext. A kept draft instead references the encrypted record
by ID. Keep encrypted draft requires protected storage and also works when
the periodic timer is disabled. Cancel keeps FreeSCP running. Editors closed
earlier during the same quit attempt stay closed. Draft recovery remains
available independently.

Normal startup uses an existing matching connection or the saved site's
normal login flow. An unavailable profile or file and a changed version
are reported per entry. Clean files open at the current version. Kept drafts
remain modified with the original conflict baseline and are not opened twice.
No external editor is started. tests/editorresume.py
uses two offscreen processes and loopback SFTP. Run with test_sync_ui and
the same test environment as tests/drafts.py.

### FSC-267 — Selective recovery after unexpected exit

A local per-instance marker and atomic tab checkpoint are independent of
crash reporting. Normal exit removes them. While running, local paths,
saved profile IDs, titles, colors and remote paths are stored unencrypted
in a private file. The timer samples every three seconds when unlocked and
outside engine operations. Unsaved remote profiles cannot be restored.
The timestamp shows the last changed tab snapshot or marker time.

On unexpected exit the next startup previews tabs, encrypted drafts and
pending jobs separately. Nothing is selected by default. Drafts not chosen
remain available from Files. Dropping unselected queue records requires
confirmation. Selected jobs lose their scheduled start and remain paused
for manual review under normal restart source and destination checks.
There is only one queue file, shared under lock with the background service.
An interrupted review reopens the preview without starting work.
Damage to one store does not invalidate the others.

Run tests/workrecovery.py and tests/recovery.py against test_sync_ui with
the SFTP fixture dependencies. They cover interrupted navigation and draft
editing, a killed atomic write, an interrupted preview, partial SFTP upload,
empty start, damaged tab data, completed job exclusion and byte comparison.

### FSC-268 — Network transitions and wake

Qt Network Information reports reachability, captive portal and transport
changes where the platform provides a backend. Linux packages include the
available networkinformation plugins. A wall-clock gap above ten seconds or
a backward jump also triggers a settling interval. This detects long event
loop stalls as well as sleep. It does not change system power settings.
Unknown reachability alone does not block a connection. The normal socket
error and retry path remains in use without backend notifications.

During an outage new remote queue dispatch, scheduled GUI ticks and watcher
polls wait. Existing sockets may finish. Local editing remains available.
Changes revoke temporary production write permissions. When stable for 1.8 s,
the same queue resumes eligible jobs subject to retry limits and pauses.
The idle recovery path for a recently affected foreground session uses the
verified original connection identity and rejects interactive prompts.
Locked credentials and manual pauses remain gates. The scheduler and
watchers retain their existing instances. A detected permanent disconnect
can still stop a watch. The separate scheduled service retains its own
durable slot and queue claim checks.

Run tests/tab_ssh.py with test_sync_ui and --network, then tests/inactive.py,
tests/networkwake.py and tests/existing.py with that binary. Uses actual
loopback SSH drops, simulated reachability and clock jumps. No physical
sleep, Wi-Fi changes or host login prompts are required.

### FSC-269 — Queue a file without connecting

Files → Queue offline transfer accepts a saved connection, one binary file
and an existing destination folder. Supply absolute paths. Uploads record a
local SHA-256 digest. The dialog reads metadata only from saved profiles.
Queue entries contain paths and a profile/endpoint reference, no password.
The earliest start uses local time. Ambiguous clock changes are rejected.
The queue is persisted locally and can be paused or removed as usual.

Connect the matching profile normally. By default resume the selected job
explicitly (resume the queue first if paused). Automatic start must be chosen
in the dialog and uses the existing bound timer while FreeSCP is open.
It never logs in or uses the background service. Unknown download sources
and changed uploads require approval. Existing target, partial, source,
profile and write checks still apply. A matching profile name alone does
not bind a replacement. A hash scan can take time for large local files.
As with ordinary transfers, avoid concurrent writers during execution.

Run tests/offline.py, tests/recovery.py and tests/timedqueue.py against
test_sync_ui with the SFTP fixture. Covers two servers, no preparation
login, restart, unchanged timestamps after edits, manual versus automatic
start, removal, a simulated outage and byte-for-byte verification.

### FSC-270 — Offline folders

Files → Offline folders optionally records successful directory listings for
saved connections. Disabled by default. Uses the draft key in protected system
storage (unavailable in portable mode). Hashed filenames, sizes and write times
remain visible. Pruning on startup and access limits stored listings to seven
days and 8 MiB per settings scope, up to 50,000 rows per listing. Turning off
capture hides the cache. Clear a profile to remove its entries immediately.
The browser only queues manual downloads under FSC-269 rules.

Offscreen tests/offlinelist.py used an injected key and two audited SFTP roots
with identical paths. No data opens, recursive listing or offline requests.
Checked profile isolation, lock, filter, sort, navigation, queueing, failed
and successful refresh, quota, expiry and individual clearing. Re-ran
tests/offline.py and the non-sync CTest suite.

### FSC-271 — Additional main windows

Tabs → New Window (Ctrl+Shift+N, Cmd+Shift+N on macOS) opens a two-pane
browser in the same process. Each page owns its panels, navigation, selection
and tree visibility. The additional windows currently offer local and remote
tabs, browsing, refresh, copying and the shared queue. Advanced commands,
destination-name review and production unlock remain in the first window.
Closing that window while others exist hides it and keeps its tabs alive.
Queue shows it again. Closing the last window uses the existing application
close policy. Explicit Quit checks all jobs and editors.

No second scheduler, settings owner or worker pool. Session IDs survive changes
in engine indices. The originating page supplies both the endpoint and the
source metadata. A non-detachable job uses the engine exclusively. The first
window retains the shared queue view and timer controls.

Offscreen tests/windows.py uses two isolated SFTP servers with the same login,
paths and tab labels. A read barrier measured two concurrent reads with a
global cap of two, then one at a cap of one. Checked exact bytes and open counts,
selection and view isolation, switching sides during confirmation, dialog
ownership, cancelling quit, closing the first window and reindexing a live
session. Reviewed 980 and 1320 px captures. This does not test a native window
manager or Sidebar.

### FSC-272 — Move tabs between windows

Drag out of a tab strip onto an insertion point on another strip, or use
the tab menu to pick a window and position. A new window starts with just
the moved page. Moving the last page leaves a local tab in its place.
The first window keeps pinned tabs together. Reconnect lost sessions first.
Wait for exclusive transfers to finish before moving. Detached workers can
continue throughout. Ordinary navigation or refresh resumes the free-space
probe, which would otherwise open an extra private connection.

The process accepts only its own active drag object. Stable tab IDs are
resolved at drop time. No keys, paths or session data go in the MIME payload.
Open remote editors continue using the original session while that tab is
selected in its receiving window.

Offscreen tests/windows.py exercised both menus and synthetic Qt drag events,
a closed destination, a held SFTP read, editor reload before and after return,
selection, scroll anchor, pin, title, symbol, color, history and both paths.
Login counts stayed unchanged across the moves, including after the delayed
probe interval. The transfer worker had its own login before the drag.

### FSC-273 — Window layouts

A workspace row may include frame number, normal geometry, split, tree and
side state, Explorer mode for the first window, and last active window.
Rows contain plaintext paths and profile references. Draft data, credentials
and connection settings are excluded. Arrays without frames keep the old
single-window append behavior. Saving prompts before omitting temporary
logins in additional windows. Their profiles must be saved first to include
them.

Loading a multi-window layout over open tabs asks before replacing all tabs,
including pinned ones. Finish pending jobs and close editors first. Missing
profiles are reported individually. Restore can be partial when a site is
unavailable. Startup and crash recovery share the same reader, with recovery
taking precedence. Geometry is constrained to the available screen.

Qt offscreen tests/windows.py exercised restart and a second settings scope,
two paths under one SFTP profile, repeated save and replacement, cancellation,
editor and queue protection, missing profiles and legacy records. Also ran
tests/workrecovery.py, FTP tabs.py and non-sync CTests.

### FSC-274 — Display changes

Main windows and editor sessions keep logical rectangles alongside Qt's
saved geometry. Workspace placement uses the available display containing
the center, then the largest overlap, then the primary display. Screen and
DPI changes recheck visible windows after 150 ms. Fallback positioning does
not write named layouts. New dialogs on another screen follow their owner.

tests/screens.py ran against virtual offscreen displays in isolated macOS
and Linux guests at 1440×900 (1×), 1920×1080 (1.5×) and 2560×1600 (2×).
Negative origins and unplug/replug were simulated. Checked an editor,
selection, saved layout and dialog buttons. tests/windows.py also changed
the available area during a held SFTP read. No physical monitor was unplugged.

### FSC-275 — Internal editor tabs

One editor window hosts independent documents. Local identity uses the clean
path, remote identity uses the profile and endpoint (or live session ID for
unsaved connections) plus path. Selecting an existing document reuses its
page. The title and tooltip show the full target. Saving or reloading a
remote page selects its original connection when needed. Disconnected pages
retain their draft and cannot write through another profile.

Tab order and active page follow the existing opt-in editor session policy.
Each modified page gets its own close decision. Cancel leaves the remaining
pages open. Earlier explicit saves or discards stay in effect.

Qt offscreen tests/windows.py opened four equal names in two folders and on
two isolated SFTP servers. Verified selection, undo, close veto, reordered
pages, exact local CRLF bytes and separate remote writes. Reviewed 680 and
1180 px views. Re-ran editorresume.py, editguard.py (including rejected
upload), screens.py and workrecovery.py.

### FSC-276 — Dock the editor

Files → Editor in the first window and Tabs → Editor in additional windows
move the open editor group to that window, release it or toggle visibility.
Drag the bottom dock divider to resize. Closing the dock hides the pages.
Closing an additional host releases the editor group. Quitting still checks
all open documents, including hidden ones. Workspace frames save the host
and requested height. Reopening files still follows the editor session policy.

Offscreen tests/windows.py checked moving four local and SFTP pages between
hosts, text Delete, Undo, Find and Save, visibility, host close, independent
list selection and restoration of the dock after a process restart. Reviewed
780 and 1100 px views. Re-ran editor restart, edit conflicts and crash recovery.

### FSC-277 — Side-by-side editor

Use the pane menu at the end of the tab bar to move the selected document,
link scrolling or join the panes. The same editor widget moves with its undo
history. Linked scrolling aligns logical lines up to each document boundary.
The file comparison tool remains separate.

Offscreen tests/windows.py exercised local and SFTP pages with 240 and 80
lines, linked scrolling in both directions and at the boundary, independent
undo and joining modified tabs in floating and docked layouts. Re-ran editor
restart and conflict scenarios.

### FSC-278 — Search across files

Files → Search across files previews literal, case-sensitive matches in open
documents or the selected local/remote tree. Double-click a match to go to
the text. Folder mode prefers live buffers for the same profile and path.
Exclusions match path components. Downloads need consent. The per-file limit
defaults to 16 MiB. A run reads up to 64 MiB of closed files and lists up to
5,000 candidates and 5,000 hits. Large trees can give partial results.

Selected replacements in editors form one undo operation per file and stay
unsaved. Closed files require extra approval. Their original bytes must round
trip through the editor codec. Mixed line endings and lossy conversion are
skipped. Local saves use QSaveFile. Remote writes require SFTP. Rechecks and
write guards reduce races but do not lock out concurrent writers. Cancellation
between files leaves completed writes intact. Rerun the search after changes.

Offscreen tests/windows.py used open edits, a protected subfolder, changed
original, binary and excluded files, Latin-1, UTF-8 BOM with CRLF and UTF-16.
An audited SFTP server saw no reads before consent. Confirmed exact output
and selective replacement. Re-ran tests/search.py and editor conflict tests.

### FSC-279 — Regular expressions

The editor .* toggle and Search across files share Unicode multiline
matching. Use numbered groups ($0 for the whole match, $1 etc.) and $$ for
a literal dollar. Plain mode treats both fields literally. Replacement uses
the original match list and one undo step per open document. Pattern errors
give a one-based offset. Zero-length matches advance via Qt's iterator.
Cancelled workers can finish their current regex call using private copies.
They never apply results. Limits are 100,000 editor matches, 5,000 review
rows and 32 Mi UTF-16 replacement units per document.

Offscreen tests/windows.py checked both views, Unicode, case, multiline
captures, backwards order, invalid groups and patterns, literal dollars,
zero-width insertion, undo and cancelling an active two-million-character search.

### FSC-280 · Local editor assistance

Format controls indentation and word completion independently. Return carries
leading whitespace, with brace indentation in PHP and JavaScript. Type two
characters or press Ctrl+Space for language keywords and identifiers from a
bounded local scan (131072 characters, up to 256 entries). Use arrows and
Return or click to accept, Escape to dismiss. No directory or network lookup.
tests/codeassist.py exercises both languages, plain text, undo, hiding a tab,
read-only editing, spaces and tabs with the offscreen platform.

### FSC-281 · Code folding

PHP and JavaScript show disclosure triangles for balanced multiline brace
pairs. Use the gutter or Format (Ctrl+Alt+B and Ctrl+Alt+brackets). The
scanner skips quotes, backticks and comments. It is lexical and does not
parse regular expression literals or heredocs. Editing clears folds.
tests/codeassist.py checks nesting, incomplete blocks, mouse toggling,
navigation, dirty state and complete save bytes even while collapsed.

### FSC-282 · Saved text comparison

The editor gutter uses +, ~ and − against the last load or confirmed save.
Alt+F7 and Alt+Shift+F7 jump between blocks and reveal hidden lines. Format
offers an original lines preview. Format-only changes appear in the status bar.
tests/codeassist.py covers preview, navigation, undo/redo, failed and successful
save callbacks. tests/editguard.py covers actual local/SFTP conflicts.

### FSC-283 · Encrypted editor version history

Enable under Format → Local version history. A separate profile key protects
loaded bytes and successful saves in authenticated envelopes. The editor
retains the loaded bytes for opt-in during editing. Failed saves and draft
recovery do not create versions. Unavailable secure storage skips recording
and reports a warning. Defaults are 30 days, 20 versions per target and 128
MiB per profile. Retention is enforced when recording or applying settings.
Disabling stops recording. Delete or clear separately. Diagnostics and normal
exports do not collect the private version store.

Offscreen tests/editorversions.py checks two endpoints, isolated profiles,
failed and duplicate writes, wrong key, lock, expiry, count, space and deletion.

### FSC-284 · Compare and restore versions

Select a version and compare against another version (read-only) or current
editor text. Check individual differing blocks or apply all as one undoable
edit. This restores text in the current encoding and EOL mode. Nothing is
sent until Save. tests/editorversions.py verifies cancellation, partial and
full restore, undo and corrupt storage. tests/editguard.py exercises local and
SFTP conflicts after preview. Comparison also preserves non-breaking spaces.

### FSC-285 · External formatter rules

Format → External formatter stores a program and literal argument lines per
mask. Only the two explicit format buttons run a program. Use trusted tools
only. QProcess runs directly with normal user privileges in a disposable
working directory, without an implicit shell. Input and output are UTF-8
standard streams, without document paths. Preview before applying, then save
separately. Limit 64 MiB output, timeout 1–120 seconds. tests/formatter.py
checks selection, CRLF, spaces and shell characters, undo, invalid output,
failure, cancellation, timeout, concurrent edits and working directory cleanup.

### FSC-286 · Structured text

Select JSON, XML or YAML by extension or language list. Format offers syntax
checking with error navigation and a preview. Input limits are 1 Mi UTF-16
units, 50000 line breaks and 64 levels. No external resolution. JSON retains
number and string tokens. XML rejects DTDs and conservatively declines layout
for mixed content, whitespace-only nodes, namespaces, declarations, CDATA or
xml:space. YAML uses the bundled MIT libyaml 0.2.7 event parser. Re-indentation
uses spaces and requires identical re-parsed scalar values, styles and structural
events. Comments remain. Tags, anchors and aliases disable formatting.
tests/structured.py covers Unicode, multiline values, errors, resource limits,
external references, cancellation and undo. No schema validation.

### FSC-288 · Direct file panel creation actions

Each operations bar exposes file, folder and link in order and wraps the
action groups at narrow widths. Link availability reflects symbolic or hard
link capability. Menus, shortcut registrations and navigation settings are
unchanged. tests/createbuttons.py checks both sides on local and SFTP paths,
cancellation, FTP capabilities, English and German accessible names, light
and dark themes, 16/24/32 px and two widths. display.py, appearance.py,
german.py and keys.py cover customization, shortcuts and visual regressions.

### FSC-291 · Additional windows on macOS

The Dock menu offers New Window. An application-local AppKit monitor routes
Command-N attributed to at.sidebar.Sidebar to the existing window factory.
Physical keyboard input retains the configured session shortcut. A first
request within 1.5 seconds of startup reuses the startup window. Modal and
credential locks prevent creating additional windows.

tests/sidebar.py exercises the source predicate and dispatch separately,
window count, lock, independent active tab titles, minimize, restore and close.
The isolated Cocoa run also checks NSWindow titles. These tests do not establish
how an installed Sidebar version delivers an action to a pinned build.

The signed 6.8.3 build crashed during QMacAccessibilityElement deallocation
after closing a window on the host. Qt 6.9.3 retains the macOS 12 deployment
target and passes the same Sidebar 2.3.2 open, select, minimize, restore and
close sequence. The VM archive pairs the official universal qtbase and qtsvg
packages with the existing static OpenSSL build. Check its digest against
the reviewed controller before installing it.

Sidebar binds settings to a bundle path. Enable “New window in context menu
via shortcut” under Customize → Application specific settings on that entry.
Use Open when FreeSCP is closed. In tests the shortcut on a closed app did
not launch a process. Keep the application path stable across updates.

### FSC-199 — Package qualification

The [package checks](../../native/scripts/qualification/README.md) passed
for the #203 test merge (5128b627f3a1) using #202 (fff6f1c0ccab) as the
predecessor fixture. Apple accepted the Xsigns Developer ID candidate.
Stapler and Gatekeeper verified the repacked macOS ZIP on the host
(SHA-256 6e3f5ea7346cb179d3fdf236ce33b154b84e154b01faa14a12d86ae3a3b67bf6).
The offline macOS guest exercised arm64 and Rosetta version checks.
Linux AppImages ran in fresh ARM64 and emulated x86_64 containers.
Installation, profile retention, help, SFTP, damaged update rejection,
rollback and removal passed. Requalify each distribution candidate.
These fixture results grant no release approval.

### FSC-259 — Azure Blob Storage

Tabs → Azure Blob Storage opens an independent container browser and serial
queue. Save stores only the account, public Azure endpoint, container and
optional directory prefix. Enter a short-lived container SAS for each session.
Grant list/read and only the required write/delete rights. Read only starts
enabled. Use More for continuation pages, Refresh after mutations and Retry on
a selected failed job after checking the object. Reconnect with a fresh SAS
for the same container. Close the dialog to discard its queue. Stopping a
request cannot roll back a server change. Avoid concurrent local writers.
Single block blobs and local files up to 64 MiB are buffered. No snapshot,
version, lease, encoded XML name, custom endpoint or sovereign cloud support.

REST references for [listing](https://learn.microsoft.com/en-us/rest/api/storageservices/list-blobs),
[reading](https://learn.microsoft.com/en-us/rest/api/storageservices/get-blob),
[writing](https://learn.microsoft.com/en-us/rest/api/storageservices/put-blob)
and [deleting](https://learn.microsoft.com/en-us/rest/api/storageservices/delete-blob).
Run native/ui-qt/tests/azure.py with the test_sync_ui binary. The loopback
fixture checks two containers, conditional changes, interruption, empty and
binary content, access errors and exclusion of SAS from logs and settings.
Live Azure authorization and interoperability remain unverified.

### FSC-261 — OneDrive

Open Tabs → OneDrive with the public client ID of a Microsoft desktop app
registered for the desired accounts and http://localhost as its loopback
redirect. The [authorization code flow](https://learn.microsoft.com/en-us/entra/identity-platform/v2-oauth2-auth-code-flow)
uses PKCE, User.Read and Files.ReadWrite. Save after checking the identity.
Only the profile is saved. Disconnect clears the in-memory authorization.
Sign in again for a saved profile. The system browser maintains its own cookies.

Browse the [default drive](https://learn.microsoft.com/en-us/graph/api/drive-get?view=graph-rest-1.0)
and [children](https://learn.microsoft.com/en-us/graph/api/driveitem-list-children?view=graph-rest-1.0).
Run one action at a time. The activity list lasts until the window closes.
Choose unused names for transfers. Regular files up to 128 MiB are buffered.
[Upload sessions](https://learn.microsoft.com/en-us/graph/api/driveitem-createuploadsession?view=graph-rest-1.0)
use 3200 KiB chunks. Stop discards local progress and incomplete sessions
expire on the service. Refresh and check the target before resubmitting.
[Downloads](https://learn.microsoft.com/en-us/graph/api/driveitem-get-content?view=graph-rest-1.0)
recheck the item version before publishing a new file.
No bearer is forwarded to pre-authorized data URLs. Shared shortcuts are skipped.
[Delete](https://learn.microsoft.com/en-us/graph/api/driveitem-delete?view=graph-rest-1.0) and
[rename](https://learn.microsoft.com/en-us/graph/api/driveitem-update?view=graph-rest-1.0) require confirmation.
[New folders](https://learn.microsoft.com/en-us/graph/api/driveitem-post-children?view=graph-rest-1.0) request conflict failure.

Run native/ui-qt/tests/onedrive.py with test_sync_ui. Loopback tests cover
personal and business fixtures, cross-account rejection, redirects, expiry,
cancellation, interrupted downloads, binary one- and two-part uploads,
conflicts and mutations. Real accounts and interactive consent remain untested.

For FSC-259 and FSC-261 the project owner accepted loopback simulations
as the functional evidence. No live Azure tenant, Microsoft account,
browser consent screen, or production permission policy was tested.
Validate provider configuration separately before operational use.

### FSC-260 — Google Cloud Storage

Tabs → Google Cloud Storage uses a Google desktop OAuth client ID and
client secret, browser consent with PKCE and a session-only access token.
Enable the Storage JSON API. Enter the bucket directly and optionally a
directory prefix ending in a slash. Project is a profile label, not a
billing override. The saved account ID must match on reauthentication.
Disconnect clears local authorization. Provider cookies and grants remain.

The separate serial queue buffers regular files up to 64 MiB. Use a
new local filename. Refresh after remote changes. Upload uses generation
zero for new keys and the selected generation for confirmed replacements.
Deletion also requires the listed generation. Cancellation stops local
processing and cannot reverse a committed remote operation. Recheck before
resubmitting. No resumable uploads or transcoding support.

Run tests/gcs.py in native/ui-qt with test_sync_ui. Owner accepted isolated
loopback fixtures for two buckets, paging, denial, expiry, conflicts,
transfers and scope. No real IAM roles, consent or live service tested.

### FSC-262 — Google Drive

Tabs → Google Drive uses a Google desktop OAuth client and the Drive API.
Use a dedicated account. The requested Drive scope can modify files across
that account. A blank start ID opens My Drive. Saved IDs are resolved on
each sign-in. The start folder limits navigation, not OAuth permissions.
The connection and queue limits above apply. Use unused names for uploads.
A name preflight cannot exclude another writer creating the same name
concurrently. Select by ID, refresh after changes and avoid concurrent
edits. Delete sends a file to trash. Shortcuts are never followed.
Select an available export MIME type and supply the destination extension.
Provider export limits apply. Shared drives are outside this scope.

Run tests/gdrive.py with test_sync_ui. The owner accepted loopback coverage
of duplicate names, pagination, shortcuts, denied access, saved folder,
binary transfers, mutations and document export. Actual browser consent,
provider policies and document conversion remain untested.

### FSC-263 — Dropbox

Tabs → Dropbox requires a dedicated **App Folder** app key. Configure
http://127.0.0.1:53687/ as the exact callback and grant account_info.read,
files.metadata.read, files.content.read and files.content.write. A free
loopback port 53687 is required. Dropbox controls the visible root. FreeSCP
cannot distinguish a Full Dropbox key from an App Folder key. Do not use a
Full Dropbox key for a restricted connection. The saved app key and account
ID must match. Browser PKCE and session-only tokens require a new login
after disconnect or restart. The connection shows the app root and account.

Use the serial transfer queue with new local names and files up to 64 MiB.
Uploads above 4 MiB use upload sessions. Refresh after changes. Conflicts
do not auto-rename files. HTTP 429 pauses the panel for Retry-After and
retries a request once for delays up to 120 seconds. Other failures require
inspection before resubmitting. Cancellation cannot undo a committed write.
Incomplete upload sessions are left to expire. Avoid concurrent renames.

Run tests/dbx.py with test_sync_ui. The owner accepted simulated coverage of
the restricted root, account binding, names, revisions, chunk transfers,
throttling and cancellation. Actual app permissions, browser consent, service
responses and provider quotas remain unverified. No live approval.

Provider tests use a temporary home and Qt offscreen. For example, from
native/ui-qt after building test_sync_ui run the following with Python 3.

    for suite in azure onedrive gcs gdrive dbx; do
        python3 "tests/$suite.py" ../build/ui-qt/test_sync_ui || exit 1
    done

### FSC-292 through FSC-295 — Saved connections and Qt controls

A saved site remembers successful local and remote listings by site ID.
Closing a tab records its own folders. On normal exit the active tab wins
for duplicate connections. Explicit workspace and reopened tab paths take
precedence. Configured directories remain separate fallback values.
The history is independent of workspace restoration.

Preferences offers Compact, Standard and Large toolbar text independently
of icon size. The function bar places complete commands in its overflow
menu. The connection editor uses taller single-line fields and scrollable
advanced pages. On macOS Qt owns the switch prompt to preserve app language.

Run tests/folders.py with test_sync_ui and pyftpdlib for a two-process
loopback test. Run tests/barlayout.py, tests/display.py and tests/keys.py
with the same binary. tests/createbuttons.py also needs the SFTP fixture.
Run test_site_delete with TEST_SWITCH=1 and FREESCP_LANGUAGE=en or de.
TEST_FIELDS=light or dark with TEST_FIELD_GROWTH=1 measures all pages at
multiple sizes. Set TEST_SITE_SHOTS to an output prefix. The default test
platform is offscreen. Only inside a disposable macOS VM use TEST_SITE_VM=1
and QT_QPA_PLATFORM=cocoa. Compare the recorded device pixel ratios at
1x and 2x and capture both control geometry and visible bezels.
