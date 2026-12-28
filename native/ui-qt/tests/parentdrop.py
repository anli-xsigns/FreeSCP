"""Drag files and directories to the parent on isolated local and SFTP trees."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile

from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    for base in (root / "local", root / "right"):
        child = base / "child"
        for name in ("folder", "moved", "bundle", "sent"):
            (child / name).mkdir(parents=True)
            (child / name / "nested").write_bytes(name.encode())
        for name in ("copy", "move", "cancel", "conflict", "cross", "single", "mixed", "file", "excluded"):
            (child / name).write_bytes(name.encode())
        (child / "Gone").mkdir()
        (child / "Inbox").mkdir()
        (child / "Inbox/conflict").write_bytes(b"keep")
        (base / "conflict").write_bytes(b"keep")
    (root / "local/child/alias").write_bytes(b"same")
    os.link(root / "local/child/alias", root / "local/alias")
    async with backend("sftp", root) as server:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="parent-drop",
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        proc = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(proc.wait(), 95) == 0
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
    for base in (root / "local", root / "right"):
        child = base / "child"
        for name in ("copy", "folder/nested", "move", "moved/nested"):
            assert (base / name).read_bytes() == name.split("/")[0].encode(), name
            assert (child / name).exists() == (not name.startswith("move"))
        inbox = child / "Inbox"
        for name in ("single", "mixed", "bundle/nested", "sent/nested", "file"):
            assert (inbox / name).read_bytes() == name.split("/")[0].encode(), name
            assert (child / name).exists() == (name not in ("sent/nested", "file"))
        assert not (child / "sent").exists() and not (inbox / "cancel").exists()
        assert (inbox / "conflict").read_bytes() == b"keep"
        assert not (child / "moved").exists()
        assert (child / "cancel").exists() and not (base / "cancel").exists()
        assert (base / "conflict").read_bytes() == b"keep"
        assert (child / "conflict").read_bytes() == b"conflict"
    assert (root / "local/child/alias").samefile(root / "local/alias")
    assert (root / "right/cross").read_bytes() == b"cross"
    print("PASS local and remote parent trees, conflict, cancellation, mixed selection and upload")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
