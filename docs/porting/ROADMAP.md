# FreeSCP — WinSCP fidelity roadmap

Planning snapshot as of 2026-12-31 for `anli-xsigns/FreeSCP`. The shared planning file `Planung/PRD.md`
outside this repository determines priority, dependencies and approval. Completed tasks
have individual records in `Planung/archive/`. See [STATUS.md](STATUS.md) for technical history.

## Historical baseline before the fork
✅ 5 protocols (SFTP/SCP/FTP/WebDAV/S3 + TLS) connect/list/transfer/ops · dual-pane Commander ·
session tabs · directory tree · background queue + parallel transfers · drag&drop (panels + Finder→app)
· edit-remote-in-any-editor (watch+reupload) · internal editor · public-key auth (OpenSSH auto-convert)
· host-key verification · overwrite confirmation · Copy/Move dialog · recursive chmod · Properties info
· bookmarks · select-by-mask · copy path/URL · create file · Open Terminal · sync browsing ·
synchronize (collect/apply) · Site Manager (save/load) · preferences · column sort · hidden-files toggle
· **drag OUT to Finder** (files) · app icon · branded alerts · custom About (icon/repo/credit) · richer
toolbar · **signed + notarized macOS release** (v0.1.0) · public repo · **GitHub Pages website**.

✅ Added 2026-11-16: **SSH tunnel** (jump host) · **proxy** (SOCKS4/5, HTTP) · **2FA / keyboard-interactive
prompts** · **FTPS** explicit/implicit + FTP active mode · UTF-8 file names Auto/On/Off · **Transfer
Settings** (text/binary/auto, preserve timestamp, permissions, name case, file mask, newer only,
**resume**, **speed limit**) · **Find Files** · **Calculate Directory Sizes** · **Compare Directories** ·
**Compare Files** (side-by-side local/remote diff) · timestamp preservation and time zone handling ·
FTP time-outs + keep-alive · each session tab remembers its directories. (Released as **v0.3.0**.)

✅ Added 2026-11-25 (UI fidelity round, released as **v0.4.0**): panels laid out like WinSCP's Commander (per-panel navigation
and operation toolbars, path caption, WinSCP's column sets, one date format, WinSCP's status lines, lock /
protocol / session time in the status bar, menus in WinSCP's order, own icon set) · **Properties** with
owner / group / special bits / several files / "add X to directories", also for local files · **New > Link**
(symbolic, hard) · **Duplicate** and **Move To** (server-side on a remote panel) · panel **filter** by file
mask · Select / Unselect dialog, select all, invert · **Open Directory** with bookmarks + **recent
directories** (persisted) · Tabs > **Sites** · **Server and Protocol Information** (with free space) ·
**reconnect** a lost session in the same tab · Login dialog arranged like WinSCP's (Manage > Rename / Delete) ·
**Keep Remote Directory up to Date** (watch a local directory, upload every change) · **internal editor**
that keeps the file's encoding / byte-order mark / line endings, with find & replace, go to line, reload ·
**master password** (saved passwords encrypted with the engine's AES-256 scheme).

✅ Added 2026-12-18 (GitHub issue #2): **Open Terminal** logs in with the session's private key (`.ppk`
converted for OpenSSH) and jump host, in a single Terminal window · **Advanced Site Settings >
Directories** (remote / local directory the session opens in).

## Fork baseline

The fork supports local-to-local synchronization (see `native/ui-qt/tests/sync_e2e.py`),
site folders, profile colors, icons and notes, breadcrumbs, multi-selection, tab management,
workspaces, session restore and favorites (FSC-003–FSC-026). FSC-027 separates transfer
jobs from panels and table rows. FSC-028 adds queue details and overall progress.
FSC-029 adds cancellation, removal and retry for selected transfers. FSC-030–FSC-033 add
pause, priority, bounded retries and manual recovery after restart. FSC-035 and FSC-036
enable navigation during isolated transfers and parallel jobs across servers.
FSC-037 and FSC-038 add shared server limits and live bandwidth controls.
FSC-095 provides Qt catalog checks, packaging and English fallback. FSC-034 covers
verified VM package reuse for local signing. FSC-137 keeps the signed app in place
after verified documentation-only merges. Only regular, non-executable Markdown
files at the repository root or under `docs/` qualify. The checkout advances
while the installed app continues to identify its last verified code revision.

FSC-039 and FSC-041 cover detached transfers and safe quit. FSC-042–FSC-053 and
FSC-098 add clock offsets, conflict handling, transfer history, Finder integration
and transfers between servers. FSC-054–FSC-076 extend panel navigation, disk usage,
file management, preview, search and checksums. FSC-077–FSC-086 cover editor
selection, encoding, syntax highlighting, change detection, comparisons and
version backups. FSC-087–FSC-090 add appearance, fonts, toolbars and icon sizes.
FSC-091 adds configurable shortcuts with context-aware conflict checks.

Existing features include per-site ssh-agent settings and key selection via a public key file,
macOS Keychain storage, optional master password protection, editor rules by mask,
transfer reconnects and host-key pinning. The work below extends these features.

## Completed work through phase 15

FSC-001 and FSC-002 established required checks and the isolated macOS build.
The planning archive covers FSC-001–FSC-177.

| Phase | Tasks | Deliverables |
|---|---|---|
| 2 | FSC-040 | Background notifications verified in an isolated macOS guest |
| Navigation | FSC-175 | Full breadcrumb names and clickable root |
| 8 | FSC-092–FSC-094, FSC-096–FSC-097 | Explorer mode, searchable preferences, settings export/import, German translation and language selection |
| 9 | FSC-099–FSC-107 | Agent key list and forwarding, proxy options, Linux libsecret, host key management, S3 settings and ACLs, GSSAPI and inactive-tab reconnect |
| 10 | FSC-108–FSC-115 | Sync profiles, exclusions, existing files only, in-app schedules, logs, notifications, custom commands and project workflows |

## Completed phases 11 and 12

### Phase 11 — Remaining feature gaps

| ID | Scope |
|---|---|
| FSC-116 | Verify FTP/FTPS REST resume in both directions after interruption. Preserve tested SFTP partial-file behavior. |
| FSC-117 | Offer explicit append separately from resume and prevent duplicate writes on retry. |
| FSC-118 | Duplicate individual FTP/FTPS files through private local staging where server copy is unavailable. |
| FSC-119 | Configure external editor text mode, separate instances and launch arguments. |
| FSC-120 | Configure session logging, secret filtering, rotation and retention. |
| FSC-121 | Preview incompatible target names, optional replacements and collisions. |
| FSC-122 | Use native local file type names and standard icons on macOS and Linux. |
| FSC-123 | Keep directory monitoring active after closing its dialog while the app runs. |
| FSC-124 | Configure sounds for completion, errors and watched changes. |
| FSC-125 | Require reauthorization for stored credentials after inactivity or screen lock. |

### Phase 12 — Native macOS integration

| ID | Scope |
|---|---|
| FSC-126 | Menu bar access to sites, workspaces and queue controls |
| FSC-127 | Dock progress and active transfer count |
| FSC-128 | Dock menu for connections, workspaces and queue |
| FSC-129 | Finder contextual upload with destination preview |
| FSC-130 | Finder service to open a local folder |
| FSC-131 | Confirm SFTP and FTP links before connecting |
| FSC-132 | Receive files through the macOS Share menu |
| FSC-133 | Per-file Finder icons and optional local thumbnails on top of FSC-122 |
| FSC-134 | Shortcuts actions for connections, upload previews and sync profiles |
| FSC-135 | Optional background operation after the last window closes, preserving explicit quit safeguards |
| FSC-136 | Optional launch at login with visible system approval state |

## Phase 13 — Extended site management (completed)

| ID | Scope |
|---|---|
| FSC-139 | Site tags and bulk assignment |
| FSC-140 | Smart folders by tag, protocol and host |
| FSC-141 | Recently used sites and clearable history |
| FSC-142 | Connection and authentication test without opening a tab |
| FSC-143 | Bulk editing with a per-site preview |
| FSC-144 | Reusable templates for new sites |
| FSC-145 | Folder defaults for new sites |
| FSC-146 | Extended search across site metadata |
| FSC-147 | Import from FileZilla, WinSCP and Cyberduck |
| FSC-148 | Selective site and folder export without credentials |
| FSC-149 | Duplicate detection and reviewed site merges |
| FSC-150 | Encrypted site backup and restore |

## Phase 14 — Extended disk usage analysis (completed)

Build on the on-demand analysis in FSC-065. Reuse measurements across views.
History is opt-in. Thresholds evaluate fresh measurements without starting background scans.

| ID | Scope |
|---|---|
| FSC-151 | Largest files across the analyzed tree |
| FSC-152 | Largest subdirectories by recursive size |
| FSC-153 | Interactive disk usage treemap |
| FSC-154 | Disk usage by file type |
| FSC-155 | File age filters and space totals |
| FSC-156 | On-demand duplicate file detection |
| FSC-157 | Opt-in disk usage history |
| FSC-158 | Growth and shrinkage between snapshots |
| FSC-159 | Per-site thresholds evaluated on fresh measurements |
| FSC-160 | CSV and offline HTML reports |
| FSC-161 | Incremental refresh after transfers and detected external changes |

## Phase 15 — Server administration (completed)

| ID | Scope |
|---|---|
| FSC-165 | Embedded SSH terminal |
| FSC-166 | Independent terminal tabs |
| FSC-167 | Optional terminal and file panel directory linking |
| FSC-168 | Reusable terminal appearance and scrollback profiles |
| FSC-169 | On-demand operating system, uptime and resource details |
| FSC-170 | Opt-in live server resource monitoring |
| FSC-171 | Live remote log viewer with filtering and search |
| FSC-172 | Create archives on the server |
| FSC-173 | Preview and safely extract server archives |
| FSC-174 | Browse and search archive entries without extraction |

## Navigation fix (completed)

FSC-175 keeps breadcrumb names intact in both panels. Keep `/` visible and clickable
to open the panel's root directory. Move ancestor names into the overflow menu and
allow horizontal scrolling when the current name exceeds the available width.

## About dialog (completed)

FSC-187 keeps the title FreeSCP and starts the fork version at 1.0.0. Show the fork
version, build and source revision separately from the base version.

## Login dialog (completed)

FSC-188 moves site and folder properties to the right pane, keeps technical
settings under Advanced and separates global management from selection actions.
The login dialog automatically restores its size and the adjustable site list width.


## Phase 16 — Automation and integration (completed)

| ID | Scope |
|---|---|
| FSC-178 | Command-line interface |
| FSC-179 | Scripted uploads and downloads |
| FSC-180 | Scripted synchronization with preview |
| FSC-181 | Opt-in background scheduler |
| FSC-182 | Unified automation task overview |
| FSC-183 | Opt-in outgoing webhooks |
| FSC-184 | Notification rules by event, profile and channel |
| FSC-185 | Linux desktop launch and file manager actions |
| FSC-186 | Portable configuration directory |

## Phase 17 — Product readiness and release checks (completed)

| ID | Scope |
|---|---|
| FSC-190 | Opt-in updates from verified fork packages |
| FSC-191 | Stable, Beta and Dev release channels |
| FSC-192 | Version history and release notes |
| FSC-193 | Reviewable redacted diagnostic bundle |
| FSC-194 | Consent-based crash reports |
| FSC-195 | Keyboard and accessibility support for core workflows |
| FSC-196 | Responsiveness with large directories and queues |
| FSC-197 | Long-running reliability and recovery tests |
| FSC-198 | Offline user guide and contextual help |
| FSC-199 | Release checks for installation, updates and removal |

Only releases from anli-xsigns/FreeSCP are eligible for updates. Automated
release checks do not authorize publication. A .NET assembly and a dedicated
Nautilus extension remain outside this scope.

## Phase 18 — Usability and navigation (completed)

| ID | Scope |
|---|---|
| FSC-202 | Consistent context menus and dialogs |
| FSC-203 | Global search for sites, commands and settings |
| FSC-204 | Independent inline filters for file panels |
| FSC-205 | Named searches and reusable panel filters |
| FSC-206 | File and directory favorites |
| FSC-207 | Recent files and directories by connection |
| FSC-208 | Restore selection on directory return |
| FSC-209 | Restore per-directory scroll position |
| FSC-210 | Handle missing paths during synchronized browsing |
| FSC-211 | Directory completion in the editable path bar |
| FSC-212 | Copy or move by dropping on breadcrumb segments |
| FSC-213 | Per-directory column and view settings |

## Completed phases 19–25

The following groups organize the archived work by feature. A range includes
both endpoints. Separate entries below cover changes spanning several phases.

| Phase | IDs | Delivered scope |
|---|---|---|
| 19 · File operations | FSC-215–FSC-218 | Undo supported actions, action history, macOS Trash and remote retention rules |
| 19 | FSC-219–FSC-224 | Colors, local notes, protected directories, production write approval, bulk deletion review and batch property previews |
| 20 · Transfers | FSC-225–FSC-228 | Parallel FTP and FTPS, concurrency control, optional integrity checks and scheduled bandwidth profiles |
| 20 | FSC-229–FSC-231 | Speed graphs, queue duration estimates and individual start times |
| 20 | FSC-232–FSC-233 | S3 prefix operations, object properties, tags and versions |
| 21 · Server management | FSC-234–FSC-237 | Proxy-aware terminal, dashboards, server comparisons and processes |
| 21 | FSC-238–FSC-241 | Service inspection and control, containers and live logs |
| 21 | FSC-242–FSC-245 | Crontab, mounts, capacity comparisons and dashboard customization |
| 22 · Deployments | FSC-246–FSC-249 | Local Git status, changes since a commit, environment profiles and deployment previews |
| 22 | FSC-250–FSC-255 | Backups, rollback, hooks, history, multiple destinations and result checks |
| 23 · Connections | FSC-256–FSC-258 | SMB, mounted NFS and multiple SSH jump hosts |
| 23 | FSC-259–FSC-264 | Azure Blob, Google Cloud Storage, OneDrive, Google Drive, Dropbox and Nextcloud features. The first five used simulated services for acceptance |
| 24 · Recovery and windows | FSC-265–FSC-270 | Unsaved edits, restored files, crash recovery, network changes, offline queue and cached listings |
| 24 | FSC-271–FSC-274 | Independent windows, moving tabs, workspaces and display layouts |
| 25 · Editor | FSC-275–FSC-279 | Tabs, docking, side-by-side editing, multi-file search and regular expressions |
| 25 | FSC-280–FSC-286 | Indentation, folding, change markers, local history, restore, external formatters and structured data checks |

## Cross-phase work

| IDs | Delivered scope |
|---|---|
| FSC-189, FSC-200–FSC-201, FSC-214 | Earlier roadmap revisions for phases 16–18 |
| FSC-287–FSC-288 | Resume after macOS LAN consent and creation actions in toolbars |
| FSC-289–FSC-291 | Build selection and native window titles. Sidebar supports normal cold launch. Its extra window action requires a running app |
| FSC-292–FSC-297 | Session folders on both sides, German discard action, toolbar sizing, connection fields and transfer preset selection |
| FSC-298–FSC-301 | Drag feedback and drops on parent and child directories in either panel |
| FSC-302–FSC-306 | Background disk usage, saved analyses, shared recursive size results, cancellation and connection-specific startup paths |
| FSC-307–FSC-310 | History navigation, rename selection and cross-panel drop destinations and modifiers |
| FSC-311–FSC-319 | Inline rename and creation, link targets, keyboard focus, sequential renaming and numeric sorting |
| FSC-320–FSC-322 | Credential recipients, host keys, file name handling, link safety, concurrent connections and log rotation |
| FSC-323–FSC-324 | Review possible SFTP moves and select individual synchronization changes |
| FSC-325–FSC-329 | Transfer masks, color rules, mask editor, natural folder sorting and remote creation permissions |
| FSC-330–FSC-332 | Dock job counts, public-key installation via SCP and bundled rclone |
| FSC-333 | Optional WinSCP-compatible SFTP file encryption |

## Phase 26 and outstanding work


| ID | State | Scope |
|---|---|---|
| FSC-334 | In review | Reconcile this snapshot with the planning records |
| FSC-335 | In progress | Optional reversible percent encoding of incompatible names |
| FSC-336 | Approved | Review planned copy and move operations |
| FSC-337 | Approved | Resolve target conflicts in batches |
| FSC-338 | Approved | Compare required space with available capacity |
| FSC-339 | Approved | Back up only files that will be overwritten |
| FSC-340 | Approved | Itemized transfer reports |
| FSC-341 | Approved | Retry failed files within directory jobs |
| FSC-342 | Approved | Prepare and verify production updates for the fork |

## Current differences from WinSCP

- FSC-044 supplies named transfer presets and one-time overrides. FSC-121
  previews incompatible names and collisions. Reversible encoding remains
  open under FSC-335.
- FSC-122 uses local system type names and standard icons. Remote metadata
  does not require downloading files.
- FSC-190–FSC-192 provide opt-in verified fork updates and channel selection.
  FSC-199 tested release candidates. Production activation is a separate
  decision. See [update requirements](UPDATES.md) and FSC-342.
- FSC-210 offers to create missing synchronized paths and handles refusal
  and access errors.
- FSC-225 allows parallel FTP and FTPS transfers within connection limits.
- FSC-232 supports S3 folder operations via object copies. Moving a prefix
  is a sequence of copies and deletions without atomic directory rename.
- Recursive SCP permission changes use a directory-first traversal when
  adding execute permission to directories.
