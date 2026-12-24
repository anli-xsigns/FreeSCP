"""Driver regression tests with a fake Tart CLI. No VM or network needed."""
import importlib.util
import os
from pathlib import Path
import signal
import subprocess
import tempfile
import unittest
from unittest.mock import patch

spec = importlib.util.spec_from_file_location("vm", Path(__file__).with_name("macos-vm.py"))
vm = importlib.util.module_from_spec(spec)
spec.loader.exec_module(vm)

FAKE = """#!/bin/sh
set -eu
case "$1" in
  clone) echo "$3" > "$TART_HOME/current" ;;
  set) ;;
  run)
    echo "$@" > "$TART_HOME/options"
    echo $$ > "$TART_HOME/pid"
    exec sleep 60 ;;
  exec)
    while ! test -s "$TART_HOME/pid"; do sleep 0.02; done
    case "$3" in
      fail) exit 1 ;;
      slow) exec sleep 20 ;;
      *) exit 0 ;;
    esac ;;
  stop) kill "$(cat "$TART_HOME/pid")" ;;
  list) if test -f "$TART_HOME/current"; then cat "$TART_HOME/current"; fi ;;
  delete) test "$(cat "$TART_HOME/current")" = "$2" && mv "$TART_HOME/current" "$TART_HOME/deleted" ;;
  *) exit 99 ;;
esac
"""


class Driver(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.root = Path(tmp.name)
        exe = self.root / "tart"
        exe.write_text(FAKE)
        exe.chmod(0o700)
        env = patch.dict(os.environ, PATH=str(self.root) + ":/bin:/usr/bin", TART_HOME=tmp.name)
        env.start()
        self.addCleanup(env.stop)

    def check_removed(self):
        self.assertEqual((self.root / "deleted").read_text(), (self.root / "removed").read_text())
        self.assertFalse((self.root / "current").exists())
        self.assertRegex((self.root / "options").read_text().strip(),
                         r"^run fsc-[a-f0-9]+ --no-graphics --no-audio --no-clipboard --no-usb-accessories --net-fd=\d+$")

    def test_success(self):
        vm.run_vm(self.root, lambda guest, send: guest("ok"), 10)
        self.check_removed()

    def test_failure(self):
        with self.assertRaises(subprocess.CalledProcessError):
            vm.run_vm(self.root, lambda guest, send: guest("fail"), 10)
        self.check_removed()

    def test_timeout(self):
        with self.assertRaises(subprocess.TimeoutExpired):
            vm.run_vm(self.root, lambda guest, send: guest("slow"), 2)
        self.check_removed()

    def test_abort(self):
        with self.assertRaises(InterruptedError):
            vm.run_vm(self.root, lambda *_: os.kill(os.getpid(), signal.SIGTERM), 10)
        self.check_removed()

    def test_reject_branch(self):
        with patch.object(vm, "git", return_value=vm.FORK):
            with self.assertRaises(ValueError):
                vm.validate("main")

    def test_reject_other_fork(self):
        with patch.object(vm, "git", return_value="unrelated"):
            with self.assertRaises(ValueError):
                vm.validate("a" * 40)


if __name__ == "__main__":
    unittest.main()
