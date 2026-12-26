#!/bin/bash
# Disposable macOS guest only, after provisioning a signed starter and two
# signed, non-interactive fixture apps in the guest's managed versions tree.
set -eu
test "${1:-}" = --disposable-guest
test "$(sysctl -n kern.hv_vmm_present)" = 1
test "$#" = 3
starter="$HOME/Applications/FreeSCP Starter.app"
link="$HOME/Applications/FreeSCP.app"
test ! -e "$link" && test ! -L "$link" || exit 1
if pgrep -x winscp-qt || pgrep -x FreeSCPStarter; then exit 1; fi
for target in "$2" "$3/"; do
    test -d "$target"
    ln -s "$target" "$link"
    open -n "$starter"
    for i in {1..100}; do
        if pgrep -x winscp-qt >/dev/null && ! pgrep -x FreeSCPStarter >/dev/null; then break; fi
        sleep .1
    done
    if pgrep -x FreeSCPStarter; then exit 1; fi
    pid="$(pgrep -x winscp-qt)"
    test "$(ps -p "$pid" -o comm=)" = "${target%/}/Contents/MacOS/winscp-qt"
    "$starter/Contents/MacOS/FreeSCPStarter" --observe
    echo "PASS $target (PID $pid), no lingering starter"
    osascript -l JavaScript -e 'ObjC.import("AppKit");$.NSRunningApplication.runningApplicationsWithBundleIdentifier("org.freescp.app").objectAtIndex(0).terminate'
    sleep 2
    if pgrep -x winscp-qt; then exit 1; fi
    unlink "$link"
done
