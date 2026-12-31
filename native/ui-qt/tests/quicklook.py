"""Run in the isolated graphical macOS guest only."""
import asyncio
from contextlib import AsyncExitStack
import os
from pathlib import Path
import struct
import sys
import tempfile
import zlib
from sync_servers import backend


def image(color):
    def chunk(tag, data):
        return struct.pack(">I", len(data))+tag+data+struct.pack(">I", zlib.crc32(tag+data))
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR",struct.pack(">IIBBBBB",640,480,8,2,0,0,0))
            + chunk(b"IDAT", zlib.compress((b"\0"+color*640)*480)) + chunk(b"IEND",b""))


def pdf(color):
    data=b"%PDF-1.4\n"
    stream=color+b" rg 0 0 640 480 re f\n"
    offsets=[]
    for obj in [b"/Type /Catalog /Pages 2 0 R", b"/Type /Pages /Kids [3 0 R] /Count 1",
                b"/Type /Page /Parent 2 0 R /MediaBox [0 0 640 480] /Resources <<>> /Contents 4 0 R",
                b"/Length %d >>\nstream\n"%len(stream)+stream+b"endstream"]:
        offsets.append(len(data))
        data+=b"%d 0 obj\n<< "%len(offsets)+obj+(b"" if obj.endswith(b"endstream") else b" >>")+b"\nendobj\n"
    start=len(data)
    data+=b"xref\n0 5\n0000000000 65535 f \n"+b"".join(b"%010d 00000 n \n"%n for n in offsets)
    return data+b"trailer << /Root 1 0 R /Size 5 >>\nstartxref\n%d\n%%%%EOF\n"%start


async def run(root):
    (root/".sync-test").touch()
    (root/"local").mkdir()
    (root/"local/red.png").write_bytes(image(bytes([255,0,0])))
    (root/"local/blue.png").write_bytes(image(bytes([0,0,255])))
    (root/"local/green.png").write_bytes(image(bytes([0,255,0])))
    (root/"local/cyan.png").write_bytes(image(bytes([0,255,255])))
    async with AsyncExitStack() as stack:
        servers=[]
        for i in range(2):
            directory=root/str(i)
            (directory/"right").mkdir(parents=True)
            (directory/".sync-test").touch()
            (directory/"right/same.pdf").write_bytes(pdf(b"0 1 0" if i else b"0 0 1"))
            for name,color in (("a",b"1 0 0"),("b",b"0 1 0"),("c",b"0 0 1"),("never",b"1 0 0")):
                (directory/"right"/(name+".pdf")).write_bytes(pdf(color))
            (directory/"right/large.txt").write_bytes(b"z"*3000000)
            servers.append(await stack.enter_async_context(backend("sftp",directory)))
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),TMPDIR=str(root),
                 FREESCP_KEYCHAIN="off",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
                 TEST_PORTS=",".join(str(s.port) for s in servers),TEST_PASS=",".join(s.password for s in servers),
                 WINSCP_UITEST="quicklook-test")
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),110)==0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        for s in servers:
            assert ("open",b"/never.pdf") not in s.operations
            assert ("open",b"/same.pdf") in s.operations
            assert not any(op in ("upload","remove") for op,path in s.operations)
        assert not list(root.glob("freescp-preview-*"))
        print("PASS two SFTP servers, no upload, no leftover copies")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
