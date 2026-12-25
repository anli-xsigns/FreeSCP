"""Run diffmerge against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    tree = root / "right"
    tree.mkdir()
    local=root/"left"
    local.mkdir()
    for name,a,b in [("change","Ä\nsame\nleft","B\r\nsame\r\nright\r\n"),
                     ("insert","A\nB\nC","A\r\nC\r\n"),("delete","A\nC","A\r\nB\r\nC\r\n"),
                     ("binary","A","B\0C"),("locked","a","b")]:
        (local/name).write_bytes(a.encode("utf-8"))
        (tree/name).write_bytes(b.encode("utf-16-le") if name=="binary" else
                                b"\xff\xfe"+b.encode("utf-16-le") if name=="change" else b.encode())
    (tree/"locked").chmod(0o444)
    async with backend("sftp",root) as server:
        (root / "tmp").mkdir()
        env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="diffmerge-test",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        assert (local/"change").read_bytes()=="Ä\nsame\nright".encode()
        assert (tree/"change").read_bytes()==b"\xff\xfe"+"Ä\r\nsame\r\nright\r\n".encode("utf-16-le")
        assert (tree/"insert").read_bytes()==b"A\r\nB\r\nC\r\n"
        assert (tree/"delete").read_bytes()==b"A\r\nC\r\n"
        assert (tree/"locked").read_bytes()==b"b"
        assert sum(op=="upload" for op,path in server.operations)==3
        print("PASS exact UTF-8 and UTF-16 bytes, EOL, additions and deletions")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
