"""Check mask colors in two fresh offscreen processes."""
import asyncio
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    for folder in (root/"right",root/"local"):
        (folder/"cache").mkdir(parents=True)
        (folder/"other").mkdir()
        for name in ("error.log","a.log","data.sql","x.txt"):
            (folder/name).write_text(name)
    async with backend("sftp",root) as server:
      for phase in ("create","restart"):
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                 WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="colors-test|"+phase,
                 SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),45)==0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp)))
