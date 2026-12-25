"""Run directory duplication against disposable fixtures only."""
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
    (tree / "data/nested/loop").symlink_to("..")
    (tree / "existing").mkdir()
    (tree / "existing/keep").write_bytes(b"keep")
    import shutil
    shutil.copytree(tree, root / "local", symlinks=True)
    async with backend("sftp" if protocol == "relay" else protocol, root) as server:
        if protocol == "scp":
            server.before()
        (root / "tmp").mkdir()
        env = dict(TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="duplicate-test|"+protocol,
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        if protocol == "scp":
            server.after()
        for base in [tree, root / "local"]:
            for folder in ["data", "copy"]:
                assert (base / folder / "nested/large").read_bytes() == b"x"*60
                assert (base / folder / "middle").read_bytes() == b"x"*30
                assert (base / folder / ".small").read_bytes() == b"x"*10
                assert (base / folder / "empty").is_dir()
            assert (base / "data/nested/loop").is_symlink()
            assert not (base / "copy/nested/loop").is_symlink()
            assert (base / "existing/keep").read_bytes()==b"keep"
            for child in ["data/nestedCopy","abort","decline","existing/middle"]:
                assert not (base / child).exists()
        if protocol == "relay":
            assert (tree / "partial").is_dir() and not any(p.is_file() for p in (tree / "partial").rglob("*"))
        assert not list((root / "tmp").glob("freescp-duplicate-*"))
        print("PASS", protocol, server.operations[:4])


for mode in sys.argv[2:] or ["relay", "sftp", "scp"]:
    from asyncssh.sftp import SFTPServerHandler
    from unittest.mock import patch
    extensions = [e for e in SFTPServerHandler._extensions if mode != "relay" or e[0] != b"copy-data"]
    with patch.object(SFTPServerHandler, "_extensions", extensions), tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(), mode))
