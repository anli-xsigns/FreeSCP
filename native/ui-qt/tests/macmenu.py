"""Run inside the dedicated graphical test VM only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    (root/"right").mkdir()
    (root/"out").mkdir()
    for name in ("one","two"):
        (root/name).write_bytes(os.urandom(1000))
    (root/"watch").mkdir()
    (root/"watch/tracked").write_bytes(b"old")
    (root/"right/tracked").write_bytes(b"old")
    (root/"three").write_bytes(os.urandom(8000))
    async with backend("sftp",root) as server:
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 FREESCP_KEYCHAIN="off",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
                 SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
        for phase in ("init","run","show","restart","background"):
            env["WINSCP_UITEST"]=("menu-test|" if phase in ("init","run","background") else "dock-test|")+phase
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            if phase in ("run","background"):
                driver=await asyncio.create_subprocess_exec(sys.argv[2],str(root),str(app.pid),phase)
                if await asyncio.wait_for(driver.wait(),90)!=0:
                    if app.returncode is None: app.kill()
                    raise AssertionError("AX driver failed")
            assert await asyncio.wait_for(app.wait(),20)==0
        assert (root/"out/three").read_bytes()==(root/"three").read_bytes()
        for name in ("one","two"):
            assert (root/name).read_bytes()==(root/"out"/name).read_bytes()


with tempfile.TemporaryDirectory() as folder:
    asyncio.run(run(Path(folder).resolve()))
