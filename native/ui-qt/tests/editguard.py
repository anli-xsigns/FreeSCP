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
    tree.mkdir()
    (root/"local").mkdir()
    for folder in [tree,root/"local"]:
        (folder/"note.txt").write_bytes(b"base")
    (tree/"external.txt").write_bytes(b"original")
    async with backend("sftp", root) as server:
        server.edit_fixture=True
        (root / "tmp").mkdir()
        env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="editguard-test",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        for folder in [tree,root/"local"]:
            assert (folder/"note.txt").read_bytes()==(b"retained" if folder==tree else b"recreated")
        assert (tree/"external.txt").read_bytes()==b"outside"
        assert not list(tree.glob(".freescp-*"))
        copies=[p.read_bytes() for p in root.glob("Library/Application Support/**/recovery/*/note.txt")]
        if sys.platform=="darwin":
            assert b"retained" in copies and b"mine" in copies
        print("PASS conflict tests, staged writes",sum(op=="upload" for op,path in server.operations))
        assert sum(op=="upload" for op,path in server.operations)==5


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
