"""Exercise overwrite decisions on local and loopback SFTP targets."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from datetime import datetime, timezone
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    remote, out = root / "right", root / "out"
    for d in [remote, out, root / "dir", out / "file"]:
        d.mkdir()
    for path in [root / "a", root / "b", root / "up", remote / "down", root / "file",
                 out / "a", out / "b", out / "dir", remote / "up", out / "down",
                 root / "ambiguous", out / "ambiguous"]:
        old = path.parent == out or path == remote / "up"
        path.write_bytes(b"old" if old else b"new contents")
        stamp = datetime(2026, 3, 28 if old else 30, 12, 15, tzinfo=timezone.utc).timestamp()
        if path == root / "ambiguous":
            stamp = datetime(2026, 10, 25, 1, 15, tzinfo=timezone.utc).timestamp()
        os.utime(path, (stamp, stamp))
    for i, name in enumerate(("recent", "equal", "older", "separate")):
        (root / name).write_bytes(b"source")
        (out / name).write_bytes(b"destination")
        os.utime(root / name, (1711111111, 1711111111))
        os.utime(out / name, (1711111111, 1711111111 + 60 * (i - 1)))
    for path in (remote / "taken", remote / "rename", out / "rename"):
        path.write_bytes(b"existing")
    (root / "rename").write_bytes(b"renamed content")
    payload = os.urandom(524288)
    for path in (root / "resume-up", remote / "resume-down", root / "wrong"):
        path.write_bytes(payload)
    for path in (remote / "resume-up.filepart", out / "resume-down.filepart"):
        path.write_bytes(payload[:131072])
    (remote / "wrong.filepart").write_bytes(b"x" * 131072)
    async with backend("sftp", root) as server:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", TZ="Europe/Berlin",
                   SYNC_ROOT=str(root), WINSCP_QUERY_ANSWER="Connect Once", SYNC_PASSWORD=server.password,
                   SYNC_PORT=str(server.port), WINSCP_UITEST="conflict-test")
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 35) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        for name in ("resume-up.filepart", "resume-down"):
            starts = [offset for key, offset in server.first_offsets if key == name]
            print("verified and resumed", name, starts)
            assert starts == [0, 0, 131072], starts
    assert not (root / "a").exists() and (root / "b").read_bytes() == b"new contents"
    for path in [out / "a", remote / "up", out / "down"]:
        assert path.read_bytes() == b"new contents"
    for path in [out / "b", out / "dir", out / "ambiguous"]:
        assert path.read_bytes() == b"old"
    assert (out / "file").is_dir()
    assert not (root / "recent").exists() and (out / "recent").read_bytes() == b"source"
    for name in ("equal", "older", "separate"):
        assert (root / name).read_bytes() == b"source"
        assert (out / name).read_bytes() == b"destination"
    for path in (remote / "taken", remote / "rename", out / "rename", out / "copy.bin"):
        assert path.read_bytes() == b"existing"
    assert (remote / "unique").read_bytes() == b"renamed content"
    assert (remote / "wrong.filepart").read_bytes() == b"x" * 131072
    assert (root / "wrong").read_bytes() == payload and not (remote / "wrong").exists()
    assert (remote / "resume-up").read_bytes() == (out / "resume-down").read_bytes() == payload
    print("PASS byte comparison and source retention")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
