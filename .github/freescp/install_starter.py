"""Create the persistent Sidebar target once from a reviewed main tree."""
import os
import platform
from pathlib import Path
import json
import plistlib
import re
import subprocess as sp
import tempfile

import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
import local_build as lb


def install(root, identity, dest):
    lb.require(re.fullmatch(r"[A-F0-9]{40}", identity), "Invalid certificate")
    lb.require(not os.path.lexists(dest), "Preserve the existing starter")
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        app = Path(tmp) / dest.name
        contents = app / "Contents"
        (contents / "MacOS").mkdir(parents=True)
        (contents / "Resources").mkdir()
        (contents / "Resources/FreeSCP.icns").write_bytes((root / "native/ui-qt/winscp.icns").read_bytes())
        (contents / "Info.plist").write_bytes(plistlib.dumps(dict(
            CFBundleIdentifier="de.xsigns.freescp.starter", CFBundleName="FreeSCP Starter",
            CFBundleExecutable="FreeSCPStarter", CFBundleIconFile="FreeSCP.icns",
            CFBundlePackageType="APPL", CFBundleShortVersionString="1.0.0", CFBundleVersion="1",
            LSUIElement=True, FreeSCPSigner=identity)))
        sp.run(["/usr/bin/swiftc", "-O", "-target", platform.machine() + "-apple-macosx14.0",
                root / ".github/freescp/Launcher.swift",
                "-o", contents / "MacOS/FreeSCPStarter"], check=True)
        lb.command("/usr/bin/codesign", "--sign", identity, "--timestamp=none", app)
        lb.command("/usr/bin/codesign", "--verify", "--deep", "--strict", app)
        app.rename(dest)


if __name__ == "__main__":
    os.umask(0o077)
    sha = sys.argv[1]
    lb.require(re.fullmatch(lb.SHA, sha) and lb.clean(lb.ROOT) == sha and
               lb.git(lb.ROOT, "remote", "get-url", "origin") == lb.ORIGIN and
               lb.git(lb.ROOT, "rev-parse", "origin/main") == sha, "Expected reviewed main")
    identity = json.loads((lb.STATE / "settings.json").read_text())["identity"]
    lb.validate(lb.VERSIONS / lb.current() / lb.APP.name, identity)
    install(lb.ROOT, identity, lb.APP.with_name("FreeSCP Starter.app"))
