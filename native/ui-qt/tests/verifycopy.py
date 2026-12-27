"""Disposable local and two-server SFTP queue verification."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    for folder in ("input","output","a/right","b/right"):
        (root/folder).mkdir(parents=True)
    for name in ("input/local","input/upload","input/decline","input/altered","a/right/download","a/right/relay"):
        (root/name).write_bytes(b"abc")
    (root/"input/text").write_bytes(b"a\nb\n")
    (root/"a/right/converted").write_bytes(b"a\r\nb\r\n")
    async with backend("sftp",root/"a") as first, backend("sftp",root/"b") as second:
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                 WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="panel-test|verify",
                 TEST_PASS=first.password+","+second.password,TEST_PORTS=f"{first.port},{second.port}")
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),65)==0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
    assert (root/"a/right/text").read_bytes()==b"a\r\nb\r\n"
    assert (root/"output/converted").read_bytes()==b"a\nb\n"
    assert (root/"input/decline").read_bytes()==(root/"input/altered").read_bytes()==b"abc"
    assert (root/"a/right/altered").read_bytes()==(root/"b/right/relay").read_bytes()==b"abx"
    print("PASS binary copies, LF and CRLF, denied consent and tamper retain original")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
