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
    assert not (root / "a").exists() and (root / "b").read_bytes() == b"new contents"
    for path in [out / "a", remote / "up", out / "down"]:
        assert path.read_bytes() == b"new contents"
    for path in [out / "b", out / "dir", out / "ambiguous"]:
        assert path.read_bytes() == b"old"
    assert (out / "file").is_dir()
    print("PASS byte comparison and source retention")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
