"""Run server trash against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    tree = root / "right"
    (tree / "data/folder").mkdir(parents=True)
    (tree / "parent/bin").mkdir(parents=True)
    (tree / "link").symlink_to("parent/bin")
    for path in ["data/file","data/folder/child","data/denied","data/extra","parent/bin/untracked"]:
        (tree / path).write_text(path)
    async with backend("sftp", root) as server:
        server.trash_fixture = True
        (root / "tmp").mkdir()
        for protocol in ["first","restart"]:
            env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                       WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="trash-test|"+protocol,
                       SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 90) == 0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            assert (tree / "data/denied").read_text()=="data/denied"
            if protocol=="first":
                assert not (tree / "data/file").exists() and not (tree / "data/folder").exists()
                assert not any(op in ("remove","rmdir") for op,path in server.operations)
                (tree / "data/file").write_text("second")
        assert (tree / "data/recovered").read_text()=="data/file"
        assert (tree / "data/folder/child").read_text()=="data/folder/child"
        assert list((tree / "parent/bin").iterdir())==[tree / "parent/bin/untracked"]
        assert all(path.startswith(b"/parent/bin/") for op,path in server.operations if op in ("remove","rmdir"))
        assert (tree / "parent/bin/untracked").read_text()=="parent/bin/untracked"
        assert not any(op in ("download","upload") for op,path in server.operations)
        for fixture in [tree/"undo",root/"undo"]:
            (fixture/"sub").mkdir(parents=True)
            for name in ("one","two","changed","denied"):
                (fixture/name).write_bytes(name.encode())
        env["WINSCP_UITEST"]="trash-test|undo"
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),90)==0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        for fixture in [tree/"undo",root/"undo"]:
            assert (fixture/"one").read_bytes()==b"one" and (fixture/"two").read_bytes()==b"two"
            assert (fixture/"altered").read_bytes()==b"mutated" and not (fixture/"changed").exists()
        assert not any(op=="upload" for op,path in server.operations)
        assert (tree/"undo/denied").read_bytes()==b"denied"
        assert list((tree/"parent/bin").iterdir())==[tree/"parent/bin/untracked"]
        for name in ("legacy","normal","changed","linked","tree/child","unsafe/child","restricted"):
            f=tree/"data"/name
            f.parent.mkdir(exist_ok=True)
            f.write_text(name)
        env["WINSCP_UITEST"]="trash-test|retention"
        server.protect_retention=True
        start=len(server.operations)
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
        try:
            assert await asyncio.wait_for(app.wait(),90)==0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        removed=[path for op,path in server.operations[start:] if op in ("remove","rmdir")]
        assert len(removed)==3 and all(p.startswith(b"/parent/bin/") for p in removed)
        assert (tree/"parent/bin/untracked").read_text()=="parent/bin/untracked"
        print("PASS trash, undo, retention and isolated removals")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
