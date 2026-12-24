"""Trusted local controller. Never run from a proposed checkout or accept uploaded logs."""
import argparse
import base64
import hashlib
import json
import os
from pathlib import Path
import re
import runpy
import subprocess as sp
import sys
import tempfile
import time
from urllib.request import Request, urlopen

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
from proof import API, APP_ID, NAME, REPO, STAGING, require

CONFIG = Path.home() / ".config" / "freescp-checks"
DRIVER = "42718931afd77434a06e8f5bdf3d320ac10e5c957319453a18adbb9018125ebc"
GUEST = "9b2dba7b9c009e90e0f8219eb625578efb40f2256e59f191ac12a47940006124"
DEPS = "1b5ec504435c51b057bf488dd671381e8ec4f8aff15de217475ca921ca3b7f89"
FORK_ID = 1507551131


def encode(b):
    return base64.urlsafe_b64encode(b).rstrip(b"=")


def call(token, url, method="GET", body=None):
    req = Request(url, method=method, data=json.dumps(body).encode() if body is not None else None,
                  headers={"Authorization": "Bearer " + token, "Accept": "application/vnd.github+json",
                           "Content-Type": "application/json"})
    with urlopen(req, timeout=30) as response:
        return json.load(response)


def authenticate():
    key = CONFIG / "app.pem"
    for obj in [CONFIG, key]:
        require(not obj.is_symlink() and not obj.stat().st_mode & 0o077 and obj.stat().st_uid == os.getuid(),
                "unsafe key location")
    meta = json.loads((CONFIG / "app.json").read_text())
    now = int(time.time())
    payload = {"iat": now-60, "exp": now+480, "iss": meta["client_id"]}
    msg = encode(b'{"alg":"RS256","typ":"JWT"}') + b"." + encode(json.dumps(payload).encode())
    signature = sp.check_output(["/usr/bin/openssl", "dgst", "-sha256", "-sign", key], input=msg)
    jwt = (msg + b"." + encode(signature)).decode()
    inst = call(jwt, API + "/installation")
    require(inst["account"]["id"] == 8227996 and inst["app_id"] == meta["id"] == APP_ID
            and inst["repository_selection"] == "selected", "wrong installation")
    access = call(jwt, f'https://api.github.com/app/installations/{inst["id"]}/access_tokens',
                  "POST", {"repository_ids": [FORK_ID], "permissions": {
                      "checks": "write", "pull_requests": "read", "contents": "read"}})
    return access["token"]


def target(pr, number, head, base):
    require(pr["state"] == "open" and pr["number"] == number and pr["base"]["ref"] == "main"
            and pr["base"]["repo"]["id"] == FORK_ID and pr["base"]["sha"] == base
            and pr["head"]["sha"] == head and pr["mergeable"] is True, "stale or conflicting PR")
    merged = pr["merge_commit_sha"]
    require(re.fullmatch("[0-9a-f]{40}", merged or ""), "no synthetic merge")
    internal = pr["head"]["repo"]["id"] == FORK_ID and pr["user"]["id"] == 8227996
    return merged, internal


def git(*args):
    return sp.check_output(["git", "--no-replace-objects", *args], cwd=HERE, text=True, timeout=120).rstrip("\n")


def check_tests(log):
    # CTest versions print different summaries. Require all baseline and sync
    # unit tests by name, so a skipped/renamed test cannot satisfy a count.
    expected = set(("rtlcompat format wintime syscerts uilogic localplanner syncplanner "
                    "synchistory localsync prefixcomparison verificationstream scpretry "
                    "syncbaseline syncrecovery syncdialogmodel syncpreviewmodel syncoptions "
                    "syncsession").split())
    passed = set(re.findall(r"Test\s+#\d+:\s+(\w+)\s+\.+\s+Passed\b", log))
    require(expected <= passed and re.search(r"^100% tests passed\b", log, re.M),
            "missing native tests: " + ", ".join(sorted(expected - passed)))
    for binary in ("rtlcompat/test_rtlcompat", "rtlcompat/test_format", "rtlcompat/test_wintime",
                   "ui-qt/test_uilogic"):
        require("PASS x86_64 " + binary in log.splitlines(), "missing Intel test " + binary)
    for arch in ("arm64", "x86_64"):
        require("PASS " + arch + " launch and harness" in log.splitlines(), "missing launch test")


def package(sha, vm, driver, out):
    script = driver / "macos-vm.py"
    guest_script = driver / "macos-guest.sh"
    for path, expected in [(script, DRIVER), (guest_script, GUEST)]:
        require(hashlib.sha256(path.read_bytes()).hexdigest() == expected, "unreviewed VM driver")
    env = dict(HOME=str(Path.home()), PATH=str(vm / "tart.app/Contents/MacOS") + ":/usr/bin:/bin:/usr/sbin:/sbin",
               TART_HOME=str(vm / "home"), TART_NO_AUTO_PRUNE="1")
    build = out / "build"
    sp.run([sys.executable, "-I", "-B", script, sha, build, "--deps", vm / "inputs/deps.tar.gz",
            "--sha256", DEPS], check=True, env=env)
    require((build / "success").read_text().strip() == sha and (build / "removed").exists(), "build incomplete")
    log = (build / "build.log").read_text(errors="replace")
    check_tests(log)
    runner = runpy.run_path(str(script))
    archive = build / runner["PACKAGE"]
    digest = runner["digest"](archive)
    require((build / "SHA256SUMS").read_text().split() == [digest, archive.name], "digest mismatch")
    check = out / "independent"
    check.mkdir()
    with tempfile.TemporaryDirectory(dir="/private/tmp") as tmp:
        link = Path(tmp) / "home"
        link.symlink_to(vm / "home", target_is_directory=True)
        env["TART_HOME"] = str(link)
        old = os.environ.copy()
        try:
            os.environ.clear()
            os.environ.update(env)
            def smoke(guest, send):
                send(guest_script, "/tmp/probe.sh", GUEST)
                guest("/bin/bash", "/tmp/probe.sh", "probe", str(archive), str(Path.home()))
                send(archive, "/tmp/package.tar", digest)
                guest("/bin/bash", "-ec", """
export PATH=/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin
set -euo pipefail
mkdir /tmp/verify && cd /tmp/verify
tar xf /tmp/package.tar
app=FreeSCP.app/Contents/MacOS/winscp-qt
lipo "$app" -verify_arch arm64 x86_64
for a in arm64 x86_64; do
  arch -"$a" env WINSCP_NO_AUTOLOGIN=1 WINSCP_SHOT="/tmp/$a.png" "$app"
  test -s "/tmp/$a.png"
  arch -"$a" ./winscp-harness no-such-host.invalid 22 a b >"/tmp/$a.log" 2>&1 || true
  grep -q 'does not exist' "/tmp/$a.log"
  echo "PASS independent $a"
done
""")
            runner["run_vm"](check, smoke, 600)
        finally:
            os.environ.clear()
            os.environ.update(old)
    require((check / "removed").exists(), "verification VM remains")
    return digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--pr", type=int)
    parser.add_argument("--base", required=True, help="reviewed main SHA")
    parser.add_argument("--head", help="reviewed PR head SHA")
    parser.add_argument("--vm", type=Path, required=True)
    parser.add_argument("--driver", type=Path, required=True)
    args = parser.parse_args()
    run(args)


def run(args, authorize=None, token=None):
    os.umask(0o077)
    number, base, head = args.pr, args.base, args.head
    require((number is None and head is None) or (number and number > 0 and head), "pass PR and head together")
    head = head or base
    for sha in (base, head):
        require(re.fullmatch("[a-f0-9]{40}", sha), "review full SHAs")
    require(git("remote", "get-url", "origin") == "https://github.com/" + REPO + ".git", "wrong fork")
    token = token or authenticate()

    def snapshot():
        require(call(token, API + "/git/ref/heads/main")["object"]["sha"] == base, "main advanced")
        if number:
            pr = call(token, API + f"/pulls/{number}")
            if authorize:
                require(not pr["draft"], "draft")
            return target(pr, number, head, base)
        return base, True

    merged, internal = snapshot()
    ref = f"refs/pull/{number}/merge" if number else "refs/heads/main"
    dest = "refs/remotes/origin/freescp-verification/" + merged
    if dest not in git("for-each-ref", "--format=%(refname)", dest).splitlines():
        git("fetch", "--no-tags", "origin", ref + ":" + dest)
    require(git("rev-parse", dest) == merged, "merge ref changed")
    if number:
        require(git("show", "-s", "--format=%P", merged) == base + " " + head, "wrong parents")
    mode = "vm"
    if number:
        diff = git("diff", "--no-renames", "--raw", "-z", base, merged).split("\0")[:-1]
        paths = diff[1::2]
        regular = all(set(row[1:].split()[:2]) <= {"000000", "100644"} for row in diff[::2])
        if paths and all(p.endswith(".md") and ("/" not in p or p.startswith("docs/")) for p in paths):
            mode = "docs"
        elif paths and all((p.endswith(".md") and ("/" not in p or p.startswith("docs/")))
                           or p in {"native/scripts/build-linux.sh", "native/scripts/package-linux.sh",
                                    ".github/workflows/linux.yml", ".github/workflows/linux-build.yml"}
                           for p in paths):
            mode = "linux"
        elif not internal:
            mode = "hosted"
    prefix = f"pr:{number}:{base}:{merged}:{mode}" if number else "main:" + merged
    name = NAME if number else STAGING
    if authorize and not authorize(prefix, mode, paths if regular else [], internal):
        return
    print("Checking", prefix, flush=True)
    check = call(token, API + "/check-runs", "POST", {
        "name": name, "head_sha": head, "external_id": prefix + ":pending", "status": "in_progress"})
    url = API + "/check-runs/" + str(check["id"])
    try:
        if mode == "vm":
            out = args.vm.resolve() / ("check-" + str(check["id"]))
            out.mkdir()
            if authorize:
                (out / "automatic").touch()
            digest = package(merged, args.vm.resolve(), args.driver.resolve(), out)
        else:
            if mode == "hosted":
                checks = call(token, API + f"/commits/{head}/check-runs?app_id=15368&filter=latest")
                require(any(c["name"] == "mac / Universal app (arm64 + x86_64)" and
                            c["app"]["id"] == 15368 and c["conclusion"] == "success"
                            for c in checks["check_runs"]), "no successful hosted macOS job")
            digest = hashlib.sha256(prefix.encode()).hexdigest()
        require(snapshot() == (merged, internal), "PR changed while testing")
        require(git("ls-remote", "origin", ref).split()[0] == merged, "ref changed")
        result = call(token, url, "PATCH", {
            "status": "completed", "conclusion": "success", "external_id": prefix + ":" + digest,
            "output": {"title": "Verified " + mode, "summary": prefix + "\n\nSHA-256 " + digest}})
        print(result["html_url"], digest)
    except BaseException:
        call(token, url, "PATCH", {"status": "completed", "conclusion": "failure"})
        raise


if __name__ == "__main__":
    main()
