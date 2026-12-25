"""Named pairs, including restart with the original and a different site."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    a, b = root / "a", root / "b"
    src, dst = a / "right", b / "right"
    (src / "tree").mkdir(parents=True)
    dst.mkdir(parents=True)
    for folder in (src, dst):
        (folder / "base").write_bytes(b"same")
        (folder / "conflict").write_bytes(folder.parent.name.encode())
    (src / "tree/child").write_bytes(b"nested")
    (dst / "reverse").write_bytes(b"reverse")
    async with backend("sftp", a) as first, backend("sftp", b) as second:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="server-sync-test",
                   TEST_PASS=first.password + "," + second.password,
                   TEST_PORTS=f"{first.port},{second.port}")
        for folder in (root/"local",root/"second",root/"other",src/"kept"):
            folder.mkdir()
        for folder in (root/"second",src/"kept"):
            (folder/"sample").write_text("original")
        for phase in ("create","restart"):
            env["WINSCP_UITEST"]="profiles-test|"+phase
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),30)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            assert not (root/"local/sample").exists()
            assert (src/"kept/sample").read_text()=="original"
        print("PASS management, profile restoration, excluded names, preview and history separation")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
