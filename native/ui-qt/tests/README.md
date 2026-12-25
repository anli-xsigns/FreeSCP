# Synchronization regression tests

From an existing Qt build, run these commands in the repository root (the directory containing `native/`).

```sh
python3 -m venv native/build/sync-venv
native/build/sync-venv/bin/python -m pip install -r native/ui-qt/tests/requirements-sync.txt
cmake -S native -B native/build -DFREESCP_SYNC_TESTS=ON \
  -DFREESCP_SYNC_PYTHON="$PWD/native/build/sync-venv/bin/python"
cmake --build native/build --target test_sync_ui test_localsync test_syncoptions test_syncsession \
  test_syncplanner test_localplanner test_synchistory test_syncdialogmodel test_syncpreviewmodel test_syncbaseline \
  test_syncrecovery test_scpretry test_verificationstream test_prefixcomparison --parallel 4
FREESCP_REQUIRE_SYNC_SERVERS=1 ctest --test-dir native/build -L sync --parallel 3 --output-on-failure
```

For a repeat run, use the last command. To include every CTest group, build all targets and omit `-L sync`. Use `-R '^sync_scp$'` to select just SCP. CTest records details in `native/build/Testing/Temporary/LastTest.log`.

- `prefixcomparison` tests the shared portion of interrupted uploads and downloads with in-memory readers. It distinguishes changed bytes from incomplete reads and verifies bounded local reads and remote draining.
- `verificationstream` checks the shared SCP/SFTP byte counter without Qt or a server. It covers empty and fragmented data, invalid lengths, extra blocks and consumer failures.
- `scpretry` checks the interrupted SCP source path, transfer direction, 64-bit sizes, folder pair isolation and cleanup. Prefix verification covers block boundaries, changed lengths and missing files.
- `syncrecovery` exits a child process after a local copy, before synchronization finishes. The next two-way comparison must restore a one-sided file and preserve unrelated folder histories. A failed local preflight must retain the original history.
- `syncbaseline` reopens a persisted folder history in temporary settings. It verifies that unreadable or incomplete snapshots block comparison, invalidate pending deletions and survive until an explicit reset.
- `syncpreviewmodel` checks lazy size formatting, local and remote labels, Unicode names and reset behavior with 100,000 synthetic rows. `syncsession` also rejects a stale preview even when the new comparison lists the same files.
- `syncdialogmodel` covers direction switches, exclusion validation, history hints and confirmation choices without widgets. All three integration suites also cancel pending deletions and check that editing exclusions invalidates the preview.
- `synchistory` uses in-memory trees to test changed contents, missing-path aliases, listing failures, exclusions, links and reset behavior.
- `localplanner` compares in-memory directory snapshots in both directions. It covers timestamp and type conflicts, mirror deletion order and protected paths.
- `syncplanner` checks deletion direction, eligibility, nested folder handling and missing history without Qt, disk access or a server.
- `syncsession` links only the synchronization core and Qt Core. It simulates stale previews, remote errors and history failures without a server.
- `syncoptions` checks existing profile and history keys, exclusion masks, deletion modes and reset isolation using temporary settings.
- `localsync` exercises local planning, symlinks, exclusions, history and filesystem changes between preview and apply.
- `sync_local`, `sync_scp` and `sync_sftp` run the same scenarios in fresh offscreen Qt processes. The separate `test_sync_ui` executable compiles the application with the test driver enabled. No test driver is linked into the desktop app.
- The local suite uses Python 3.9+ and Qt. SCP additionally needs a running Docker daemon with a Linux container on the same machine, network access to Alpine packages, and the `alpine:3.23` image (pulled if missing). SFTP uses AsyncSSH in the selected Python environment. Both servers listen only on loopback with disposable credentials. No Raspberry Pi, user profiles or existing SSH keys are required.
- Without `FREESCP_REQUIRE_SYNC_SERVERS=1`, an unavailable Docker daemon or missing AsyncSSH marks the corresponding test skipped. Use the strict command above to require both. Configure with `-DFREESCP_SYNC_TESTS=OFF` to omit the extra Qt executable and integration tests.

## Scenarios per backend

| Scenario | Checks |
| --- | --- |
| Mirror | Both one-way directions, saved delete option, protected files and nested folders |
| Profiles | Separate settings, empty masks, direction switching, history disabled |
| Timestamps | Winter and summer dates, real edits of equal size, repeated sync without changes |
| Reset | Cancel and confirm, invalidate stale preview, restart, restore missing trees, preserve other profiles |
| History | File and folder deletions, content conflicts, newly added children, excluded descendants |
| Recovery (SCP and SFTP) | Interrupt uploads and downloads after the first of three files, restart and compare both ways, restore one-sided files and folders, then verify a no-op sync |
| Partial (SCP and SFTP) | Interrupt a 4 MiB binary file in both directions, verify a proper prefix, inspect the one-way retry preview, recover in both directions and compare every byte |

The recovery scenario uses the engine progress callback in the test executable to exit at the start of the second file. The runner requires both the interruption marker and exit code 42, then checks the destination contents before restarting. The next comparison must skip the completed file, transfer the remaining two, preserve exclusions and propose no deletions.

The partial scenario exits during transfer. SFTP must transfer only the remaining bytes using the existing `.filepart` file. SCP restarts the whole file. An unrelated newer, shorter destination must still win the normal two-way comparison.

For SCP, the test also changes a single byte without changing size or modification time, first on the server and then locally after the preview. Each conflicting retry must stop before writing either side. The preflight streams the full remote file, comparing the shared prefix in chunks of at most 256 KiB. It requires an empty temporary placeholder and rejects a short or oversized response. The SCP transfer still restarts at byte zero. Bytes beyond the interrupted offset have no prior copy to compare against.

The history scenario checks deletion of an empty file and an unchanged multi-block binary file. A change in the final byte with identical size and timestamp must restore the edited file to both sides. SCP and SFTP compute remote verification digests while receiving the data and reject incomplete streams or nonempty temporary files.

The suite compares full directory trees and file contents. The SFTP server records file operations and byte counts. The SCP server has no SFTP subsystem and additionally verifies unchanged file metadata after a no-op sync. The history tests compare actual previews and confirm deletions only inside isolated fixtures.

### Queue reconnects (FSC-032)

Run \`python3 native/ui-qt/tests/tab_ssh.py native/build/ui-qt/test_sync_ui\`
with the sync test dependencies. The isolated server drops SFTP traffic mid-file.
Both directions must resume at a nonzero offset and finish byte-for-byte.
The fixture shortens the retry interval to 300 ms, checks increasing waits and
four connections at most per failing file, rejects a changed source, and checks
pause, cancel, removal, permission failures and preservation of a move source.
The queue uses the original session and checks file size and modification time.
An interrupted move requires inspection of both paths before a manual retry.

### Queue recovery (FSC-033)

Run `python3 native/ui-qt/tests/recovery.py native/build/ui-qt/test_sync_ui`
with the sync test dependencies. The fixture uses a private directory, multiple
offscreen processes and a loopback SFTP server. It cancels an atomic save,
damages a saved path, checks permissions and credential exclusion, kills the
test process during upload and checks recovery after an explicit Resume.
The test also covers profile replacement and rename, priority, retry count,
individual pause, offline removal, changed sources and an overwrite refusal.

Normal sessions use queue-v1.json under the per-user application data directory.
The file contains paths and settings in plain text and is owner-only. Editor
temporary files are excluded. The queue never logs in. Select the intended
connection before resuming. Restored moves retain the source for inspection.
Unverified partial files are left in place and a full restart needs confirmation.

### Navigation with active jobs (FSC-035)

The tab_ssh.py test throttles a single upload and download to 384 KiB/s.
During each it navigates both panels, switches to the local tab and a second
SFTP server and selects a different file. It checks deletion refusal, queues a
same-name download from that second server and verifies both contents, tab and
selection. The FTP jobs and close tests cover serial operation and tab guards.
If a separate connection cannot be opened, the foreground session remains
locked for that transfer. This also applies to moves, editor uploads and
interactive authentication. A paused FTP socket pump cannot handle navigation.

### Concurrent servers (FSC-036)

The SFTP fixture runs separate loopback servers with distinct host keys,
ports and accounts. It records the first and last nonzero payload offsets
with a monotonic timestamp on each server. The Slow upload interval must
overlap the Fast download interval. Both use nav.bin and identical tab
captions, with different payloads and destinations. Two more runs pause
and cancel one side, then interrupt an upload and confirm its overwrite
only after checking the session in the prompt. Both downloads must finish
byte-for-byte. FTP data transfers stay serialized. An interactive challenge
answer cannot be reused for a detached connection.

### Transfer limits (FSC-037)

Run `python3 native/ui-qt/tests/limits.py native/build/ui-qt/test_sync_ui`
in the sync Python environment. The script uses two loopback listeners,
two accounts sharing server A, a third on server B, and three separate
application processes. It measures non-overlap on A and simultaneous writes
on A and B, then changes limits in the queue dialog during the run.
The paused b1 job must wait while b3 takes its slot. Each result is checked
against its source. Zero in the server field clears that override.

### Live bandwidth limits (FSC-038)

Run `python3 native/ui-qt/tests/limits.py native/build/ui-qt/test_sync_ui --rates`
with the sync test dependencies. Three concurrent 24 MiB uploads use two
profiles. The test reads server file sizes for 30 seconds after startup,
then lowers, raises and clears limits on the same job. It checks the
original IDs and settings, and compares all three files byte-for-byte.
Run recovery.py separately to check a restored job's individual speed.

The queue and Preferences use KB/s (1024 bytes per second). Global and
profile limits share the available budget among active jobs. A job with
a lower cap leaves its spare share to the other jobs. Direct connections
keep their own runtime limit. The transfer dialog supplies the default
individual speed for new jobs. Changing one job in Limits does not change
this default. Clearing a limit leaves all other levels intact.
