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
