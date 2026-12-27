# Eight-hour scheduling and SFTP recovery run

The full run on commit c4940cb6b6be367f8a61777ea9dbe462cbe637a5
(base 21fee07ca0fa37c0d5bf2023d29426cccc3b0bfc) passed on Darwin 27.0.0
arm64 with AsyncSSH 2.21.1. The clock ran for 28,800 monotonic seconds
from 2026-12-26 21:16:51 UTC to 2026-12-27 05:16:52 UTC. Idle sleep was
inhibited for this run. This does not measure recovery from host sleep.

- Test executable SHA-256 `e8248e0a653af4270c0f9430674f126603620c5c4f8d87140b5232d928607aaa`
- Timestamped output SHA-256 `dce0e5bc33a2b5493e2afd8f1e6a95232d6ba168bbdc5d9609196837d53df022`

## Results

All 480 consecutive one-minute slots completed once. A resident Qt offscreen
process synchronized the local pair. It stopped cleanly after slot 240 and
reloaded the saved schedule at 01:16:56 UTC. Slot filenames, contents and
inode checks showed no missed slots or repeated replacements.

Separately, 48 one-MiB uploads and downloads ran every ten minutes against
a loopback SFTP server. The listener restarted at 21:26:54 UTC with the same
host identity. Downloads 000, 008, 016, 024, 032 and 040 lost their connection
on purpose. All six returned code 9 without publishing a partial file. Each
explicit retry succeeded. Every round verified the SHA-256 inventory, single
writes and zero remaining connections. No unexpected failures or stalls.
Final source and mirror inventories matched. Both app processes exited cleanly,
no sessions, .filepart, .tmp or .lock files remained and the temporary home
was removed.

Resident app RSS ranged from 20,928 to 74,944 KiB. CPU time is cumulative
for that process and resets on restart. These samples exclude the separate
CLI and server processes.

| Slot | RSS KiB | CPU seconds |
| --- | ---: | ---: |
| 1 | 74560 | 0.19 |
| 120 | 26624 | 7.51 |
| 240 | 26448 | 19.18 |
| 241 | 73296 | 0.19 |
| 360 | 37152 | 16.84 |
| 480 | 37440 | 38.39 |

## Reproduction

Build native with FREESCP_DELETE_TESTS=ON, including test_sync_ui and
freescp-bridge-cli. Install AsyncSSH 2.21.1 in a test environment. From the
repository root run the following with Python assertions enabled.

    caffeinate -i python3 -B native/ui-qt/tests/soak.py native/build/ui-qt/test_sync_ui

The optional --probe runs for 85 seconds and cannot certify the long run.
After integrating main at 24aa42a7024bf888b032824f9efa606e55b37ba9 the
integration checks use the short probe and the local regression suite.
The eight-hour result applies only to the exact executable above.
