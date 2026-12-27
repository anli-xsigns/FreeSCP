#!/bin/bash
# Only via the isolated Tart guest. No host or shared folders.
set -euo pipefail
[[ $(sysctl -n kern.hv_vmm_present) = 1 && -f /tmp/freescp-qualification.tgz ]]
work=$(mktemp -d)
cd "$work"
tar xzf /tmp/freescp-qualification.tgz
for slot in previous candidate; do
  echo "$slot package $(shasum -a 256 "$slot.zip" | cut -d' ' -f1)"
  ditto -x -k "$slot.zip" "$slot"
  mv "$slot/FreeSCP.app" "$slot.app"
done
mkdir -p profile/Portable Applications
printf '[sites]\nTest\\host=127.0.0.1\n[qualification]\nkeep=42\n' >profile/Portable/WinSCP.ini
echo other >foreign
export QT_QPA_PLATFORM=offscreen FREESCP_KEYCHAIN=off FREESCP_LANGUAGE=en_US
export WINSCP_SETTINGS_ORG=Qualification WINSCP_QUERY_ANSWER="Connect Once"
export QT_QPA_PLATFORM_PLUGIN_PATH="$work/oldplugins"
app=Applications/FreeSCP.app
binary="$app/Contents/MacOS/winscp-qt"
check() {
  codesign --verify --strict --deep "$app"
  "$binary" --version --json
  "$binary" --portable "$work/profile" --check-profile Test --json | grep -q ready
  "$binary" --help | grep -q -- '--upload'
}
mv previous.app "$app"
check
mv "$app" rollback.app
cp -R candidate.app damaged.app
printf 'bad' >>damaged.app/Contents/MacOS/winscp-qt
if codesign --verify --deep --strict damaged.app 2>/dev/null; then exit 41; fi
echo 'PASS damaged copy rejected'
export QT_QPA_PLATFORM_PLUGIN_PATH="$work/plugins"
mv candidate.app "$app"
check
/usr/bin/arch -arm64 "$binary" --version --json
if /usr/bin/arch -x86_64 /usr/bin/true 2>/dev/null; then
  /usr/bin/arch -x86_64 "$binary" --version --json
else echo 'NO Intel runtime'; fi
WINSCP_UITEST=guide-check "$binary" >guide.log 2>&1 || { tail -c 420 guide.log;exit 1; }
grep 'PASS guide' guide.log
ssh-keygen -q -t ed25519 -N '' -f "$work/host"
ssh-keygen -q -t ed25519 -N '' -f "$work/client"
echo 'test bytes' >"$work/sample"
cat >config <<CONFIG
HostKey $work/host
PidFile $work/sshd.pid
ListenAddress 127.0.0.1
Port 2277
PasswordAuthentication no
PermitRootLogin no
AllowUsers $(id -un)
AuthorizedKeysFile $work/client.pub
DisableForwarding yes
Subsystem sftp internal-sftp -d $work
CONFIG
sudo -n /usr/sbin/sshd -f "$work/config"
WINSCP_SHOT="$work/start.png" WINSCP_AUTOCONNECT="127.0.0.1:2277:$(id -un)::sftp:$work/client" WINSCP_AUTOXFER=sample "$binary" >run.log 2>&1 || { tail -c 420 run.log;exit 1; }
test -s start.png
cmp sample /tmp/dlq/sample || { tail -c 420 run.log;exit 1; }
echo 'PASS login and SFTP'
mv "$app" removed.app
export QT_QPA_PLATFORM_PLUGIN_PATH="$work/oldplugins"
mv rollback.app "$app"
check
mv "$app" removed-previous.app
test ! -e "$app"
grep -q keep=42 profile/Portable/WinSCP.ini
test "$(cat foreign)" = other
echo 'PASS fixture install, update, rollback and removal'
