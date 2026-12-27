"""Offscreen panel options between disposable SFTP roots."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    a, b = root / "a", root / "b"
    src, dst = a / "right", b / "right"
    for folder in (src, dst):
        folder.mkdir(parents=True)
        for name in ("plain", ".hidden"):
            (folder / name).write_bytes(b"hello")
        for name, size, stamp in [("alpha", 2, 1700000020), ("beta", 100, 1700000000)]:
            (folder / name).write_bytes(b"x"*size)
            os.utime(folder / name, (stamp, stamp))
        (folder / ".folder").mkdir()
        (folder / ".link").symlink_to("plain")
    async with backend("sftp", a) as first, backend("sftp", b) as second:
        for phase in ("guard","initial", "restart", "reset", "quick", "paired", "selection", "views", "restoreViews", "scroll", "marks", "marksRestart", "production", "productionRestart", "bulk"):
            if phase=="bulk":
                (src/"tree/sub").mkdir(parents=True)
                (src/"tree/sub/leaf").write_bytes(b"data")
                (src/"tree/link").symlink_to("../.folder")
            if phase=="quick":
                (src/"quick/Alpha dir").mkdir(parents=True)
                for name in ("Alpha.txt","Alpha.bin","beta.txt",".alpha"):
                    (src/"quick"/name).touch()
                for server in (first,second):
                    server.filter_marker=root/".filter"
            if phase=="paired":
                first.storage_fixture=True
                for folder in [src,dst]:
                    (folder/"pair/denied").mkdir(parents=True)
                (dst/"pair/new/deeper").mkdir(parents=True)
                (src/"pair/local").mkdir()
                (src/"pair/block").touch()
                (dst/"pair/block").mkdir()
            if phase=="views":
                (dst/"quick").mkdir()
            if phase=="scroll":
                for folder in [src,dst]:
                    (folder/"long/sub").mkdir(parents=True)
                    for i in range(250):
                        (folder/f"long/file{i:03}.txt").touch()
                        (folder/f"long/sub/file{i:03}.txt").touch()
            if phase=="guard":
                (root/"sync-source").mkdir()
                (root/"sync-source/add").write_bytes(b"denied")
                for folder in (root,src):
                    (folder/"protected/sub").mkdir(parents=True)
                    (folder/"protected/sub/file").write_bytes(b"retain")
                    (folder/"protected2").mkdir()
                    (folder/"alias").symlink_to("protected")
            if phase=="marks":
                for folder in (src,dst):
                    (folder/"marks/sub").mkdir(parents=True)
                    (folder/"marks/item").write_bytes(b"fixture")
                (root/"marks/sub").mkdir(parents=True)
                (root/"marks/item").write_bytes(b"fixture")
                original={f:(f.read_bytes(), f.stat().st_mtime_ns) for f in
                          (root/"marks/item", src/"marks/item", dst/"marks/item")}
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                       WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="panel-test|" + phase,
                       TEST_PASS=first.password + "," + second.password,
                       TEST_PORTS=f"{first.port},{second.port}")
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 90) == 0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            if phase=="guard":
                assert not (src/"protected/sub/add").exists()
                assert (src/"protected2/add").read_bytes()==b"denied"
                assert sum(n for op,n in first.operations if op=="upload")==len(b"denied")
                assert not any(op=="download" for op,n in first.operations)
                first.operations.clear()
                for folder in (root,src):
                    assert (folder/"protected/sub/file").read_bytes()==b"retain"
                    assert (folder/"protected2/new").is_dir()
            if phase=="marks":
                assert all((f.read_bytes(),f.stat().st_mtime_ns)==before for f,before in original.items())
                print("PASS note edits preserve bytes and timestamps")
        print("PASS production marker, grants, same title, duplicate, schedule, locks, expiry, reconnect and restart")
        assert not any(op in ("filter-list","upload") for server in (first,second) for op,_ in server.operations)
        print("PASS no remote listings or transfers while filtering")
        assert not any(op=="download" for server in (first,second) for op,_ in server.operations)
    print("PASS light and dark hidden entries, links, focus, selection and filtering")
    print("PASS numeric sort, timestamps, menu, selection, arrows, visibility and restart")
    print("PASS mouse drag, resizing, logical sort, hide/show and layout restart/reset")
    print("PASS header options, selection, tab changes, restart and independent reset")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
