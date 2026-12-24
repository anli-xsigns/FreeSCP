"""One serialized launchd pass. Read only trusted programs from this installation."""
import argparse
import fcntl
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import controller as ctl
from proof import API, APP_ID, NAME, require, verify

STATE = ctl.CONFIG / "agent"
SOURCE = re.compile(r"native/(?:ui-qt|rtlcompat/(?:src|include)|core|platform)/"
                    r"(?:[a-zA-Z0-9_-]+/)*[a-zA-Z0-9_-]+\.(?:cpp|cc|c|h|hpp|mm)")
HOSTED = "mac / Universal app (arm64 + x86_64)"


def ordinary(path):
    if path.endswith(".md") and ("/" not in path or path.startswith("docs/")):
        return True
    return bool(SOURCE.fullmatch(path) and not re.search(
        r"test|harness|fixture|mock|benchmark|/scripts/", path, re.I))


def allowed(paths, internal, mode, approved):
    if (mode == "vm" and not internal) or (mode == "hosted" and internal):
        return False
    return (internal and approved) or (bool(paths) and all(map(ordinary, paths)))


def ready(checks, head, prefix):
    own = [c for c in checks if c["app"]["id"] == APP_ID and c["name"] == NAME]
    if own:
        try:
            verify(max(own, key=lambda c: c["id"]), APP_ID, NAME, head, prefix)
            return True
        except ValueError:
            pass
    return False


def reserve(path, now):
    attempts = path.read_text().splitlines() if path.exists() else []
    if len(attempts) >= 3 or (attempts and now - int(attempts[-1]) < 60 * len(attempts)):
        return False
    with path.open("a") as stream:
        print(now, file=stream)
    return True


def recover(vm):
    # Only clean names recorded by this installation during automatic builds.
    for marker in vm.glob("check-*/automatic"):
        for folder in ("build", "independent"):
            root = marker.parent / folder
            if (root / "removed").exists() or not (root / "vm-name").exists():
                continue
            name = (root / "vm-name").read_text().strip()
            require(re.fullmatch("fsc-[a-f0-9]{12}", name), "invalid VM name")
            def tart(*args, check=True):
                return subprocess.run([vm / "tart.app/Contents/MacOS/tart", *args],
                                      env=dict(os.environ, TART_HOME=str(vm / "home")),
                                      timeout=60, check=check, capture_output=True, text=True).stdout
            def exists():
                return name in tart("list", "--source", "local", "-q").splitlines()
            if exists():
                tart("stop", name, "--timeout", "3", check=False)
                tart("delete", name)
                require(not exists(), "clone cleanup failed")
            (root / "removed").write_text(name + "\n")


def sole_writer(token):
    people = ctl.call(token, API + "/collaborators?per_page=100")
    return len(people) < 100 and {u["id"] for u in people if u["permissions"]["push"]} == {8227996}


def process(token, args):
    def authorize(prefix, mode, paths, internal):
        checks = ctl.call(token, API + f"/commits/{args.head}/check-runs?filter=latest&per_page=100")["check_runs"]
        if ready(checks, args.head, prefix):
            return False
        key = f"{args.pr}-{args.base}-{args.head}"
        approval = STATE / ("approve-" + key)
        approved = approval.exists() and approval.read_text().strip() == prefix
        if not allowed(paths, internal, mode, approved):
            print("Review required", key, prefix, flush=True)
            return False
        if internal and not approved and not sole_writer(token):
            print("Writer review required", key, prefix, flush=True)
            return False
        if mode == "hosted" and not any(c["name"] == HOSTED and c["app"]["id"] == 15368
                                        and c["conclusion"] == "success" for c in checks):
            return False
        if mode == "vm":
            require(shutil.disk_usage(args.vm).free > 30 * 1024**3, "low disk space")
        return reserve(STATE / ("attempts-" + key + "-" + prefix.split(":")[3]), int(time.time()))

    ctl.run(args, authorize, token)


def poll(vm):
    token = ctl.authenticate()
    for page in range(1, 11):
        pulls = ctl.call(token, API + f"/pulls?state=open&base=main&per_page=100&page={page}")
        for pr in pulls:
            if pr["draft"] or not pr["head"]["repo"]:
                continue
            args = argparse.Namespace(pr=pr["number"], head=pr["head"]["sha"], base=pr["base"]["sha"],
                                      vm=vm, driver=HERE.parents[1] / "native/scripts")
            try:
                process(token, args)
            except Exception as exc:
                print("PR", args.pr, type(exc).__name__, flush=True)
        if len(pulls) < 100:
            break


if __name__ == "__main__":
    os.umask(0o077)
    parser = argparse.ArgumentParser()
    parser.add_argument("--vm", required=True, type=Path)
    vm = parser.parse_args().vm.resolve(strict=True)
    STATE.mkdir(exist_ok=True)
    with (STATE / "lock").open("w") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        recover(vm)
        poll(vm)
        (STATE / "heartbeat").touch()
