"""Run commands against disposable fixtures only."""
import asyncio
import unicodedata
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend, docker


async def run(root, protocol):
    (root / ".sync-test").touch()
    tree = root / "right"
    for folder in (tree,root/"local"):
        folder.mkdir()
        probe=folder/"probe"
        probe.write_text("""#!/bin/sh
printf '%s\\n' "$PWD" "$@" >> calls
case "$1" in
  fail) echo probe-error >&2; exit 7 ;;
  wait) exec sleep 1 ;;
esac
echo probe-out
""")
        probe.chmod(0o700)
    async with backend(protocol,root) as server:
        if protocol=="scp":
            server.before()
        env = dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                   FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                   WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="commands-test|"+protocol,
                   SYNC_PASSWORD=server.password, SYNC_PORT=str(server.port))
        app = await asyncio.create_subprocess_exec(sys.argv[1], env=env)
        try:
            assert await asyncio.wait_for(app.wait(), 90) == 0
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        if protocol=="scp":
            server.after()
        folder=tree if protocol=="scp" else root/"local"
        cwd="/home/test" if protocol=="scp" else str(folder)
        names=["ä space ' \" $() & ;","second"]
        paths=[cwd+"/"+name for name in names]
        expected=[]
        for name,path in zip(names,paths):
            expected.extend([cwd,name,path,*paths])
        expected.extend([cwd,"fail",paths[0],cwd,"wait",names[0]])
        actual=(folder/"calls").read_text()
        if protocol!="scp" and sys.platform=="darwin":
            actual=unicodedata.normalize("NFC",actual)
        assert actual.splitlines()==expected, actual
        print("PASS",protocol,"argv, cwd, refusal, exit 7, cancellation and session guard")


for mode in sys.argv[2:] or ["sftp", "scp"]:
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(), mode))
