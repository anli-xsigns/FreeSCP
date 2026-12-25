"""Run endings against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    tree = root / "right"
    import shutil
    tree.mkdir()
    data={"untouched": b"x\ny\r\n", "mixed":b"\xef\xbb\xbfA\n\r\nB","windows":b"a\r\n\r\nb\r\n",
          "unix.txt":"ä\n\nΩ".encode("utf-16")}
    for name,raw in data.items():
        (tree/name).write_bytes(raw)
    shutil.copytree(tree,root/"local")
    async with backend("sftp",root) as server:
        (root / "tmp").mkdir()
        env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="endings-test",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        for folder in [tree,root/"local"]:
            assert (folder/"untouched").read_bytes()==data["untouched"]
            assert (folder/"mixed").read_bytes()==b"\xef\xbb\xbfA\r\n\r\nB"
            assert (folder/"windows").read_bytes()==b"a\n\nb\n"
            assert (folder/"unix.txt").read_bytes()=="ä\r\n\r\nΩ".encode("utf-16")
        assert sum(op=="upload" for op,path in server.operations)==3
        print("PASS exact local and remote bytes, three uploads")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
