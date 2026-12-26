# Context commands

FSC-202 covers the two file tables, session tabs and transfer queue.
Each popup operates on the clicked target. An existing row selection survives
a click inside it. The tables below record the previous commands and the
corresponding current paths. Order within a surface runs from the target or
inspection commands through editing and management to a final group for
properties or closing. Empty groups are suppressed. The displayed shortcuts
come from the active configuration. A popup never registers a second binding.

## File table

The accessibility CTest traverses the local menu with zero, one and two
files selected in both languages. It changes Open to F12, clears Delete,
checks all 19 local top-level entries and the three creation entries,
and cancels with Escape. Additional integration fixtures are named below.

| Previous action | Current group and condition | Test |
| --- | --- | --- |
| Preview, Open, Open with, Edit | Inspect, exactly one regular file selected. Open with lists available editors. | accessibility |
| Download, Upload, Copy | Copy (Upload / Download), any items. Direction follows the active pane. Destination and count appear before confirmation. | accessibility F5 |
| Copy to another server, Move to another server | Transfer, remote pane with selection. Destination is chosen separately. | servercopy.py, servermove.py |
| Duplicate, Move To | Transfer within directory, selection required | accessibility |
| Delete, Rename | Change selection, one or more items. Multiple names open batch rename. Existing delete and trash checks apply. | accessibility (availability only) |
| Edit link target | Change selection, one editable link | links.py |
| New File, Directory, Link | New submenu, current directory | accessibility, links.py |
| Copy, Cut, Paste | Clipboard group, selection for copy and cut, owned file clipboard for paste | clipboard.py |
| Copy Path to Clipboard | Paths, any selection | accessibility |
| Compare Files | Comparison, one file with both panes visible | accessibility |
| Calculate Directory Sizes | Storage, selected directories or all directories if none selected | accessibility |
| Analyze storage usage, Recalculate folder | Storage, single folder or current directory. Recalculate requires an existing scan covering the target. | accessibility, storage tests |
| Properties | Final group, any selection | accessibility |

## Session tab

| Previous action | Current group and condition | Test |
| --- | --- | --- |
| Tab Color, Rename Tab | Target tab, including inactive tabs. Empty title resets the label. Escape keeps the existing title. | tabs.py color rename, accessibility |
| Duplicate Connection | Connected session while idle | tabs.py duplicate |
| Pin Tab, Unpin Tab | Organization, while idle | tabs.py pin |
| Reopen Closed Tab | Organization, when history exists. Shared with Tabs menu. | tabs.py reopen |
| Close Tab | Closing permitted by scheduler. The shortcut targets the active tab only. Pinned tabs require confirmation. | tabs.py close pin |
| Close Other Tabs, Close All Tabs | Closing permitted and at least one affected unpinned tab. Existing outstanding-transfer prompt remains. | tabs.py close pin |

## Queue

| Previous action | Current group and condition | Test |
| --- | --- | --- |
| Copy paths | First command on a valid row, includes the selection | tabs.py jobs |
| Pause, Resume | Transfer state permits the change. Resume also requires the global queue to run. | tabs.py jobs |
| Retry | Failed or cancelled job that supports retry | accessibility, tabs.py jobs |
| Move up, Move down | Waiting jobs with room to move in the indicated direction | tabs.py jobs |
| High, Normal, Low | Waiting jobs whose priorities would change | tabs.py jobs |
| Cancel | Cancellable job status | tabs.py jobs |
| Remove | At least one job no longer running or cancelling | accessibility, tabs.py jobs |

Queue selection commands reuse the toolbar actions. Pause all, resume all,
retry all failed and clearing finished jobs stay on the queue controls.
Global shortcut settings remain in Preferences. The table records coverage
of the command surfaces. The inventory check does not execute every destructive
action against real data.

FSC-206 adds Add/Remove favorite after Properties for one selected file or folder.

FSC-219 adds Color label for one or more selected entries. Markers are stored in local settings only.
