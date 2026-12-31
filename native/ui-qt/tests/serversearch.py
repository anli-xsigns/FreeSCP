"""Only isolated SFTP fixtures and offscreen views."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    a,b=root/"a",root/"b"
    for directory in (a,b):
        tree=directory/"right"
        for name in ("scope","scope/sub","outside","slow","denied"):
            path=tree/name
            path.mkdir(parents=True,exist_ok=True)
            (path/"same.txt").write_bytes(b"hello")
        for name,value in (("short.txt",b"x"),("old.txt",b"older"),("different.log",b"hello")):
            (tree/"scope"/name).write_bytes(value)
        os.utime(tree/"scope/old.txt",(1325376000,1325376000))
        (tree/"scope/link").symlink_to("../outside")
    async with backend("sftp",a) as first,backend("sftp",b) as second:
        first.storage_fixture=second.storage_fixture=True
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                 WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="servers-test|names",
                 TEST_PASS=first.password+","+second.password,TEST_PORTS=f"{first.port},{second.port}")
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),60)==0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        for server in (first,second):
            assert all(op=="list" and b"outside" not in path and b"link" not in path
                       for op,path in server.operations),server.operations
            assert ("list",b"/scope/sub") in server.operations
        print("PASS two sessions, metadata only, no traversal through links")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
