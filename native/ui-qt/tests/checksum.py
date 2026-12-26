"""Run checksums against disposable fixtures only."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend, docker


async def run(root, protocol):
    (root / ".sync-test").touch()
    tree = root / "right"
    import hashlib
    import shutil
    tree.mkdir()
    binary=bytes(range(256))*8192
    for name,data in {"empty":b"", "abc":b"abc","large":binary,"changed":b"abc","blocked":b"no"}.items():
        (tree/name).write_bytes(data)
    (tree/"copy").write_bytes(b"abc")
    (tree/"different").write_bytes(b"abd")
    shutil.copytree(tree,root/"local")
    os.link(root/"local/abc",root/"local/hardlink")
    (root/"local/changed").write_bytes(b"abb")
    shutil.copystat(tree/"changed",root/"local/changed")
    async with backend(protocol, root) as server:
        server.deny_fixture=True
        (root/".deny").touch()
        if protocol == "scp":
            server.before()
        (root / "tmp").mkdir()
        env = dict(EXPECTED=hashlib.sha256(binary).hexdigest(),TMPDIR=str(root / "tmp"), PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="checksum-test|"+protocol,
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
        assert (tree/"large").read_bytes()==binary
        assert not any(op=="upload" for op,path in server.operations)
        assert not list((root/"tmp").glob("freescp-read-*"))
        print("PASS",protocol,"payload bytes",sum(n for op,n in server.operations if op=="download"))


for mode in ["sftp","scp"]:
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(),mode))
