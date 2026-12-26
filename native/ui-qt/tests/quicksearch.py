"""Run offscreen with an optional ephemeral SFTP endpoint."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile


async def run(folder,language,**extra):
    root=Path(folder).resolve()
    (root/".sync-test").touch()
    (root/"source").mkdir()
    (root/"source/original.txt").write_text("test")
    env=dict(PATH=os.environ["PATH"], HOME=str(root), CFFIXED_USER_HOME=str(root),
             QT_QPA_PLATFORM="offscreen", FREESCP_KEYCHAIN="off", SYNC_ROOT=str(root),
             XDG_CONFIG_HOME=str(root), FREESCP_LANGUAGE=language,
             WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="quicksearch-test", **extra)
    app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
    try:
        assert await asyncio.wait_for(app.wait(),20)==0
        assert (root/"source/original.txt").read_text()=="test"
    finally:
        if app.returncode is None:
            app.kill()
            await app.wait()


async def main():
    for lang in ("en","de"):
        with tempfile.TemporaryDirectory() as tmp:
            if "--sftp" in sys.argv:
                from sync_servers import backend
                root=Path(tmp).resolve()
                (root/"right").mkdir()
                async with backend("sftp",root) as server:
                    await run(tmp,lang,SYNC_PORT=str(server.port),SYNC_PASSWORD=server.password)
            else:
                await run(tmp,lang)


asyncio.run(main())
