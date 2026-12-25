#!/bin/bash
# Always create a fresh private session bus, home, runtime and collection.
set -euo pipefail
if [[ ${1:-} != --inside ]]; then
    base=$(mktemp -d)
    trap 'rm -rf -- "$base"' EXIT
    unset GNOME_KEYRING_CONTROL DBUS_SESSION_BUS_ADDRESS DISPLAY WAYLAND_DISPLAY
    export HOME="$base" XDG_RUNTIME_DIR="$base" XDG_CONFIG_HOME="$base/config" XDG_DATA_HOME="$base/data"
    export QT_QPA_PLATFORM=offscreen FREESCP_KEYCHAIN=default
    touch "$base/.secret-test"
    dbus-run-session -- bash "$0" --inside "$@"
    dbus-run-session -- bash "$0" --inside "$1" reopen
    exit
fi
shift
test -f "$HOME/.secret-test"
unlock() {
    printf %s test-only | gnome-keyring-daemon --unlock --components=secrets >/dev/null
}
unlock
if [[ ${2:-} == reopen ]]; then timeout 20 "$1" delete; exit; fi
for step in seed failure migrate restart; do timeout 20 "$1" "$step"; done
if grep -r -q synthetic "$XDG_CONFIG_HOME"; then exit 1; fi
if [[ $# == 2 ]]; then
    export WINSCP_SETTINGS_ORG=FreeSCP-Secret-AppImage QT_QPA_PLATFORM=xcb
    check_app() {
        echo "Checking packaged ${1%%|*}"
        WINSCP_UITEST="$1" timeout 60 xvfb-run -a "$image" --appimage-extract-and-run >> "$HOME/report" 2>&1
    }
    image=$2
    check_app 'savesite|fixture|127.0.0.1:2222:winscp:winscp123|synthetic-proxy|synthetic-tunnel'
    grep -q 'fixture ok=1' "$HOME/report"
    grep -rq 'keychain:' "$XDG_CONFIG_HOME/$WINSCP_SETTINGS_ORG"
    check_app 'renamesite|fixture|renamed'
    grep -q 'fixture -> renamed ok=1' "$HOME/report"
    check_app 'connectsite|renamed;mainstatus'
    grep -q "protocol='SFTP" "$HOME/report"
    check_app 'deletesite|renamed'
    if grep -rEq 'winscp123|synthetic-' "$XDG_CONFIG_HOME" "$HOME/report"; then exit 1; fi
    export QT_QPA_PLATFORM=offscreen
    echo 'PASS packaged login, rename, restart and redaction'
fi
DBUS_SESSION_BUS_ADDRESS=unix:path="$HOME/no-service" timeout 20 "$1" absent
gdbus call --session --dest org.freedesktop.secrets --object-path /org/freedesktop/secrets \
    --method org.freedesktop.Secret.Service.Lock "['/org/freedesktop/secrets/collection/login']" >/dev/null
timeout 25 "$1" locked
