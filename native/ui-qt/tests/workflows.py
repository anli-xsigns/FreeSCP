"""Manual workflows with two isolated project directories."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    a, b = root / "server-a", root / "server-b"
    src, dst = a / "right", b / "right"
    (src / "tree").mkdir(parents=True)
    dst.mkdir(parents=True)
    for folder in (src, dst):
        (folder / "base").write_bytes(b"same")
        (folder / "conflict").write_bytes(folder.parent.name.encode())
    (src / "tree/child").write_bytes(b"nested")
    (dst / "reverse").write_bytes(b"reverse")
    async with backend("sftp", a) as first, backend("sftp", b) as second:
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="server-sync-test",
                   TEST_PASS=first.password + "," + second.password,
                   TEST_PORTS=f"{first.port},{second.port}")
        probe=root/"check"
        probe.write_text('#!/bin/sh\n[ "$1" = "$PWD" ] && [ -f input ] || exit 3\nprintf "ok\\n" >> checked\n')
        probe.chmod(0o700)
        for project in ("A","B"):
            (root/project).mkdir()
            (src/project).mkdir()
            (root/project/"input").write_text(project)
        for phase in ("create","restart"):
            env["WINSCP_UITEST"]="workflow-test|"+phase
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),30)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            for project in ("A","B"):
                assert (src/project/"input").read_text()==project
                assert (root/project/"checked").read_text()=="ok\n"
                assert not (src/project/"checked").exists()
        print("PASS workflow writes, command binding and no replay")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
