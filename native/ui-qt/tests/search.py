"""Run search against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    tree = root / "right"
    import shutil
    import datetime
    (tree / "data/nested").mkdir(parents=True)
    for name,data in {"nested/a.txt":b"x"*131071+"Grüße".encode(),"nested/b.txt":"GRÜßE abc".encode(),
                      "large.txt":b"z"*1100000,"bad.txt":b"x"*10+bytes([255]),"small.txt":b"abc",
                      "old.txt":b"y"*40,"ignored.png":b"y"*100}.items():
        path=tree/"data"/name
        path.write_bytes(data)
        stamp=datetime.datetime(2026,1,1 if name=="old.txt" else 2,12).timestamp()
        os.utime(path,(stamp,stamp))
    for i in range(35):
        path=tree/"data"/(str(i)+".slow")
        path.write_bytes("Grüße".encode()+b"x"*150000)
        os.utime(path,(stamp,stamp))
    shutil.copytree(tree,root/"local")
    reads=[]
    async with backend("sftp", root) as server:
        def audit(op, path):
            if op=="open" and path.endswith(b".slow"):
                import time
                time.sleep(.045)
            if op=="open": reads.append(((root/"mode").read_text(),path))
        server.audit = audit
        (root / "tmp").mkdir()
        env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="search-test",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        for phase in ("save","restart"):
            env["SEARCH_PHASE"]=phase
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 90) == 0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
        assert all(mode in ("2","3","4","5") for mode,path in reads),reads
        for mode in ("2","3","4"):
            assert sorted(path for m,path in reads if m==mode)==[b"/data/bad.txt",b"/data/nested/a.txt",b"/data/nested/b.txt"],reads
        assert 0<sum(m=="5" for m,path in reads)<35
        assert not any(op in ("upload","remove","rmdir") for op,path in server.operations)
        print("PASS filtered downloads",len(reads),sum(n for op,n in server.operations if op=="download"))


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
