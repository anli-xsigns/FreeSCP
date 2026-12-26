"""Offscreen profile bookmarks between disposable SFTP roots."""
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
        (folder / "Projects/A/Images").mkdir(parents=True)
        (folder / "Projects/B").mkdir()
        (folder / "Projects/.hidden").mkdir()
        (folder / "Projects/file").touch()
        for directory in ["global","common","first","second"]:
            (folder / directory).mkdir()
        (folder / "slow/Grün & gelb/Leaf").mkdir(parents=True)
        (folder / "slow/Grün 2").mkdir()
        (folder / "denied").mkdir()
        (folder / ".link").symlink_to("plain")
    async with backend("sftp", a) as first, backend("sftp", b) as second:
        first.storage_fixture=True
        for phase in ("initial", "restart"):
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                       WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="bookmark-test|" + phase,
                       TEST_PASS=first.password + "," + second.password,
                       TEST_PORTS=f"{first.port},{second.port}")
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 90) == 0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
    assert not any(op[0] in ("upload","download") for server in (first,second) for op in server.operations)
    assert not (src / "missing").exists()
    print("PASS directory pairs, duplicate names, profile restart, sync browsing, unchanged on failure")
    print("PASS bookmark bar, restart, profiles, overflow, duplicate labels and unavailable target")
    print("PASS lazy sibling menus, stale session, hidden folders, empty and missing paths")
    print("PASS profile isolation, global compatibility, menu, open dialog, move, rename, restart and replacement")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
