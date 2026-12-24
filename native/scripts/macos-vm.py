#!/usr/bin/env python3
"""Run from a trusted FreeSCP checkout. All application commands run in Tart."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
import signal
import socket
import subprocess as sp
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
BASE = "ghcr.io/cirruslabs/macos-sequoia-base@sha256:9221c8e58f8c16d20571fd17ea6ede7655cfb0256a9a5efc947bf81280949738"
PACKAGE = "FreeSCP-macOS-unsigned.tar"
FORK = "https://github.com/anli-xsigns/FreeSCP.git"


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            h.update(block)
    return h.hexdigest()


def git(*args):
    return sp.check_output(["git", "--no-replace-objects", *args], cwd=ROOT, text=True).strip()


def validate(commit):
    if git("remote", "get-url", "origin") != FORK:
        raise ValueError("unexpected fork")
    if not re.fullmatch("[0-9a-f]{40}", commit):
        raise ValueError("supply a full lowercase commit ID")
    if git("rev-parse", "--verify", commit + "^{commit}") != commit:
        raise ValueError("expected commit object")
    if not git("for-each-ref", "--contains", commit, "--format=%(refname)", "refs/remotes/origin/"):
        raise ValueError("commit not found in fetched fork history")


def interrupt(signum, frame):
    raise InterruptedError(f"signal {signum}")


def run_vm(out, action, timeout):
    """Use one private, unconnected Ethernet segment per clone."""
    name = "fsc-" + secrets.token_hex(6)
    (out / "vm-name").write_text(name + "\n")
    vm = None
    deadline = time.monotonic() + timeout
    with (out / "tart.log").open("wb") as log:
        def tart(*args, limit=None, **kwargs):
            remaining = deadline - time.monotonic()
            if remaining <= 0:
                raise TimeoutError("VM deadline exceeded")
            kwargs.setdefault("stdout", log)
            return sp.run(["tart", *args], check=True, stderr=log, stdin=kwargs.pop("stdin", sp.DEVNULL),
                          timeout=min(remaining, limit or remaining), **kwargs)

        def guest(*cmd, **kwargs):
            return tart("exec", name, *cmd, **kwargs)

        def send(path, dest, checksum):
            # Bound each agent exchange. Retry at a known offset so an interrupted
            # transfer cannot duplicate bytes. Verify the complete file in the guest.
            with path.open("rb") as stream:
                offset = 0
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    for attempt in range(3):
                        try:
                            tart("exec", "-i", name, "/bin/sh", "-ec",
                                 'dd of="$1" bs=1048576 seek="$2" 2>/dev/null', "receive",
                                 dest, str(offset), input=block, stdin=None, limit=30)
                            break
                        except (sp.CalledProcessError, sp.TimeoutExpired):
                            if attempt == 2:
                                raise
                            time.sleep(2)
                    offset += 1
            guest("/bin/sh", "-ec", 'echo "$2  $1" | shasum -a 256 -c -', "verify",
                  dest, checksum)

        signals = (signal.SIGINT, signal.SIGTERM, signal.SIGHUP)
        previous = {s: signal.signal(s, interrupt) for s in signals}
        try:
            tart("clone", BASE, name)
            tart("set", name, "--cpu", "6", "--memory", "8192")
            # The other endpoint neither forwards nor answers packets.
            sink, nic = socket.socketpair(socket.AF_UNIX, socket.SOCK_DGRAM)
            with sink, nic:
                fd = nic.fileno()
                vm = sp.Popen(["tart", "run", name, "--no-graphics", "--no-audio",
                                "--no-clipboard", "--no-usb-accessories", f"--net-fd={fd}"],
                              pass_fds=(fd,), stdin=sp.DEVNULL, stdout=log, stderr=log,
                              start_new_session=True)
                nic.close()
                for _ in range(90):
                    if vm.poll() is not None:
                        raise RuntimeError("Tart exited before guest startup")
                    try:
                        guest("/usr/bin/true", limit=5)
                        break
                    except (sp.CalledProcessError, sp.TimeoutExpired):
                        time.sleep(2)
                else:
                    raise TimeoutError("no guest agent")
                action(guest, send)
        finally:
            for s in signals:
                signal.signal(s, signal.SIG_IGN)
            try:
                if vm is not None and vm.poll() is None:
                    try:
                        sp.run(["tart", "stop", name, "--timeout", "3"], timeout=15,
                               stdout=log, stderr=log)
                        vm.wait(timeout=10)
                    except sp.TimeoutExpired:
                        vm.kill()
                        vm.wait()
                def local():
                    return sp.check_output(["tart", "list", "--source", "local", "-q"],
                                           timeout=30, text=True).splitlines()
                if name in local():
                    sp.run(["tart", "delete", name], check=True, timeout=60, stdout=log, stderr=log)
                if name in local():
                    raise RuntimeError("clone still exists: " + name)
                (out / "removed").write_text(name + "\n")
            finally:
                for s in signals:
                    signal.signal(s, previous[s])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("commit")
    parser.add_argument("output", type=Path)
    parser.add_argument("--deps", type=Path)
    parser.add_argument("--sha256")
    parser.add_argument("--probe", action="store_true")
    parser.add_argument("--timeout", type=int, default=3600)
    args = parser.parse_args()
    validate(args.commit)
    if not args.probe and (not args.deps or digest(args.deps) != args.sha256):
        parser.error("provide a trusted offline dependency archive and its SHA-256")
    os.umask(0o077)
    os.environ["TART_NO_AUTO_PRUNE"] = "1"
    out = args.output.resolve()
    out.mkdir()
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        work = Path(tmp)
        canary = work / "host-only"
        canary.touch()
        src = work / "source.tar"
        sp.run(["git", "--no-replace-objects", "archive", "--format=tar", "-o", src, args.commit],
               cwd=ROOT, check=True)
        script = Path(__file__).with_name("macos-guest.sh")
        meta = dict(commit=args.commit, base=BASE, source=digest(src), dependencies=args.sha256,
                    guest=digest(script), driver=digest(Path(__file__)), probe=args.probe)
        (out / "inputs.json").write_text(json.dumps(meta, indent=2) + "\n")

        def build(guest, send):
            send(script, "/tmp/guest.sh", meta["guest"])
            guest("/bin/bash", "/tmp/guest.sh", "probe", str(canary), str(Path.home()))
            if args.probe:
                return
            send(src, "/tmp/source.tar", meta["source"])
            send(args.deps, "/tmp/deps.tar.gz", meta["dependencies"])
            with (out / "build.log").open("wb") as log:
                guest("/bin/bash", "/tmp/guest.sh", "build", stdout=log)
            remote = "/tmp/fsc/native/build-universal/dist/" + PACKAGE
            expected = guest("/usr/bin/shasum", "-a", "256", remote, stdout=sp.PIPE).stdout.split()[0]
            partial = work / PACKAGE
            with partial.open("wb") as stream:
                guest("/bin/cat", remote, stdout=stream)
            if not partial.stat().st_size or digest(partial).encode() != expected:
                raise RuntimeError("artifact transfer failed")
            partial.rename(out / PACKAGE)
            (out / "SHA256SUMS").write_text(f"{expected.decode()}  {PACKAGE}\n")

        # macOS UNIX socket paths are limited to 104 bytes.
        home = Path(os.environ.get("TART_HOME", "~/.tart")).expanduser().resolve()
        with tempfile.TemporaryDirectory(dir="/private/tmp") as short:
            link = Path(short) / "home"
            link.symlink_to(home, target_is_directory=True)
            os.environ["TART_HOME"] = str(link)
            run_vm(out, build, args.timeout)
    (out / "success").write_text(args.commit + "\n")


if __name__ == "__main__":
    main()
