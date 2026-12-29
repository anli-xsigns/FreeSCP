"""Restart the offscreen client against one disposable SFTP endpoint."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile

from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    tree = root / "right"
    for sub in ("scope/sub", "scope/slow", "outside", "home", "var/deep", "denied"):
        (tree / sub).mkdir(parents=True)
    (tree / "var/deep/data").write_bytes(b"123456789")
    (tree / "home/keep").touch()
    data = tree / "scope/sub/data"
    data.write_bytes(b"old")
    async with backend("sftp", root) as server:
        server.storage_fixture = True
        for phase in ("seed", "early", "exact", "off", "other", "cancel", "close",
                      "error", "success", "recent", "fixed", "fixed-missing", "fixed-denied",
                      "fixed-again", "disabled", "global"):
            server.operations.clear()
            if phase == "early":
                data.write_bytes(b"updated data")
            if phase == "error":
                (tree / "scope/denied").mkdir()
            env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                       FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                       WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="storage-test|refresh-" + phase,
                       SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
            print("testing", phase, flush=True)
            app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
            try:
                assert await asyncio.wait_for(app.wait(), 35) == 0, phase
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            if phase == "error":
                (tree / "scope/denied").rmdir()
            visits = [p for op, p in server.operations if op == "list"]
            print(phase, visits, flush=True)
            if phase not in ("cancel", "close"):
                assert visits.count(b"/scope/slow") == int(phase in ("seed", "error", "success", "recent", "other")), phase
            assert visits.count(b"/var/deep") == int(phase in ("fixed", "disabled")), (phase, visits)
            if phase.startswith("fixed"):
                assert visits.count(b"/home") == 2, visits
            if phase == "seed" and len(sys.argv) > 2:
                Path(sys.argv[2]).write_bytes((root / "advanced.png").read_bytes())
        print("PASS SFTP request counts, parallel open, boundaries, restart, preservation")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
