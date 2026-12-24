#!/bin/bash
# Invoked by macos-vm.py only inside the disposable guest.
set -euo pipefail
export PATH=/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin
case "${1:-}" in
  probe)
    test "$(uname -m)" = arm64
    sw_vers
    test ! -e /Users/Shared/fsc-prior-boot
    touch /Users/Shared/fsc-prior-boot
    test ! -e "$2"
    test ! -e "$3/.ssh"
    test ! -e "$3/Library/Keychains"
    test ! -e "/Volumes/My Shared Files"
    test -z "${GITHUB_TOKEN:-}${GH_TOKEN:-}${ACTIONS_RUNTIME_TOKEN:-}"
    mounts=$(mount)
    if grep -q virtiofs <<< "$mounts"; then exit 1; fi
    # The NIC is already wired to an isolated socket. Disable it in the guest too.
    sudo -n /sbin/ifconfig en0 down
    nic=$(/sbin/ifconfig en0)
    if grep -Eq '(<|,)UP(,|>)' <<< "$nic"; then exit 1; fi
    routes=$(netstat -rn -f inet)
    echo "$routes"
    if grep -Eq '^default|[[:space:]]en[0-9]+([[:space:]]|$)' <<< "$routes"; then exit 1; fi
    command -v nc
    for target in 10.0.0.1 172.16.0.1 192.168.1.1 169.254.169.254 1.1.1.1 fd00::1 2606:4700:4700::1111; do
      if nc -nz -G 1 "$target" 443; then
        echo "unexpected route or connection to $target"
        exit 1
      fi
    done
    arch -x86_64 /usr/bin/true
    cmake --version
    xcrun clang --version
    echo "PASS fresh guest, host canary absent, no shares, network isolated, Rosetta ready"
    ;;
  build)
    test -f /Users/Shared/fsc-prior-boot
    mkdir /tmp/fsc
    cd /tmp/fsc
    tar xf /tmp/source.tar
    mkdir native/build-deps
    tar xzf /tmp/deps.tar.gz -C native/build-deps
    native/scripts/build-macos-universal.sh
    cd native/build-universal
    ctest --output-on-failure --no-tests=error
    for testbin in rtlcompat/test_{rtlcompat,format,wintime} ui-qt/test_uilogic; do
      arch -x86_64 "$testbin"
      echo "PASS x86_64 $testbin"
    done
    for cpu in arm64 x86_64; do
      shot="/tmp/fsc-$cpu.png"
      test ! -e "$shot"
      arch -"$cpu" env WINSCP_NO_AUTOLOGIN=1 WINSCP_SHOT="$shot" dist/FreeSCP.app/Contents/MacOS/winscp-qt
      test -s "$shot"
      arch -"$cpu" dist/winscp-harness no-such-host.invalid 22 a b >"/tmp/h-$cpu" 2>&1 || true
      grep -q 'does not exist' "/tmp/h-$cpu"
      echo "PASS $cpu launch and harness"
    done
    ;;
  *) exit 2 ;;
esac
