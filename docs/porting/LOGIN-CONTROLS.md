# Login controls (FSC-188)

Compared with native/ui-qt/logindialog.cpp at 2d13fdf6b. Every row of the first
table previously lived in the same Manage and right-click menu. The right-click
shortcut is now reserved for opening and common tree operations. Manage remains
available from the keyboard. The underlying dialogs and stores are shared.

The last column records passing checks in tests/site_delete.cpp (including the
properties scenarios) and tests/site_rename.cpp. "Route" covers action wiring
and availability. Import, export and archive tests use the underlying parsers,
preview dialogs and temporary stores without automating native file pickers.

| Old command | Access now | Enabled for | Check |
|---|---|---|---|
| Import FileZilla, WinSCP or Cyberduck | Manage › Import and export | Any | XML, INI, bookmark preview and rejection |
| Import WebSSH JSON | Same group | Any | JSON fixture |
| Import SSH sessions | Same group | Any | OpenSSH fixture |
| New Folder | Manage, folder page and folder shortcut | New for root, single site or real folder | Root creation, nested paths |
| Duplicate | Manage and shortcut | One site | Copy and stored host |
| Transfer defaults | Transfer | One site | Route by site ID |
| Reset sync history | Transfer | One site with history | Route to existing per-site confirmation |
| Rename | Manage and shortcut | One site or real folder | Reopen, collision and cancellation |
| Remove from recent connections | Manage | Selected recent IDs | Selected entries removed |
| Clear recent connections | Manage | Nonempty history | Remaining entries cleared |
| Smart folders | Manage | Any | Preview, rename, delete and restart |
| Folder defaults | Folder | Real folder | Inheritance, override, reset, missing template |
| Connection templates | Manage | Any, copy from one saved site | Draft, conflicts, rename, remove and restart |
| Edit connections | Organization | Multiple | Port, local and remote paths, tags, preset, validation and preview |
| Edit tags | Organization | One or more | Mixed assignments, remove, cancel |
| Add to Favorites | Organization | At least one nonfavorite | Saved link and original |
| Remove from Favorites | Organization | At least one favorite | Remove link, retain profile |
| Open all sites in tabs | Folder, Manage and shortcut | Nonempty real subtree including filtered children | Returned original names |
| Move to | Organization, Manage and shortcut | One or more sites | Drag, menu and persistence |
| Delete | Manage and shortcut | Selected sites or real folder | Cancel, recursive delete, promotion, conflicts, mock credentials |
| Encrypted site backup | Manage › Backup and restore | Any, choose contents | Secret opt-in and authentication |
| Restore encrypted site backup | Same group | Any, valid archive | Protected restore and rollback |
| Find duplicate sites | Manage | One site | Merge conflicts, references, credentials |
| Export selected FreeSCP sites | Manage › Import and export | Selection or real folder | Scope, exclusions, round trip |
| Import FreeSCP sites | Same group | Any | Preview, conflicts, invalid input |
| Symbol submenu | Appearance | New draft or selected profiles | PC, server, terminal, cloud and default reset |
| Tab Color submenu | Appearance › Apply color immediately or multi color | Selected profiles | Mixed, reset and stored color |
| Folder Color submenu | Folder | Real folder | Blue, red and reset |
| Folder Symbol submenu | Folder | Real folder | Default folder, star, circle, diamond and reset |

Both color menus and the save-time combo enumerate the same choices in tabcolor.h
(no color, red, orange, yellow, green, teal, blue, purple, pink). Profile symbols
and menu colors apply directly to saved selections. New drafts and changes to
the combo and notes use Save. Folder defaults still initialize new sites via
New site in this folder. Keep draft carries manual overrides between folders.

| Former location | Access now and scope | Checked behavior |
|---|---|---|
| Session | Connection for single or new site | SFTP, SCP, FTP plain or explicit/implicit TLS, WebDAV HTTP/HTTPS, S3 HTTP/HTTPS |
| Host, port, user, password or passphrase and key picker | Connection, private key on SSH only | Metadata round trip, untouched protected fields |
| S3 endpoint, region, path or virtual host, token | Connection for S3 | Region and addressing persisted, transient token absent on reload |
| Advanced | Connection › Advanced, protocol-dependent pages unchanged | Timeout, agent choice, tunnel, proxy and both paths retained on edit |
| Session tab color | Appearance combo | Saved color, list and tab preview |
| Session notes and warning | Organization | Unicode notes, discard, cancel, save, restart |
| Save, Login, Close | Footer, Login also opens multiple sites | Prompt cancellation, saved data and returned sites |
| Test connection | Connection, nonempty host, single draft or site | Existing validation and credential guard retained |
| Search and tree | Resizable left side | Name, host, user, protocol, port, notes, tags, arrows and Escape |
| Return, double click, drag | Tree, also Open or Open in tabs from shortcut | Site and multi open, folder expansion, move |
| Shift or Alt with Delete or Backspace | Same tree action, widget scope | Shift-Backspace and cancellation, same four bindings |
| Fixed site column | Splitter next to search and tree | Long name, minimum window, status change and restart |

Advanced retains the same connection timeout, keepalive interval and mode,
passive FTP, text and filename options, proxy type, host, port, exceptions,
localhost, credentials, program and approval, SSH tunnel host, port, user,
password and key, Kerberos, agent, forwarding and identity, local and remote
directories and server time detection, sign, hours, minutes, seasonal adjustment
and reset. Its implementation is unchanged from the reference.

Build with FREESCP_DELETE_TESTS=ON and run test_site_delete and test_site_rename
offscreen. Repeat test_site_delete with TEST_PROPERTIES=1, FREESCP_LANGUAGE
en and de, TEST_SITE_FONT 13 and 17 and optional TEST_SITE_SHOTS set to an
absolute file prefix. The child process reopens the same temporary INI store.
