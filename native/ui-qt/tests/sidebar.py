"""Run preview against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    tree = root / "right"
    (tree / "data").mkdir(parents=True)
    (tree / "data/text.txt").write_text("Grüße")
    (tree / "data/large.txt").write_bytes(b"Z" * (3*1024*1024))
    (tree / "data/sub").mkdir()
    (tree / "data/bad.bin").write_bytes(bytes(3))
    async with backend("sftp", root) as server:
        def audit(op, path):
            if op=="open":
                assert (root / "start").exists()
                if path.endswith(b"/large.txt"):
                    (root / "reading").touch()
        server.audit = audit
        (root / "tmp").mkdir()
        env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="sidebar-test|first",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        assert (tree / "data/text.txt").read_text()=="Grüße"
        assert not any(op in ("upload","remove","rmdir") for op,path in server.operations)
        print("opens", [path for op,path in server.operations if op=="open"])
        assert [path for op,path in server.operations if op=="open"] == [b"/data/text.txt",b"/data/large.txt"]
        assert not list((root / "tmp").glob("freescp-preview-*"))
        env["WINSCP_UITEST"]="sidebar-test|restart"
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        assert await asyncio.wait_for(app.wait(),30)==0
        print("PASS on demand, no upload, clean staging")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
