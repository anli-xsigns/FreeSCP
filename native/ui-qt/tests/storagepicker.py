"""Two isolated SFTP endpoints. Audit requests and temporary connection lifetime."""
import asyncio
import os
from pathlib import Path
import socket
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    a, b = root / "a", root / "b"
    (a / "right/Start/wrong").mkdir(parents=True)
    start = b / "right/Start"
    (start / "denied").mkdir(parents=True)
    (start / "file").touch()
    deep = start / "Grüne Filme/deep"
    deep.mkdir(parents=True)
    (deep / "file").write_bytes(b"1234567")
    async with backend("sftp", a) as first, backend("sftp", b) as second:
        first.storage_fixture = second.storage_fixture = True
        with socket.socket() as unavailable:
            unavailable.bind(("127.0.0.1", 0))
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                       WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="storage-test|picker",
                       SYNC_PASSWORD=first.password, SYNC_PORT=str(first.port),
                       OTHER_PASSWORD=second.password, OTHER_PORT=str(second.port),
                       CLOSED_PORT=str(unavailable.getsockname()[1]))
            for reopen in (False, True):
                if reopen:
                    env["REOPEN"] = "yes"
                second.operations.clear()
                app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
                try:
                    assert await asyncio.wait_for(app.wait(), 60) == 0
                finally:
                    if app.returncode is None:
                        app.kill()
                        await app.wait()
                await asyncio.sleep(.1)
                assert first.live_connections == second.live_connections == 0
                assert all(op == "list" and path in (b"/", b"/Start") for op, path in first.operations)
                assert all(op == "list" for op, path in second.operations)
                visits = [path for _, path in second.operations]
                print("target", visits, flush=True)
                assert visits.count("/Start/Grüne Filme/deep".encode()) == int(reopen)
                if not reopen:
                    assert second.opened_connections == 4, second.opened_connections
                    assert b"/Start/denied" in visits
                    if len(sys.argv)>2:
                        Path(sys.argv[2]).write_bytes((root / "picker.png").read_bytes())
        print("PASS read-only picker, no scan, closed sessions, profile reopen")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
