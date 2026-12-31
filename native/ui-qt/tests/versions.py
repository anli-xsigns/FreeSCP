"""Run editguard against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    tree = root / "right"
    for folder in [tree,root/"local"]:
        for sub in ("a","b","versions"):
            (folder/sub).mkdir(parents=True)
        (folder/"a/file").write_bytes(b"original")
        (folder/"b/file").write_bytes(b"another")
        (folder/"versions/unrelated").write_bytes(b"keep")
        (folder/"batch/sub").mkdir(parents=True)
        (folder/"batch/sub/match.txt").write_bytes(b"previous")
        (folder/"batch/ignore.bin").write_bytes(b"old-bin")
        (folder/"blocked").write_bytes(b"protected")
    (root/"from/batch/sub").mkdir(parents=True)
    (root/"from/batch/sub/match.txt").write_bytes(b"replacement")
    (root/"from/batch/fresh.txt").write_bytes(b"create")
    (root/"from/batch/ignore.bin").write_bytes(b"ignore")
    (root/"from/blocked").write_bytes(b"do not move")
    for sub in ("moveLocal","moveRemote","copy","upload"):
        (root/sub).mkdir()
        (root/sub/"file").write_bytes(b"new")
        (root/sub/"new").write_bytes(b"moving")
    async with backend("sftp", root) as server:
        server.edit_fixture=True
        async def space(path):
            free=0 if os.fsdecode(path).strip("/")=="versions" and (root/".full").exists() else 500
            return os.statvfs_result((4096,4096,1000,900,free,0,0,0,0,255))
        server.space=space
        (root / "tmp").mkdir()
        env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="versions-test",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        for folder in [tree,root/"local"]:
            assert (folder/"a/file").read_bytes()==b"blocked"
            assert (folder/"versions/unrelated").read_bytes()==b"keep"
            assert sorted(f.read_bytes() for f in (folder/"versions").glob("freescp-version-*"))==[b"another",b"one",b"previous",b"three"]
        print("PASS verified retained bytes, original paths and unrelated file")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
