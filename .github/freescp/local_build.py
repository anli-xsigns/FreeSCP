"""Pinned per-user main updater. Never execute a checkout's build scripts on the host."""
import fcntl
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import stat
import subprocess as sp
import sys
import tarfile
import tempfile
import time

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import agent
import controller as ctl
from proof import API, APP_ID, NAME, REPO, require, verify

ROOT = HERE.parents[1]
STATE = ctl.CONFIG / "local-build"
VERSIONS = STATE / "versions"
APP = Path.home() / "Applications/FreeSCP.app"
ORIGIN = "https://github.com/" + REPO + ".git"
SHA = r"[a-f0-9]{40}"


def command(*args, cwd=None, timeout=180):
    result = sp.run(args, cwd=cwd, capture_output=True, timeout=timeout)
    if result.returncode:
        # Do not log arguments, certificate details or arbitrary remote text.
        raise RuntimeError(f"{Path(args[0]).name} {args[1]} failed ({result.returncode})")
    return result.stdout.decode().strip()


def git(repo, *args):
    return command("/usr/bin/git", "--no-replace-objects", "-c", "core.hooksPath=/dev/null",
                   "-c", "core.fsmonitor=false", *args, cwd=repo)


def clean(code):
    require((code / ".git").is_dir() and not (code / ".git").is_symlink(), "Unexpected checkout")
    require(git(code, "remote", "get-url", "origin") == ORIGIN, "Unexpected origin")
    require(git(code, "rev-parse", "--abbrev-ref", "HEAD") == "main", "Code is not on main")
    require(not git(code, "status", "--porcelain", "--untracked-files=all"), "Local changes in Code")
    require(not any((code / ".git" / name).exists() for name in
                    ("MERGE_HEAD", "CHERRY_PICK_HEAD", "REVERT_HEAD", "rebase-merge",
                     "rebase-apply", "sequencer", "index.lock")), "Git operation in progress")
    require(all(row.startswith("H ") for row in git(code, "ls-files", "-v").splitlines()),
            "Hidden index changes")
    return git(code, "rev-parse", "HEAD")


def advance(code, target):
    head = clean(code)
    if head != target:
        git(code, "merge-base", "--is-ancestor", head, target)
        git(code, "merge", "--ff-only", "--no-overwrite-ignore", "--no-autostash", target)
    require(clean(code) == target, "Checkout changed")


def check_proof(pr, checks, sha, parent, tree, lookup):
    require(pr["merged_at"] and pr["merge_commit_sha"] == sha and
            pr["base"]["repo"]["id"] == ctl.FORK_ID and pr["base"]["ref"] == "main"
            and pr["base"]["sha"] == parent, "Wrong PR base or merge")
    head = pr["head"]["sha"]
    def latest(app, name):
        candidates = [c for c in checks if c["name"] == name and c["app"]["id"] == app
                      and c["head_sha"] == head]
        require(candidates, "Missing " + name)
        c = max(candidates, key=lambda item: item["id"])
        require(c["status"] == "completed" and c["conclusion"] == "success", "Failed " + name)
        return c

    gate = latest(15368, "FreeSCP required")
    proof = latest(APP_ID, NAME)
    fields = proof["external_id"].split(":")
    require(len(fields) == 6 and re.fullmatch(SHA, fields[3])
            and fields[4] in ("vm", "docs", "linux", "hosted"), "Invalid proof")
    merge = fields[3]
    digest = verify(proof, APP_ID, NAME, head, f'pr:{pr["number"]}:{parent}:{merge}:{fields[4]}')
    test = lookup(merge)
    require(test["sha"] == merge and [p["sha"] for p in test["parents"]] == [parent, head]
            and test["tree"]["sha"] == tree, "Tested tree differs from main")
    return dict(mode=fields[4], pr=pr["number"], head=head, merge=merge, tree=tree,
                required=gate["id"], verification=proof["id"],
                vm_digest=digest if fields[4] == "vm" else None)


def docs_only(diff):
    # Raw -z pairs cover both sides of renames. Reject symlinks, gitlinks,
    # executable changes, empty diffs and Markdown outside the App allowlist.
    return bool(diff) and len(diff) % 2 == 0 and all(
        row.startswith(":") and len(row.split()) == 5
        and set(row[1:].split()[:2]) <= {"000000", "100644"}
        and row.split()[-1] in {"A", "D", "M"}
        and path.endswith(".md") and ("/" not in path or path.startswith("docs/"))
        for row, path in zip(diff[::2], diff[1::2]))


def changes(parent, sha):
    return git(ROOT, "diff", "--raw", "--no-renames", "-z", parent, sha).split("\0")[:-1]


def merged_pr(sha, api):
    linked = api(f"/commits/{sha}/pulls")
    require(isinstance(linked, list), "Invalid PR lookup")
    if not linked:
        # GitHub may return an empty association list after a squash merge.
        # The subject is only a lookup hint. Never accept it as evidence.
        subject = git(ROOT, "show", "-s", "--format=%s", sha)
        numbers = re.findall(r"\(#([1-9][0-9]{0,9})\)", subject)
        require(len(numbers) == 1 and subject.endswith(f"(#{numbers[0]})"), "No unique PR hint")
        number = int(numbers[0])
        pr = api(f"/pulls/{number}")
        require(pr["number"] == number and pr["state"] == "closed" and pr["merged"] is True,
                "PR hint does not identify a merged PR")
        linked = [pr]
    matches = [p for p in linked if p["merge_commit_sha"] == sha and p["merged_at"]]
    require(len(matches) == 1, "No unique merged PR")
    return matches[0]


def review(sha, token):
    def api(path):
        return ctl.call(token, API + path)
    parents = git(ROOT, "show", "-s", "--format=%P", sha).split()
    require(len(parents) == 1, "Expected squash merge")
    parent = parents[0]
    pr = merged_pr(sha, api)
    head = pr["head"]["sha"]
    checks = api(f"/commits/{head}/check-runs?filter=latest&per_page=100")["check_runs"]
    tree = git(ROOT, "rev-parse", sha + "^{tree}")
    evidence = check_proof(pr, checks, sha, parent, tree, lambda m: api("/git/commits/" + m))
    diff = changes(parent, sha)
    if evidence["mode"] == "docs":
        require(docs_only(diff), "Documentation proof conflicts with file changes")
    internal = (pr["head"]["repo"] or {}).get("id") == ctl.FORK_ID and pr["user"]["id"] == 8227996
    ordinary = bool(diff) and all(agent.ordinary(p) for p in diff[1::2]) and all(
        set(row[1:].split()[:2]) <= {"000000", "100644"} for row in diff[::2])
    if not (internal and ordinary and agent.sole_writer(token)):
        # An explicit operator grant binds the full PR head, base and GitHub test merge.
        grant = agent.STATE / f'approve-{pr["number"]}-{parent}-{head}'
        prefix = f'pr:{pr["number"]}:{parent}:{evidence["merge"]}:vm'
        approved = internal and grant.is_file() and grant.read_text().strip() == prefix
        extra = STATE / ("approve-" + sha)
        require(approved or (extra.is_file() and extra.read_text().strip() == tree),
                "Local review required for " + sha)
    return evidence


def unpack(archive, folder):
    # Apple Python 3.9 lacks tarfile.data_filter. Create files first and only
    # relative, internal framework links afterwards. Never follow archive links.
    links = []
    total = 0
    with tarfile.open(archive, "r:") as tar:
        for entry in tar:
            if entry.name == "winscp-harness":
                continue
            name = Path(entry.name)
            require(name.parts and name.parts[0] == "FreeSCP.app" and ".." not in name.parts,
                    "Unsafe archive path")
            dest = folder / name
            if entry.isdir():
                dest.mkdir()
            elif entry.issym():
                link = Path(entry.linkname)
                require(not link.is_absolute() and ".." not in link.parts
                        and "Frameworks" in name.parts, "Unsafe framework link")
                links.append((dest, link))
            else:
                total += entry.size
                require(entry.isfile() and total < 2**30, "Unexpected package member")
                with dest.open("xb") as stream:
                    shutil.copyfileobj(tar.extractfile(entry), stream)
                dest.chmod(0o755 if entry.mode & 0o111 else 0o644)
    for dest, link in links:
        dest.symlink_to(link)
    app = folder / "FreeSCP.app"
    for dest, _ in links:
        require(app.resolve() in dest.resolve(strict=True).parents, "Invalid framework link")
    return app


def validate(app, identity):
    app = app.resolve(strict=True)
    command("/usr/bin/codesign", "--verify", "--deep", "--strict", app)
    with tempfile.TemporaryDirectory() as tmp:
        command("/usr/bin/codesign", "-d", "--extract-certificates", app, cwd=tmp)
        # Match the certificate fingerprint used by macOS's signing identity selector.
        leaf = hashlib.sha1((Path(tmp) / "codesign0").read_bytes()).hexdigest().upper()
        require(leaf == identity, "Unexpected signing certificate")
    info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
    require(info["CFBundleIdentifier"] == "org.freescp.app" and
            info["CFBundleExecutable"] == "winscp-qt", "Wrong bundle")


def sign(app, identity):
    archs = command("/usr/bin/lipo", "-archs", app / "Contents/MacOS/winscp-qt")
    require(set(archs.split()) == {"arm64", "x86_64"}, "Expected universal binary")
    options = ["/usr/bin/codesign", "--force", "--sign", identity, "--timestamp=none"]
    plugin = app / "Contents/PlugIns/FreeSCPShare.appex"
    if os.path.lexists(plugin):
        binary = plugin / "Contents/MacOS/FreeSCPShare"
        require(binary.resolve(strict=True) == binary.absolute() and binary.is_file(),
                "Unexpected share extension path")
        info = plistlib.loads((plugin / "Contents/Info.plist").read_bytes())
        require(info["CFBundleIdentifier"] == "org.freescp.app.share" and
                info["CFBundleExecutable"] == binary.name and
                set(command("/usr/bin/lipo", "-archs", binary).split()) == set(archs.split()),
                "Unexpected share extension")
        command(*options, "--entitlements", ROOT / "native/ui-qt/share/share.entitlements", plugin)
    helper = app / "Contents/MacOS/rclone"
    if os.path.lexists(helper):
        require(helper.resolve(strict=True) == helper.absolute() and helper.is_file() and
                set(command("/usr/bin/lipo", "-archs", helper).split()) == set(archs.split()),
                "Unexpected rclone helper")
        command(*options, helper)
    for library in sorted((app / "Contents/PlugIns").rglob("*.dylib")):
        command(*options, library)
    for framework in sorted((app / "Contents/Frameworks").glob("*.framework")):
        command(*options, framework)
    command(*options,
            "--identifier", "org.freescp.app", "--entitlements",
            ROOT / "native/ui-qt/freescp.entitlements", app)
    validate(app, identity)


def notify(message):
    print(time.strftime("%Y-%m-%d %H:%M:%S"), message, flush=True)
    try:
        command("/usr/bin/osascript", "-e", 'on run argv', "-e",
                'display notification (item 1 of argv) with title "FreeSCP"', "-e", "end run", message)
    except Exception:
        print("Notification unavailable", flush=True)


def link(app, dest):
    require(not dest.exists() or dest.is_symlink(), "Existing application at destination")
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        pending = Path(tmp) / "next"
        pending.symlink_to(app)
        os.replace(pending, dest)


def current():
    require(APP.is_symlink(), "Managed application link missing")
    path = APP.resolve(strict=True)
    require(path.parent.parent == VERSIONS and re.fullmatch(SHA, path.parent.name)
            and path.name == "FreeSCP.app", "Unexpected application link")
    return path.parent.name


def publish(sha, previous, identity):
    candidate = VERSIONS / sha / APP.name
    validate(candidate, identity)
    require(current() == previous, "Current application changed")
    link(APP.resolve(), STATE / "previous.app")
    link(candidate, APP)


def checked_package(vm, evidence, private):
    """Only the exact artifact of the successful App check can replace a fresh build."""
    expected = evidence["vm_digest"]
    if not expected:
        return None
    run = vm / ("check-" + str(evidence["verification"]))
    build = run / "build"
    archive = build / "FreeSCP-macOS-unsigned.tar"
    require(not any(p.is_symlink() for p in (run, build, archive)), "Linked PR package")
    try:
        info = archive.lstat()
    except FileNotFoundError:
        return None
    require(stat.S_ISREG(info.st_mode), "Invalid PR package")
    require((build / "success").read_text().strip() == evidence["merge"] and
            json.loads((build / "inputs.json").read_text())["commit"] == evidence["merge"],
            "PR package merge mismatch")
    require((build / "SHA256SUMS").read_text().split() == [expected, archive.name],
            "PR manifest mismatch")
    require((build / "removed").is_file() and (run / "independent/removed").is_file(),
            "Incomplete VM cleanup")
    # Hash a private snapshot and unpack that same file, never reopen the cache.
    snapshot = private / archive.name
    digest = hashlib.sha256()
    with os.fdopen(os.open(archive, os.O_RDONLY | os.O_NOFOLLOW), "rb") as src, snapshot.open("xb") as dst:
        for chunk in iter(lambda: src.read(1024 * 1024), b""):
            dst.write(chunk)
            digest.update(chunk)
    require(digest.hexdigest() == expected, "PR package digest mismatch")
    return snapshot


def package_for_main(sha, vm, evidence, private):
    archive = checked_package(vm, evidence, private)
    if archive is not None:
        print("Reusing verified PR package", sha, evidence["verification"], flush=True)
        return archive, evidence["vm_digest"], "pr"
    require(shutil.disk_usage(vm).free > 30 * 1024**3, "Less than 30 GiB free")
    attempts = STATE / ("attempts-" + sha)
    require(agent.reserve(attempts, int(time.time())), "Retry pending or exhausted for " + sha)
    out = vm / ("check-main-" + sha + "-" + str(time.time_ns()))
    out.mkdir()
    (out / "automatic").touch()
    print("Building", sha, flush=True)
    digest = ctl.package(sha, vm, ROOT / "native/scripts", out)
    return out / "build/FreeSCP-macOS-unsigned.tar", digest, "main"


def processed(app_sha):
    # A new published app supersedes the last documentation checkpoint.
    path = STATE / "last-doc.json"
    if not path.exists():
        return app_sha
    record = json.loads(path.read_text())
    if record["app"] != app_sha:
        return app_sha
    sha = record["commit"]
    require(record["mode"] == "docs" and re.fullmatch(SHA, sha)
            and record["verification"] and record["required"], "Invalid docs checkpoint")
    require(git(ROOT, "rev-parse", sha + "^{tree}") == record["tree"], "Unexpected docs tree")
    git(ROOT, "merge-base", "--is-ancestor", app_sha, sha)
    diff = changes(app_sha, sha)
    require(not diff or docs_only(diff), "Non-documentation changes in checkpoint")
    return sha


def checkpoint(sha, app_sha, evidence):
    record = dict(evidence, commit=sha, app=app_sha)
    with tempfile.NamedTemporaryFile(dir=STATE, mode="w", delete=False) as f:
        json.dump(record, f, indent=2)
        f.write("\n")
    os.replace(f.name, STATE / "last-doc.json")


def update(code, vm, identity):
    app_sha = current()
    previous = processed(app_sha)
    tip = git(ROOT, "ls-remote", "--exit-code", ORIGIN, "refs/heads/main").split()[0]
    require(re.fullmatch(SHA, tip), "Invalid remote ref")
    if previous == tip:
        return None
    clean(code)
    git(ROOT, "fetch", "--no-tags", "origin", "refs/heads/main:refs/remotes/origin/main")
    require(git(ROOT, "rev-parse", "origin/main") == tip, "main advanced during fetch")
    git(ROOT, "merge-base", "--is-ancestor", previous, tip)
    queue = git(ROOT, "rev-list", "--first-parent", "--reverse", previous + ".." + tip).split()
    sha = queue[0]
    require(git(ROOT, "rev-parse", sha + "^") == previous, "Interrupted main history")
    evidence = review(sha, ctl.authenticate())
    docs = evidence["mode"] == "docs"
    if docs:
        validate(APP, identity)
    else:
        agent.recover(vm)
    git(code, "fetch", "--no-tags", "origin", "refs/heads/main:refs/remotes/origin/main")
    # Allow a clean checkout already advanced by the user along the same chain.
    head = clean(code)
    git(code, "merge-base", "--is-ancestor", head, tip)
    if head != sha and head not in queue:
        advance(code, sha)
    if docs:
        require(clean(code) == (head if head in queue else sha), "Checkout changed")
        require(current() == app_sha, "Current application changed")
        require(git(ROOT, "ls-remote", ORIGIN, "refs/heads/main").split()[0] == tip, "Main changed")
        checkpoint(sha, app_sha, evidence)
        print("Docs only, retained signed app", app_sha, "for", sha, flush=True)
        return None
    dest = VERSIONS / sha
    if not dest.exists():
        with tempfile.TemporaryDirectory(dir=VERSIONS) as tmp:
            archive, digest, source = package_for_main(sha, vm, evidence, Path(tmp))
            app = unpack(archive, Path(tmp))
            if source == "pr":
                archive.unlink()
            sign(app, identity)
            evidence.update(commit=sha, package=digest, source=source, signed=True)
            (Path(tmp) / "result.json").write_text(json.dumps(evidence, indent=2) + "\n")
            Path(tmp).rename(dest)
    require(clean(code) == (head if head in queue else sha), "Checkout changed during build")
    require(git(ROOT, "ls-remote", ORIGIN, "refs/heads/main").split()[0] == tip, "Main changed")
    publish(sha, app_sha, identity)
    return sha


def main():
    os.umask(0o077)
    settings = json.loads((STATE / "settings.json").read_text())
    vm = Path(settings["vm"])
    with (agent.STATE / "lock").open("a") as lock:
        try:
            fcntl.flock(lock, fcntl.LOCK_EX | fcntl.LOCK_NB)
        except BlockingIOError:
            return
        status = STATE / "status"
        try:
            installed = update(Path(settings["code"]), vm, settings["identity"])
            status.write_text("OK " + processed(current()) + "\n")
        except Exception as error:
            reason = str(error) if isinstance(error, (ValueError, RuntimeError)) else type(error).__name__
            if not status.exists() or status.read_text().strip() != reason:
                notify("Aktualisierung angehalten. " + reason)
            status.write_text(reason + "\n")
            raise SystemExit(1)

    if installed:
        notify("Version " + installed[:9] + " ist bereit. Neustart nur nach Bestätigung.")


def observe():
    # Outside the VM lock, also when offline or nothing has been published.
    if sp.run(["/usr/bin/pgrep", "-x", "-u", str(os.getuid()), "winscp-qt"],
              stdout=sp.DEVNULL, stderr=sp.DEVNULL).returncode:
        return
    try:
        starter = APP.with_name("FreeSCP Starter.app")
        identity = json.loads((STATE / "settings.json").read_text())["identity"]
        require(re.fullmatch(r"[A-F0-9]{40}", identity), "Invalid identity")
        require(starter.resolve(strict=True) == starter, "Starter redirected")
        command("/usr/bin/codesign", "--verify", "--strict", "--deep",
                f'-R=identifier "de.xsigns.freescp.starter" and certificate leaf = H"{identity}"', starter)
        command(starter / "Contents/MacOS/FreeSCPStarter", "--observe", timeout=300)
    except Exception:
        print("Local version check unavailable", flush=True)


if __name__ == "__main__":
    try:
        main()
    finally:
        observe()
