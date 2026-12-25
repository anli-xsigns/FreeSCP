"""Non-GUI test programs log their only argument to a disposable profile."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    (root/"right").mkdir()
    (root/"left").mkdir()
    (root/"left/local space.TXT").write_text("local")
    (root/"left/Grüße test.txt").write_text("unicode")
    (root/"left/folder").mkdir()
    (root/"left/default.file").write_text("default")
    (root/"right/server space.txT").write_text("remote")
    for name in ("Open App", "Alternative App"):
        program=root/name
        program.write_text('#!/bin/sh\n[ "$#" = 1 ] || exit 1\nprintf "%s\\n" "$1" >> "$0.log"\n')
        program.chmod(0o700)
    other=root/"other"
    (other/"right").mkdir(parents=True)
    (other/"right/server space.txT").write_text("other")
    async with backend("sftp",root) as server, backend("sftp",other) as second:
        for phase in ["save","restart"]:
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                     WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="openrules-test|"+phase,
                     SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port),
                     SECOND_PASS=second.password,SECOND_PORT=str(second.port))
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),60)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
        assert (root/"right/server space.txT").read_text()=="edited"
        assert (other/"right/server space.txT").read_text()=="second edited"
        assert (root/"left/local space.TXT").read_text()=="local"
    print("PASS one-shot internal, external, associated, F4, Unicode, stale menu, distinct watched sessions")
    print("PASS offscreen preferences, duplicate, restart, literal paths, local and remote open, watcher and fallback")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
