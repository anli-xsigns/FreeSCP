"""Run file operations against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root, protocol):
    (root / ".sync-test").touch()
    tree = root / "right"
    for folder in (tree, root / "local"):
        folder.mkdir()
        for name in ("item", "item2", "item3", "exists"):
            (folder / (name+".txt")).write_text(name)
    async with backend(protocol, root) as server:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="fileops-test|"+protocol,
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
    for folder in (tree, root / "local"):
        assert (folder/"P-file-07.txt").read_text()=="item"
        assert (folder/"P-file2-08.txt").read_text()=="existing target"
        for name in ("item2","item3","exists"):
            assert (folder/(name+".txt")).read_text()==name
    print("PASS local and SFTP preview, extensions, numbering, collisions and partial failure")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve(),"sftp"))
