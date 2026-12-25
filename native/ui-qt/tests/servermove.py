"""Only disposable loopback SFTP roots. Record verification and removal ordering."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import asyncssh
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    a, b = root / "a", root / "b"
    src, dst = a / "right", b / "right"
    for server in (src, dst):
        (server / "out").mkdir(parents=True)
    (src / "tree/sub/empty").mkdir(parents=True)
    payload = os.urandom(32768)
    for name in ["forward", "cancel", "tree/sub/entry", "changed", "corrupt", "blocked"]:
        (src / name).write_bytes(payload)
    (dst / "reverse").write_bytes(payload)
    for name in ["skip", "abort", "offline"]:
        (src / name).write_bytes(payload)
    (dst / "out/skip").write_bytes(b"existing")
    trace = []
    altered = set()

    def audit(server, op, path):
        name = os.fsdecode(path).lstrip("/")
        trace.append((server, op, name))
        if server == "a" and name == "blocked" and op == "remove" and phase == "first":
            raise asyncssh.SFTPPermissionDenied("controlled failure")
        if server == "b" and name in ("out/changed", "out/corrupt") and op == "open" and name not in altered:
            file = src / "changed" if name.endswith("changed") else dst / name
            if file.exists() and file.stat().st_size == len(payload):
                stamp = file.stat()
                file.write_bytes(bytes([payload[0] ^ 1]) + payload[1:])
                os.utime(file, ns=(stamp.st_atime_ns, stamp.st_mtime_ns))
                altered.add(name)

    async with backend("sftp", a) as first, backend("sftp", b) as second:
        second.disconnect_fixture = True
        first.audit = lambda op, path: audit("a", op, path)
        second.audit = lambda op, path: audit("b", op, path)
        for phase in ["first", "restart"]:
            if phase == "restart":
                before = sum(n for op, n in second.operations if op == "upload")
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                       WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="server-move-test|" + phase,
                       TEST_PASS=first.password + "," + second.password,
                       TEST_PORTS=f"{first.port},{second.port}")
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 45) == 0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            if phase == "first":
                assert (src / "blocked").read_bytes() == payload
            else:
                assert before == sum(n for op, n in second.operations if op == "upload")
    assert not (src / "blocked").exists() and (dst / "out/blocked").read_bytes() == payload
    assert not (src / "forward").exists() and (dst / "out/forward").read_bytes() == payload
    assert not (dst / "reverse").exists() and (src / "out/reverse").read_bytes() == payload
    assert not (src / "tree").exists() and (dst / "out/tree/sub/entry").read_bytes() == payload
    assert (dst / "out/tree/sub/empty").is_dir()
    assert (src / "cancel").exists() and not (dst / "out/cancel").exists()
    assert (dst / "out/skip").read_bytes() == b"existing"
    assert not (dst / "out/abort").exists()
    assert all((src / name).read_bytes() == payload for name in ["skip", "abort", "offline"])
    assert len(altered) == 2 and all((src / name).exists() for name in ["changed", "corrupt"])
    for n, (endpoint, op, name) in enumerate(trace):
        if op != "remove":
            continue
        other = "b" if endpoint == "a" else "a"
        assert name in ("forward", "reverse", "tree/sub/entry", "blocked")
        reads = [x for x in trace[:n] if x[1] == "open"]
        assert reads[-2:] == [(other, "open", "out/" + name), (endpoint, "open", name)], reads[-2:]
        print("verified before removal", name, reads[-2:])
    print("PASS verified moves, byte mutations, restart and retry without upload")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
