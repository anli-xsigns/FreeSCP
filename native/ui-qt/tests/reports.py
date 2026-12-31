"""Compare SFTP transfer details with isolated trees."""
import asyncio
from pathlib import Path
import sys
import tempfile
from sync_servers import backend

async def run(root):
    (root/".sync-test").touch()
    (root/"tree/nested").mkdir(parents=True)
    (root/"right").mkdir()
    (root/"out").mkdir()
    for name in ("skip.bin","nested/good","blocked"):
        (root/"tree"/name).write_bytes(b"test")
    for key in ("local","sftp"):
        folder=root/("source-"+key)
        folder.mkdir()
        for i in range(10):
            (folder/str(i)).write_text(str(i))
    for dst in (root/"retry",root/"right/retry"):
        dst.mkdir()
        for i in range(4,10):
            (dst/(str(i)+".txt")).write_text("keep")
    async with backend("sftp",root) as server:
        server.deny_fixture=True
        (root / "tmp").mkdir()
        env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="report-test",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        for phase in ("create","retry"):
            env["WINSCP_UITEST"]="retry-files-test|"+phase
            child=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(child.wait(),40)==0
            finally:
                if child.returncode is None:
                    child.kill()
                    await child.wait()
    for dst in (root/"retry",root/"right/retry"):
        assert sorted(i.read_text() for i in dst.iterdir())==["0","1"]+["keep"]*6
    for name in ("out","right"):
        tree=root/name/"tree"
        assert (tree/"nested/good").read_bytes()==b"test"
        assert (tree/"skip.bin").exists()==(name=="right")
    print("PASS file contents and exclusions")

with tempfile.TemporaryDirectory() as home:
    asyncio.run(run(Path(home).resolve()))
