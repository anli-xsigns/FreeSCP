"""Provision a pinned local build service alongside the existing PR LaunchAgent."""
import argparse
import json
import os
from pathlib import Path
import plistlib
import re
import subprocess as sp
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import local_build as lb
from install import FILES
from install_starter import install as install_starter

LABEL = "de.xsigns.freescp.local-build"
EXTRA = [".github/freescp/local_build.py", ".github/freescp/Launcher.swift", "native/ui-qt/winscp.icns",
         "native/ui-qt/freescp.entitlements", "native/ui-qt/share/share.entitlements"]


def install(sha, code, vm, baseline):
    state = lb.STATE
    plist = Path.home() / "Library/LaunchAgents" / (LABEL + ".plist")
    if plist.exists() or state.exists() or os.path.lexists(lb.APP):
        raise FileExistsError("Existing service or app. Preserve it and review before installing.")
    if not re.fullmatch(lb.SHA, sha) or lb.git(lb.ROOT, "remote", "get-url", "origin") != lb.ORIGIN:
        raise ValueError("Expected a reviewed fork commit")
    if not (lb.agent.STATE / "lock").is_file() or not (vm / "inputs/deps.tar.gz").is_file():
        raise ValueError("Provision the PR agent and VM first")
    start = lb.clean(code)
    cache = (code / "native/build/CMakeCache.txt").read_text()
    identity, = re.findall(r"^FREESCP_SIGN_IDENTITY:STRING=([0-9A-F]{40})$", cache, re.M)
    lb.validate(baseline, identity)
    state.mkdir(mode=0o700)
    trusted = state / "trusted"
    lb.git(state, "init", "-q", str(trusted))
    lb.git(trusted, "remote", "add", "origin", lb.ORIGIN)
    lb.git(trusted, "fetch", "--no-tags", str(code), start + ":refs/remotes/origin/main")
    for name in FILES + EXTRA:
        target = trusted / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(sp.check_output(["/usr/bin/git", "show", sha + ":" + name], cwd=lb.ROOT))

    # The running application is only copied. Its executable and process stay untouched.
    first = lb.VERSIONS / start / lb.APP.name
    first.parent.mkdir(parents=True)
    lb.command("/usr/bin/ditto", baseline, first)
    lb.validate(first, identity)
    lb.APP.parent.mkdir(exist_ok=True)
    first_link = lb.APP
    first_link.symlink_to(first)
    (state / "settings.json").write_text(json.dumps(dict(
        identity=identity, vm=str(vm), code=str(code), installed=sha, baseline=start)) + "\n")
    install_starter(trusted, identity, lb.APP.with_name("FreeSCP Starter.app"))
    log = str(state / "service.log")
    data = dict(Label=LABEL, RunAtLoad=True, StartInterval=61, ExitTimeOut=90,
                ProgramArguments=["/usr/bin/python3", "-IBu", str(trusted / EXTRA[0])],
                EnvironmentVariables=dict(PATH="/usr/bin:/bin:/usr/sbin:/sbin",
                                          GIT_TERMINAL_PROMPT="0", GIT_CONFIG_GLOBAL="/dev/null",
                                          GIT_CONFIG_NOSYSTEM="1"),
                StandardOutPath=log, StandardErrorPath=log)
    with plist.open("xb") as stream:
        plistlib.dump(data, stream)
    lb.command("/bin/launchctl", "bootstrap", f"gui/{os.getuid()}", plist)


if __name__ == "__main__":
    os.umask(0o077)
    parser = argparse.ArgumentParser()
    parser.add_argument("sha")
    for flag in ("code", "vm", "baseline"):
        parser.add_argument("--" + flag, type=Path, required=True)
    args = parser.parse_args()
    install(args.sha, args.code.resolve(strict=True), args.vm.resolve(strict=True),
            args.baseline.resolve(strict=True))
