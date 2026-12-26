# FreeSCP command line

Use the executable inside the macOS bundle (Contents/MacOS/winscp-qt) or the
Linux executable. No display server, running GUI or network access is required
for these commands.

    winscp-qt --help
    winscp-qt --version --json
    winscp-qt --check-profile 'Work server' --json
    winscp-qt --check-profile 'id:4c0e11d1-a642-4bfd-be29-d16abc024d23'

Append --json to emit one UTF-8 JSON object on stdout, including on failure.
Schema 1 always contains integer schema and code and a stable English status.
Version adds version, build and revision strings. Help adds usage. Without JSON,
successful output goes to stdout and errors go to stderr.

| Exit | Status | Meaning |
|---|---|---|
| 0 | help, version, ready | Requested information or readable profile metadata |
| 2 | usage | Unknown option, malformed reference or wrong argument count |
| 3 | missing | No matching profile |
| 4 | ambiguous | More than one match |
| 5 | locked | Store locked or interactive credential access required |
| 6 | invalid | Unreadable store or invalid endpoint, protocol or port |

A bare name or name:NAME matches normalized Unicode case-insensitively.
Use name: for leading hyphens and literal prefixes. Use id:UUID to disambiguate.
The check reads the normal profile store without login, migration, password
prompts, keychain access or writing a missing ID. Master-protected stores and
profiles requiring encrypted or keychain credentials conservatively return
locked. Ready does not assert reachability, server trust or authentication.
Never pass passwords on the command line.

Run ctest -R command_line --output-on-failure in the build directory. The
test uses the production executable for help, version and argument rejection
and an isolated build of the same entry point for temporary profile fixtures.

## Upload and download

    winscp-qt --upload 'Work server' './-local notes' '/inbox/Notes' --json
    winscp-qt --download 'Work server' '/outbox/Reports' './Reports' --execute --json

Give one job per invocation. The two paths name the exact source and target,
including the top-level file or directory name. The remote path must be
absolute. Local relative names use the caller's working directory. Quote
spaces in the shell. Leading hyphens in path positions are literal. Use
canonical paths without parent traversal, symbolic links or trailing slashes.
The destination parent must exist.

Default mode prints a plan without connecting or writing. Only --execute
starts a transfer. Put --overwrite before or after --execute to merge trees
and replace matching regular files. Without it an existing target stops the
job. Mismatched types and links are rejected. No destination-only items are
deleted. Successful files from a partial job remain in place. The limit is
100,000 entries and 128 nested levels.

Downloads use a temporary sibling directory. SFTP uploads stage a sibling
file and rename it after size verification. Other upload protocols require
--overwrite even for a new target because the same exclusive rename is
unavailable. Such uploads write directly and can leave partial data after
a failure. Use SFTP when exclusive publication is required.

The profile must work unattended with existing trust. A prompt for identity
or authentication ends the attempt. The process never accepts new host keys.
The JSON result includes direction, profile, source, target, conflict and
bytes (sum of completed file sizes). Preview and completed return 0.
Connection or untrusted returns 7, conflict 8, failed 9 and cancelled 10.
Earlier input, lookup and lock errors retain their codes. SIGINT and SIGTERM
request cancellation. A nonzero result can include completed files.

Run tests/clitransfer.py with test_sync_ui as its argument in a Python
environment with AsyncSSH. The test uses an isolated home, a random loopback
port and an ephemeral server key. The CTest name is sync_cli_transfer.

## Synchronize a saved pair

    winscp-qt --sync 'Daily files'
    winscp-qt --sync 'Daily files' --execute PLAN
    winscp-qt --sync 'Daily files' --execute PLAN --allow-delete

Use the saved name or id:UUID. This command always prints schema 1 JSON.
Inspect direction, exclusions, changes and deletes. Pass the exact plan value
from the preview to --execute. The preview leaves both directory trees and
sync history untouched. It reads included files for content verification.
Remote checks can transfer the full data to temporary storage.

The plan binds the selected profile, rules, endpoints, directory identities,
included content and proposed actions. A fresh comparison must match before
execution. A deletion requires the profile's mirror or history setting and
--allow-delete. Never reuse approval after a nonzero result. Inspect both
sides and generate another preview. No rollback is attempted.

Local pairs and previously trusted SFTP connections with accessible unattended
credentials use the existing sync comparison and history. Remote profiles
require stable site IDs and matching saved endpoints. Missing roots and
unreadable or unsafe entries fail closed. No interactive login is attempted.

| Code | Status |
|---|---|
| 0 | preview, unchanged or changed |
| 2–6 | Invalid invocation, unresolved profile or unavailable pair |
| 8 | conflict or deletion-blocked |
| 9 | unreadable or failed |
| 10 | cancelled |
| 11 | partial, including a failure where completion could not be verified |
| 12 | stale plan |

Execution records the outcome in the sync log. Run cli_sync with CTest for
isolated local fixtures. The sync_cli_transfer fixture also checks saved SFTP
pairs, repeated runs, cancellation and a denied second transfer.

## Scheduled runs without a window

Save a schedule in the app. Select **Also run when FreeSCP is closed** to
authorize that pair for the signed-in user. The confirmation lists the profiles
authorized for background work. Use a stable installation path. macOS installs
org.freescp.schedule in the user's LaunchAgents directory. Linux uses the
freescp-schedule systemd user service and timer in the graphical session.
Moving the executable requires removing the service first.

Each invocation of --schedule-tick rechecks saved permissions and due times.
The foreground and background schedulers claim a slot under the same lock
before transferring files. Missed slots are skipped. A locked store,
unavailable trusted SFTP endpoint, changed binding or conflict pauses the
affected schedule for review. Check its status in the schedules dialog before
resuming. No unattended host approval, secret prompt or deletion is allowed.

Clear the background checkbox and save for app-only operation. Disable the
schedule to pause both modes. Remove background service revokes background
grants and removes only the matching service definitions. Existing schedules,
profiles, logs and unrelated login items remain.

CTest schedule_agent uses a disposable home and simulated clock. It writes
and inspects real service definitions, substitutes registration in the test
binary and dispatches independent processes including a concurrent foreground
tick. tests/schedule.py covers calendar transitions and SFTP failures.

## Automated tasks

Open Commands → Automated tasks for the current schedules and the latest
500 executions recorded by the app, CLI and background service. Filter by
profile, start date and outcome. Schedule rows show the next slot. The
details for an executed transfer show paths and completed bytes. The
synchronization log button opens retained records linked to the selected run.

Pausing affects future slots. Resuming calculates a new slot, and the
scheduler revalidates its binding before it runs. Cancellation is cooperative
at transfer or step boundaries and addresses one run ID. It cannot undo files
already written. A run whose process exited without a result is interrupted.

Run again requests a new comparison or transfer preview and confirmation.
Resolve deletions in the synchronization dialog. Workflow retries require
the original active connection and a fresh workflow preview. Sensitive
labels and paths are masked and cannot be used for an automatic retry.

The automation CTest exercises the UI filters and targeted cancellation in
a disposable offscreen profile. schedule_agent, tests/workflows.py and
tests/clitransfer.py check persisted outcomes and associated log IDs.

## HTTPS webhooks

Commands → Webhook settings configures a single HTTPS destination. Use a URL
without user information, query parameters or fragments. Keep credentials
out of the path. Bearer tokens are optional and stored only in the system
credential store under the exact destination. An unavailable protected
credential prevents delivery. No automatic subscription is enabled.

Select events and enable delivery explicitly. Send test event posts a sample
to the displayed destination only when clicked. It does not execute a job.
The body contains eventId, runId, time (UTC epoch milliseconds) and status.
It contains no job names, file paths, diagnostic text or credentials.

The sender verifies TLS, refuses redirects and uses a two-second attempt
deadline. Temporary errors, HTTP 429 and server errors allow two retries,
with the same event ID. Deduplicate by eventId. Delivery status appears
separately in Automated tasks. Notification failures never restart a job or
change its result. Background delivery requires the process to remain alive.

Run tests/webhooks.py with test_sync_ui and OpenSSL available. The fixture
uses loopback, a disposable certificate and an isolated profile.

## Notification rules

Use Commands → Notification rules to add or update a rule, review the list and save.
Cancel discards edits. Select a saved connection, sync pair, project workflow or all
profiles and one event (success, failure, conflict or unlock required). A lock
that prevents identifying the connection can only match all profiles.

Matching rules combine desktop messages, the first selected sound and the
configured HTTPS destination once per run. Delivery retries reuse one event ID.
A webhook requires an enabled destination and the event selected in Webhook
settings. After the first save only explicitly selected rules can send it.
Changing the destination requires selecting it again. Existing local sync
alerts remain the fallback for unmatched runs. Desktop delivery and sound
depend on the user session. Check Automated tasks for the actual job result.

## Portable profiles

Pass `--portable "/path/to/profile"` first, either alone for the desktop or
before a command such as `--check-profile Example`. Use an existing, trusted,
private writable directory. The app probes access before opening it. Invalid
profiles exit with code 2 and a diagnostic on stderr. The status bar shows
the active directory. Starting without the option selects the normal store.

Settings live in Portable/WinSCP.ini. The state directory holds the queue,
history, recovery data and logs. Saved local start folders and SSH key paths
under the profile become relative to its root. External files stay external.
Check the profile indicator tooltip for missing references. FreeSCP never
copies the key file. Keep private keys outside the portable directory.

Without a master password, entered passwords are session-only. Portable mode
rejects plaintext saved site passwords and disables system keychain access.
Set up machine-specific credentials again on the target. Do not move a profile
while in use. The directory itself is not encrypted. Protect the medium.
Login registration, schedule service management and background ticks are disabled.
