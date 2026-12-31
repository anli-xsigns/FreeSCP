"""Run storage analysis against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend, docker


async def run(root, protocol):
    (root / ".sync-test").touch()
    tree = root / "right"
    (tree / "data/nested").mkdir(parents=True)
    (tree / "data/empty").mkdir()
    (tree / "data/nested/large").write_bytes(b"x"*60)
    (tree / "data/middle").write_bytes(b"x"*30)
    (tree / "data/.small").write_bytes(b"x"*10)
    for delta, name in enumerate(("nested/large", "middle", ".small"), -1):
        timestamp=1700000000+delta
        os.utime(tree / "data" / name, (timestamp,timestamp))
    special = tree / "- test ' $() &"
    special.mkdir()
    (special / "three").write_bytes(b"x"*3)
    (special / "link").symlink_to("../data")
    for sub,size in (("one/deep/deeper",30),("one",1),("two",7),("three",9)):
        folder=tree/"sizes"/sub
        folder.mkdir(parents=True,exist_ok=True)
        (folder/"file").write_bytes(b"x"*size)
    (tree/"sizes/plain").write_bytes(b"plain")
    (tree/"stop/slow").mkdir(parents=True)
    (tree/"stop/zzz").mkdir()
    import shutil
    shutil.copytree(tree, root / "local", symlinks=True)
    shutil.copytree(tree / "data", root / "move-fixture")
    (tree / "partial/denied").mkdir(parents=True)
    (tree / "partial/denied/file").write_bytes(b"denied")
    (tree / "deletion/mixed").mkdir(parents=True)
    (tree / "deletion/mixed/one").write_bytes(b"one")
    (tree / "deletion/mixed/two").write_bytes(b"two")
    (tree / "deletion/untouched").mkdir()
    (tree / "slow").mkdir()
    (tree / "slow/file").write_bytes(b"test")
    for sub in ("a", "untouched"):
        (tree / "updates" / sub).mkdir(parents=True)
    (tree/"updates/a/change").write_bytes(b"a"*30)
    (root/"change").write_bytes(b"b"*50)
    async with backend(protocol, root) as server:
        server.storage_fixture = True
        if protocol == "sftp":
            import asyncssh
            def audit(op,path):
                if op=="rmdir" and path.rstrip(b"/").endswith(b"/mixed"):
                    raise asyncssh.SFTPPermissionDenied("fixture refuses final directory removal")
            server.audit=audit
        if protocol == "scp":
            server.before()
            docker("exec", server.container, "ln", "/home/test/data/middle", "/home/test/other-link")
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="storage-test|"+protocol,
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        if protocol=="sftp":
            before=list(server.operations)
            env.update(WINSCP_UITEST="storage-test|history", SYNC_PORT="0", SYNC_PASSWORD="")
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            assert await asyncio.wait_for(app.wait(), 20) == 0
            assert server.operations == before
            import csv
            from html.parser import HTMLParser
            with (root/"report.csv").open(encoding="utf-8", newline="") as stream:
                rows={r[0]:r for r in list(csv.reader(stream))[1:]}
            assert rows["'=SUM(2,3)"][3]=="123" and rows['/Ä,"<script>\n'][3]==""
            assert "private-marker" not in str(rows)
            class Offline(HTMLParser):
                def handle_starttag(self,tag,attrs):
                    assert tag in ("table","tr","th","td","pre","meta")
                    assert not any(k in ("src","href") or k.startswith("on") for k,_ in attrs)
            html=(root/"report.html").read_text()
            Offline().feed(html)
            assert "private-marker" not in html and "&lt;script&gt;" in html
            print("PASS CSV roundtrip, formulas, Unicode and offline HTML")
            visits=[name for op,name in server.operations if op=="list"]
            print("listings",visits)
            assert any(b"denied" in name for name in visits)
            assert visits.count(b"/deletion/untouched")==1 and visits.count(b"/data/empty")==1
            assert (tree / "deletion/mixed").is_dir() and not list((tree / "deletion/mixed").iterdir())
        assert not any(op in ("upload", "download") for op, path in server.operations)
        print("PASS", protocol, "metadata only", server.operations[:6])
        if protocol=="sftp":
            server.operations.clear()
            env.update(WINSCP_UITEST="storage-test|update",SYNC_PORT=str(server.port),SYNC_PASSWORD=server.password)
            app=await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(),50)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            visits=[name for op,name in server.operations if op=="list"]
            print("update listings",visits)
            assert visits.count(b"/updates/untouched")==1
            assert (tree/"updates/a/change").read_bytes()==b"b"*50
            print("PASS upload and isolated rechecks")
            # Previous deletion tests consumed the original files.
            (tree/"data/nested").mkdir(exist_ok=True)
            (tree/"data/nested/large").write_bytes(b"x"*60)
            (tree/"data/middle").write_bytes(b"x"*40)
            for mode in ("restore-seed", "restore-off", "restore", "restore-empty"):
                server.operations.clear()
                env.update(WINSCP_UITEST="storage-test|"+mode)
                app=await asyncio.create_subprocess_exec(sys.argv[1], env=env)
                try:
                    assert await asyncio.wait_for(app.wait(),30)==0
                finally:
                    if app.returncode is None:
                        app.kill()
                        await app.wait()
                if mode!="restore-seed":
                    visits=[path for op,path in server.operations if op=="list"]
                    assert all(path in (b"/",b"/data",b"/data/nested") for path in visits), visits
                    if mode=="restore-off":
                        baseline=visits
                    else:
                        assert visits==baseline,(visits,baseline)
            print("PASS saved history without recursive requests, disabled and deleted")
            server.operations.clear()
            env.update(WINSCP_UITEST="storage-test|sizes")
            app=await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(),45)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            visits=[path for op,path in server.operations if op=="list"]
            assert b"/stop/zzz" not in visits and visits.count(b"/sizes/three")==1, visits
            print("PASS server confirms reuse and no next folder after cancellation")
            server.operations.clear()
            env.update(WINSCP_UITEST="storage-test|browse")
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),60)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            visits=[path for op,path in server.operations if op=="list"]
            assert visits.count(b"/sizes/one/deep")==1 and visits.count(b"/sizes/two")==2, visits
            print("PASS automatic sizes, cache reuse and independent analysis")


for mode in sys.argv[2:] or ["sftp", "scp"]:
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(), mode))
