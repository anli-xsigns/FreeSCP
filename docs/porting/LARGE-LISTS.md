# Large listing benchmark (FSC-196)

Build test_sync_ui with FREESCP_DELETE_TESTS enabled. From the repository
root run the following command. It creates a disposable profile, uses the
offscreen plugin and never contacts an external host.

```sh
python3 native/ui-qt/tests/loadpanel.py native/build/ui-qt/test_sync_ui
```

For a single load comparison append `--baseline`. To reproduce the old
behavior use a5165c6f with only the test driver, its include in main.cpp
and the Python wrapper from this change. Run both builds with the same
compiler, configuration and Qt. This benchmark is opt-in and has no effect
on normal builds or on CI timing.

## Measurement boundary

The synthetic session returns 100,000 deterministic engine entries in a
permuted order. Timings include copying them from the fixture, filtering,
sorting, updating the real file table and painting the viewport. They exclude
filesystem enumeration and network latency. External wait is zero. The queue
uses the application model, job IDs, progress cells and totals for 10,000
synthetic copies. A second thread posts Down events at 15 ms intervals.
Latency includes waiting for the GUI thread and dispatch to the view.
The paint probe records the first viewport paint with rows. Completion
includes a forced repaint. The high water mark covers the whole process.

The repeated test checks selection after sorting, filtering and refresh,
a nested path switch before a late listing returns, queue identity, order,
totals, and retirement of cancelled rows. Synthetic terminal states isolate
the cost of clearing large groups. The separate tabs.py jobs fixture tests
actual cancellation, retry, ordering and pause/resume with loopback FTP.

Use three full warm-up passes, then ten repetitions. Log all 13 resident
memory samples after two seconds idle, including the cold value. In pilot
runs the allocator retained additional pages through the third pass, so
a single cold pass did not represent steady-state memory. The threshold
compares the final idle sample with the third, with no more than 10% growth.
The fixture also checks that the original models are empty, their number
has not grown and no running or pending jobs remain.

## Reference run on 2026-12-26

Apple M5 Pro, 24 GiB RAM, macOS 27.0.1 arm64, Qt 6.12.1, Ninja default
configuration without a build type. First pass on each version, times in ms.

| Model | Version | First row | Complete | Input p95 | Process peak KiB |
| --- | --- | ---: | ---: | ---: | ---: |
| Directory | a5165c6f | 798 | 800 | 795 | 379472 |
| Directory | FSC-196 | 120 | 125 | 135 | 145392 |
| Queue | a5165c6f | 50 | 52 | 93 | 379472 |
| Queue | FSC-196 | 50 | 52 | 104 | 205824 |

Over 13 passes, the highest per-pass p95 was 162 ms for files and 104 ms
for jobs. Peak RSS was 208624 KiB. Idle RSS was 142768 KiB cold, 208560 KiB
after warm-up and 208528 KiB after ten further repetitions. These timings
characterize presentation of decoded entries on this machine. They do not
bound end-to-end times for remote or local directory reads.
