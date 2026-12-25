"""Two persistent profiles on one SFTP server with separate frozen defaults."""
import asyncio
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    remote, out = root / "right", root / "out"
    remote.mkdir()
    out.mkdir()
    for name in ("Moved", "Second"):
        (root / ("up" + name)).write_bytes(name.encode() * 8192)
        (remote / ("down" + name)).write_bytes(name.encode() * 4096)
    async with backend("sftp", root) as server:
        for phase in ("create", "apply"):
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", TZ="Europe/Berlin",
                       SYNC_ROOT=str(root), WINSCP_QUERY_ANSWER="Connect Once", SYNC_PASSWORD=server.password,
                       SYNC_PORT=str(server.port), WINSCP_UITEST="profile-test|" + phase)
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 35) == 0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()

    for name in ("Moved", "Second"):
        for source, target, key in [(root, remote, "up"), (remote, out, "down")]:
            assert (source / (key + name)).read_bytes() == (target / (key + name)).read_bytes()
    print("PASS four byte comparisons")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
