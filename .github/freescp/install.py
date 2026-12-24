"""Install a private, pinned LaunchAgent from an already reviewed local commit."""
import argparse
import os
from pathlib import Path
import plistlib
import re
import subprocess as sp

LABEL = "de.xsigns.freescp.verify"
ORIGIN = "https://github.com/anli-xsigns/FreeSCP.git"
FILES = [".github/freescp/" + name + ".py" for name in ("agent", "controller", "proof")]
FILES.extend(["native/scripts/macos-vm.py", "native/scripts/macos-guest.sh"])


def install(sha, vm):
    if not re.fullmatch("[a-f0-9]{40}", sha):
        raise ValueError("Supply the reviewed full commit")
    source = Path(__file__).resolve().parents[2]
    config = Path.home() / ".config/freescp-checks"
    if config.is_symlink() or config.stat().st_mode & 0o077 or config.stat().st_uid != os.getuid():
        raise ValueError("Check private App directory")
    state = config / "agent"
    state.mkdir(exist_ok=True)
    release = state / sha
    plist = Path.home() / "Library/LaunchAgents" / (LABEL + ".plist")
    if plist.exists():
        raise FileExistsError("Unload and move the old plist before installing")
    if sp.check_output(["git", "remote", "get-url", "origin"], cwd=source, text=True).strip() != ORIGIN:
        raise ValueError("Wrong fork")
    release.mkdir()
    sp.run(["git", "init", "-q", release], check=True)
    sp.run(["git", "remote", "add", "origin", ORIGIN], cwd=release, check=True)
    for name in FILES:
        target = release / name
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_bytes(sp.check_output(["git", "show", sha + ":" + name], cwd=source))
    log = str(state / "agent.log")
    data = dict(Label=LABEL, RunAtLoad=True, StartInterval=30,
                ProgramArguments=["/usr/bin/python3", "-IBu", str(release / FILES[0]),
                                  "--vm", str(vm.resolve(strict=True))],
                EnvironmentVariables=dict(PATH="/usr/bin:/bin:/usr/sbin:/sbin",
                                          GIT_TERMINAL_PROMPT="0", GIT_CONFIG_GLOBAL="/dev/null",
                                          GIT_CONFIG_NOSYSTEM="1"),
                StandardOutPath=log, StandardErrorPath=log, ExitTimeOut=90)
    plist.parent.mkdir(parents=True, exist_ok=True)
    with plist.open("xb") as out:
        plistlib.dump(data, out)
    sp.run(["launchctl", "bootstrap", f"gui/{os.getuid()}", plist], check=True)


if __name__ == "__main__":
    os.umask(0o077)
    parser = argparse.ArgumentParser()
    parser.add_argument("sha")
    parser.add_argument("--vm", type=Path, required=True)
    args = parser.parse_args()
    install(args.sha, args.vm)
