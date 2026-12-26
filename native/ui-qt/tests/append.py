"""Exercise overwrite decisions on local and loopback SFTP targets."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from datetime import datetime, timezone
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    remote, out = root / "right", root / "out"
    remote.mkdir()
    out.mkdir()
    for name in ("cancel","change","local","up","down","drop"):
        ((remote if name=="down" else root)/name).write_bytes(b"DEF")
        ((remote if name in ("up","drop") else out)/name).write_bytes(b"ABC")
    async with backend("sftp",root) as server:
        server.drop_after_publish=True
        server.published=0
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", TZ="Europe/Berlin",
                   SYNC_ROOT=str(root), WINSCP_QUERY_ANSWER="Connect Once", SYNC_PASSWORD=server.password,
                   SYNC_PORT=str(server.port), WINSCP_UITEST="append-test")
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 35) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
    for name in ("cancel","change","local","up","down","drop"):
        assert ((remote if name=="down" else root)/name).read_bytes()==b"DEF"
        target=((remote if name in ("up","drop") else out)/name).read_bytes()
        assert target==dict(cancel=b"ABC",change=b"XYZDEF").get(name,b"ABCDEF"), (name,target)
    assert server.published==1
    print("PASS byte-accurate append, no source removal, cancel and changed destination")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
