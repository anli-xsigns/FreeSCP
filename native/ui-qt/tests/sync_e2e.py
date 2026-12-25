"""Run with CTest. Each dialog run is a fresh process with isolated settings."""
import asyncio
import json
import os
from pathlib import Path
import sys
import tempfile
import traceback

from sync_servers import backend

APP, PROTOCOL = sys.argv[1:]
MASKS = ".DS_Store; *.tmp; cache/"
WINTER, SUMMER = 1768047623, 1783686023
BOTH = dict(mode=2, track=True, masks=MASKS)


def check(condition, message):
    if not condition:
        raise AssertionError(message)


def put(path, contents=b"original", stamp=WINTER):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(contents)
    os.utime(path, (stamp, stamp))


def tree(root):
    # Include empty folders, not just regular files.
    return {p.relative_to(root).as_posix(): p.read_bytes() if p.is_file() else None
            for p in root.rglob("*")}


def expect(root, expected):
    actual = tree(root)
    missing = expected.keys() - actual.keys()
    extra = actual.keys() - expected.keys()
    changed = [p for p in actual.keys() & expected.keys() if actual[p] != expected[p]]
    check(actual == expected, f"{root.name}: missing={missing}, extra={extra}, changed={changed}")


class Session:
    def __init__(self, server):
        self.server = server
        self.left = server.root / "left"
        self.right = server.right

    async def dialog(self, **options):
        root = self.server.root
        env = {k: v for k, v in os.environ.items()
               if not k.startswith(("WINSCP_", "FREESCP_", "SSH_", "SYNC_"))}
        env.update(QT_QPA_PLATFORM="offscreen", FREESCP_KEYCHAIN="off", TZ="Europe/Berlin",
                   WINSCP_SETTINGS_ORG="sync-" + root.name, WINSCP_UITEST="sync-test",
                   FREESCP_LOG_DIR=str(root / "logs"), WINSCP_INI=str(root / "engine.ini"),
                   SYNC_ROOT=str(root), SYNC_CASE=json.dumps(options), SYNC_PROTOCOL=PROTOCOL,
                   SYNC_PORT=str(self.server.port), SYNC_PASSWORD=self.server.password)
        self.server.before()
        proc = await asyncio.create_subprocess_exec(
            APP, cwd=root, env=env, stdout=asyncio.subprocess.PIPE, stderr=asyncio.subprocess.STDOUT)
        try:
            output, _ = await asyncio.wait_for(proc.communicate(), 45)
        except asyncio.TimeoutError:
            proc.kill()
            await proc.wait()
            raise
        log = output.decode(errors="replace")
        if self.server.password:
            log = log.replace(self.server.password, "***")
        results = [s[len("SYNC_RESULT "):] for s in log.splitlines() if s.startswith("SYNC_RESULT ")]
        if options.get("action") in ("interrupt", "interrupt-file"):
            check(proc.returncode == 42 and "SYNC_INTERRUPTED" in log.splitlines() and not results,
                  f"expected controlled interruption, exit {proc.returncode}: {log[-1500:]}")
            self.server.after()
            return
        check(proc.returncode == 0 and len(results) == 1, f"exit {proc.returncode}: {log[-1500:]}")
        if options.get("action") == "retry-conflict":
            check("SCP retry conflict" in log, f"missing SCP conflict message: {log[-500:]}")
        self.server.after()
        result = json.loads(results[0])
        print(" ", options, result, flush=True)
        return result

    async def unchanged(self):
        before = tree(self.left), tree(self.right)
        attributes = self.server.remote_attributes()
        result = await self.dialog()
        check(result["baseline"] and not result["rows"], "unchanged sync planned work")
        check(not self.server.operations, f"unexpected SFTP activity: {self.server.operations}")
        check(attributes == self.server.remote_attributes(), "unchanged SCP files rewritten")
        expect(self.left, before[0])
        expect(self.right, before[1])

    async def mirror(self):
        for mode, (src, dst) in enumerate([(self.left, self.right), (self.right, self.left)]):
            if mode:
                self.fresh_dirs()
            for name in ["new/sub/file", "new/sub/.DS_Store", "new/cache/item", "source.tmp",
                         "common/.DS_Store", "common/cache/skip"]:
                put(src / name)
            for name in ["extra", "common/old", ".DS_Store", "target.tmp", "common/.DS_Store",
                         "common/cache/keep", "obsolete/cache/sub/keep"]:
                put(dst / name, b"protected")
            original, expected = tree(src), tree(dst)
            del expected["extra"], expected["common/old"]
            for name in ["new", "new/sub", "new/sub/file"]:
                expected[name] = original[name]
            await self.dialog(action="save", mode=mode, delete=True, masks=MASKS)
            result = await self.dialog(confirm=True)
            check(result["mode"] == mode and result["delete"] and result["masks"] == MASKS,
                  "one-way settings lost on restart")
            expect(src, original)
            expect(dst, expected)
            await self.dialog(action="save", delete=False)
            check(not (await self.dialog(action="save"))["delete"], "delete option remained on")

    async def filters(self):
        rules="*.log; node_modules/; ./folder/keep; ./folder/.hidden/; ./new/skip"
        for mode,(src,dst) in enumerate([(self.left,self.right),(self.right,self.left)]):
            if mode:
                self.fresh_dirs()
            for name in ("folder/keep","folder/.hidden/source","node_modules/file",
                         "new/skip","new/ordinary","other/keep","log.log","folder/.a.log"):
                put(src/name)
            for name in ("folder/keep","folder/.hidden/dest","node_modules/dest",
                         "folder/remove","ordinary.log"):
                put(dst/name,b"retained",SUMMER)
            original,expected=tree(src),tree(dst)
            del expected["folder/remove"]
            for name in ("new","new/ordinary","other","other/keep"):
                expected[name]=original[name]
            await self.dialog(action="save",mode=mode,delete=True,masks=rules)
            seen=await self.dialog(confirm=True)
            check(not any(row[1] in ("folder/keep","folder/.hidden","node_modules","new/skip")
                          or row[1].endswith(".log") for row in seen["rows"]), "unsafe preview")
            expect(src,original)
            expect(dst,expected)
        print("PASS hidden, relative and recursive exclusions with deletion in both directions")

    async def profiles(self):
        # Two different saved profiles for the same endpoint, or two local pairs.
        (self.server.root / "other").mkdir()
        await self.dialog(action="save", mode=1, delete=True, masks=MASKS, checkSwitch=True)
        other = await self.dialog(site="Other", action="save", mode=0, delete=False, masks="")
        check(not other["delete"] and other["masks"] == ".DS_Store", "profile inherited settings")
        original = await self.dialog(action="save", checkSwitch=True)
        check(original["mode"] == 1 and original["delete"] and original["masks"] == MASKS,
              "original settings changed")
        other = await self.dialog(site="Other", action="save")
        check(other["mode"] == 0 and not other["delete"] and not other["masks"], "empty masks lost")

        # With history disabled one-sided files must be copied back, even if
        # one-way mirroring previously had deletion enabled.
        put(self.left / "here")
        put(self.right / "there")
        put(self.left / "cache/skip")
        put(self.right / ".DS_Store")
        await self.dialog(mode=2, track=False)
        (self.left / "there").rename(self.server.root / "there")
        (self.right / "here").rename(self.server.root / "here")
        result = await self.dialog()
        check(not result["track"] and not result["baseline"] and not result["delete"], result)
        common = {"here": b"original", "there": b"original"}
        expect(self.left, {**common, "cache": None, "cache/skip": b"original"})
        expect(self.right, {**common, ".DS_Store": b"original"})

    async def timestamps(self):
        # Different UTC offsets for these dates in Europe/Berlin.
        put(self.left / "winter")
        put(self.right / "summer", stamp=SUMMER)
        for root in [self.left, self.right]:
            put(root / "nested/stable", b"x" * 65536)
        for changed in [False, True]:
            if changed:
                put(self.left / "winter", b"changedL", WINTER + 120)
                put(self.right / "summer", b"changedR", SUMMER + 120)
            result = await self.dialog(**({} if changed else BOTH))
            check(sorted(row[1] for row in result["rows"]) == ["summer", "winter"], "wrong transfers")
            if PROTOCOL == "sftp":
                for op in ("upload", "download"):
                    count = sum(n for kind, n in self.server.operations if kind == op)
                    check(count == 8, f"{op}: expected 8 bytes, got {count}")
            for root in (self.left, self.right):
                expect(root, {"winter": b"changedL" if changed else b"original",
                              "summer": b"changedR" if changed else b"original",
                              "nested": None, "nested/stable": b"x" * 65536})
            await self.unchanged()

    async def reset(self):
        for root in (self.left, self.right):
            for name in ["A 1/sub/file", "B/sub/file", "left.txt", "right.txt", "nested/stable",
                         "cache/protected", ".DS_Store", "skip.tmp"]:
                put(root / name, name.encode())
        expected = tree(self.left)
        await self.dialog(**BOTH)
        if PROTOCOL != "local":
            other = await self.dialog(site="Other", **BOTH)
            check(not other["baseline"], "history leaked across profiles")
        for root, names in [(self.left, ["A 1", "right.txt", ".DS_Store"]),
                            (self.right, ["B", "left.txt", "skip.tmp", "cache"])]:
            for name in names:
                (root / name).rename(self.server.root / name)
        before = tree(self.left), tree(self.right)
        for action in ["cancel-delete", "cancel-reset", "reset"]:
            preview = await self.dialog(action=action)
            check(len(preview["rows"]) == 8 and all(a.startswith("Delete") for a, _ in preview["rows"]),
                  "expected eight pending deletions before reset")
            expect(self.left, before[0])
            expect(self.right, before[1])
        result = await self.dialog()
        check(not result["baseline"] and result["track"] and result["mode"] == 2 and
              result["masks"] == MASKS, "reset lost settings or retained history")
        check(not any(a.startswith("Delete") for a, _ in result["rows"]), "delete after reset")
        check(not any(op in ("rmdir", "remove") for op, _ in self.server.operations), "SFTP deletion")
        expect(self.left, {k: v for k, v in expected.items() if k != ".DS_Store"})
        expect(self.right, {k: v for k, v in expected.items() if k not in ("cache", "cache/protected", "skip.tmp")})
        await self.unchanged()
        if PROTOCOL != "local":
            check((await self.dialog(site="Other", action="save"))["baseline"], "other history lost")

    async def history(self):
        binary = bytes(range(256)) * 1024 + b"x"
        for root in [self.left, self.right]:
            put(root / "empty.bin", b"")
            put(root / "unchanged.bin", binary)
            put(root / "tail.bin", binary)
            for name in ["A 1/sub/file", "B/sub/file", "keep/sub/file", "keep/.DS_Store",
                         "keep/cache/secret", "edited/sub/file", "added/sub/file",
                         "left.txt", "right.txt", "conflict"]:
                put(root / name)
        await self.dialog(**BOTH)
        for root, names in [(self.left, ["A 1", "keep", "edited", "right.txt", "conflict",
                                            "empty.bin", "unchanged.bin", "tail.bin"]),
                            (self.right, ["B", "added", "left.txt"])]:
            for name in names:
                (root / name).rename(self.server.root / name)
        # Same size and timestamp, only a content check can see the edits.
        put(self.right / "edited/sub/file", b"changed!")
        put(self.right / "conflict", b"changed!")
        put(self.right / "tail.bin", binary[:-1] + b"y")
        put(self.left / "added/new")
        result = await self.dialog(confirm=True)
        deletes = sorted(n for a, n in result["rows"] if a.startswith("Delete"))
        check(deletes == sorted(["A 1", "A 1/sub", "A 1/sub/file", "B", "B/sub", "B/sub/file",
                                 "keep/sub", "keep/sub/file", "left.txt", "right.txt",
                                 "empty.bin", "unchanged.bin"]), deletes)
        common = {"tail.bin": binary[:-1] + b"y",
                  "added": None, "added/new": b"original", "added/sub": None,
                  "added/sub/file": b"original", "edited": None, "edited/sub": None,
                  "edited/sub/file": b"changed!", "conflict": b"changed!"}
        expect(self.left, common)
        expect(self.right, {**common, "keep": None, "keep/.DS_Store": b"original",
                            "keep/cache": None, "keep/cache/secret": b"original"})
        await self.unchanged()

    async def recovery(self):
        for mode, (src, dst) in enumerate([(self.left, self.right), (self.right, self.left)]):
            if mode:
                self.fresh_dirs()
            for side in (src, dst):
                put(side / "old")
                put(side / "folder/stable")
            put(dst / "cache/keep", b"protected")
            put(src / ".DS_Store", b"metadata")
            await self.dialog(**BOTH)
            # An old baseline would mistake these missing paths for intentional deletions.
            for name in ("old", "folder"):
                (src / name).rename(self.server.root / f"removed-{mode}-{name}")
            payloads = {f"payload-{n}": bytes([65 + n]) * 65536 for n in range(3)}
            for name, data in payloads.items():
                put(src / name, data)
            await self.dialog(action="interrupt", mode=mode, delete=False)
            partial = tree(dst)
            copied = {name for name in payloads if name in partial}
            check(len(copied) == 1, f"expected one completed transfer, got {copied}")
            saved = {"old": b"original", "folder": None, "folder/stable": b"original"}
            protected = {"cache": None, "cache/keep": b"protected"}
            expect(dst, {**saved, **protected, **{name: payloads[name] for name in copied}})
            expect(src, {**payloads, ".DS_Store": b"metadata"})

            result = await self.dialog(action="recover", **BOTH)
            planned = {name for _, name in result["rows"]}
            check(planned == (payloads.keys() - copied) | {"old", "folder"}, result)
            expect(src, {**saved, **payloads, ".DS_Store": b"metadata"})
            expect(dst, {**saved, **payloads, **protected})
            await self.unchanged()

    async def partial(self):
        name = "payload-large"
        data = b"".join(n.to_bytes(4, "big") * 1024 for n in range(1024))
        for mode, (src, dst) in enumerate([(self.left, self.right), (self.right, self.left)]):
            if mode:
                self.fresh_dirs()
            await self.dialog(**BOTH)
            put(src / name, data)
            await self.dialog(action="interrupt-file", mode=mode, delete=False)
            expect(src, {name: data})
            incomplete = tree(dst)
            partial_name = name + ".filepart" if PROTOCOL == "sftp" else name
            check(set(incomplete) == {partial_name}, f"unexpected partial paths: {list(incomplete)}")
            prefix = next(iter(incomplete.values()))
            check(0 < len(prefix) < len(data) and data.startswith(prefix), "invalid partial file")
            expected = "Download" if mode else "Upload"
            if PROTOCOL == "scp":
                # Exercise both a remote edit before comparison and a local edit
                # after preview. Each changes one byte without changing metadata.
                for changed in (self.right, self.left):
                    path = changed / name
                    original = path.read_bytes()
                    stamp = path.stat().st_mtime_ns
                    edited = b"X" + original[1:]
                    if changed == self.right:
                        path.write_bytes(edited)
                        os.utime(path, ns=(stamp, stamp))
                    await self.dialog(action="retry-conflict", editLocal=changed == self.left, **BOTH)
                    expect(src, {name: edited if changed == src else data})
                    expect(dst, {name: edited if changed == dst else prefix})
                    path.write_bytes(original)
                    os.utime(path, ns=(stamp, stamp))
            # Same source size, shorter but genuinely newer destination. The
            # retry must never apply to a second path with the same sizes.
            put(src / "neighbor", data)
            put(dst / "neighbor", b"edited", SUMMER)
            retry = await self.dialog(action="preview-retry", mode=mode, delete=False)
            check(retry["rows"] == [[expected, name]], retry)
            result = await self.dialog(action="recover", **BOTH)
            opposite = "Upload" if mode else "Download"
            check(sorted(result["rows"]) == sorted([[expected, name], [opposite, "neighbor"]]), result)
            if PROTOCOL == "sftp":
                count = sum(n for kind, n in self.server.operations if kind == expected.lower())
                check(count == len(data) - len(prefix), f"expected {len(data)-len(prefix)} bytes, got {count}")
            print("recovered", expected, len(prefix), "of", len(data), flush=True)
            expect(src, {name: data, "neighbor": b"edited"})
            expect(dst, {name: data, "neighbor": b"edited"})
            await self.unchanged()

    def fresh_dirs(self):
        for directory in (self.left, self.right):
            if directory.exists():
                directory.rename(self.server.root / (directory.name + "-previous"))
            directory.mkdir()


async def main():
    failures = []
    with tempfile.TemporaryDirectory(prefix="freescp-sync-") as temp:
        root = Path(temp).resolve()
        async with backend(PROTOCOL, root) as server:
            scenarios = [Session.filters, Session.mirror, Session.profiles, Session.timestamps, Session.reset, Session.history]
            if PROTOCOL != "local":
                scenarios.extend([Session.partial, Session.recovery])
            for scenario in scenarios:
                print(PROTOCOL, scenario.__name__, flush=True)
                server.root = root / scenario.__name__
                server.root.mkdir()
                (server.root / ".sync-test").touch()
                session = Session(server)
                session.fresh_dirs()
                try:
                    await scenario(session)
                except Exception:
                    traceback.print_exc()
                    failures.append(scenario.__name__)
    check(not failures, f"{PROTOCOL} failed: {failures}")


if __name__ == "__main__":
    asyncio.run(main())
