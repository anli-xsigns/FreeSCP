"""Offscreen space status between disposable SFTP roots."""
import asyncio
import asyncssh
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
        (folder / "empty").mkdir()
        (folder / ".link").symlink_to("plain")
    async with backend("sftp", a) as first, backend("sftp", b) as second:
        for name in ["zero","slow","late","absent","denied","changing","exact"]:
            (src / name).mkdir()
        calls = []
        async def space(path):
            name = os.fsdecode(path).strip("/")
            calls.append(name)
            print("probe", name, flush=True)
            if name == "denied":
                raise asyncssh.SFTPPermissionDenied("test")
            if name == "absent":
                raise asyncssh.SFTPOpUnsupported("test")
            if name in ("slow", "late"):
                await asyncio.sleep(6 if name == "slow" else 2)
            if name in ("changing","exact"):
                available=0 if name=="changing" and (root/"low").exists() else 1
                return os.statvfs_result((1024,1024,512,99,available,0,0,0,0,255))
            available = 0 if name == "zero" else 45 if name else 16
            return os.statvfs_result((1024, 1024, 512, 99, available, 0, 0, 0, 0, 255))
        first.space = space
        (root/"second").write_bytes(b"x")
        (root/"payload").write_bytes(b"q"*1024)
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="space-test",
                   TEST_PASS=first.password + "," + second.password,
                   TEST_PORTS=f"{first.port},{second.port}")
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        assert not (src/"changing/payload").exists()
        assert not (src/"exact/second").exists()
        assert (src/"exact/payload").read_bytes()==b"q"*1024
        assert calls.count("") == 2, calls
        assert all(x in calls for x in ["zero","slow","late","absent","denied"]), calls
    print("PASS mixed counts and partial sizes, empty folder, repeated updates, filter and tooltip")
    print("PASS local and SFTP space, quota, zero, unsupported, denial, late result, timeout, refresh and selection")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
