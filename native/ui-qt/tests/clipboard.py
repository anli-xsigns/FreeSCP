"""File clipboard integration using the private Qt offscreen clipboard."""
import asyncio
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    for folder in ["src/dir/sub", "out", "back", "other", "right"]:
        (root / folder).mkdir(parents=True)
    src = root / "src"
    for name in ["a", "dir/sub/file", "cancel", "move", "changed"]:
        (src / name).write_bytes(name.encode())
    async with backend("sftp", root) as server:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", TZ="Europe/Berlin",
                   SYNC_ROOT=str(root), WINSCP_QUERY_ANSWER="Connect Once", SYNC_PASSWORD=server.password,
                   SYNC_PORT=str(server.port), WINSCP_UITEST="clipboard-test")
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 35) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()

    for folder in [src, root / "out", root / "back", root / "right"]:
        for name in ["a", "dir/sub/file"]:
            assert (folder / name).read_bytes() == name.encode()
    assert (root / "out/move").read_bytes() == b"move" and not (src / "move").exists()
    assert (src / "changed").read_bytes() == b"changed!" and (src / "cancel").read_bytes() == b"cancel"
    assert not (root / "out/changed").exists() and not (root / "out/cancel").exists()
    assert not list((root / "other").iterdir())
    print("PASS clipboard byte checks and source retention")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
