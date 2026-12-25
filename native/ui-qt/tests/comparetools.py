"""Non-GUI test programs log their only argument to a disposable profile."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import unicodedata
from sync_servers import backend


async def run(root):
    (root / ".sync-test").touch()
    (root/"right").mkdir()
    (root/"left").mkdir()
    name="Test 'ü $ &.txt"
    (root/"left"/name).write_text("left")
    (root/"right"/name).write_text("right")
    program=root/"Compare App"
    program.write_text("""#!/bin/sh
set -eu
test "$#" = 3
test "$1" = --test
test "$(cat "$2")" = right
test "$(cat "$3")" = left
printf '%s\\n' "$2" "$3" > "$0.log"
sleep 0.1
echo edited > "$2"
echo edited > "$3"
""")
    program.chmod(0o700)
    other=root/"other"
    (other/"right").mkdir(parents=True)
    (other/"right"/name).write_text("left")
    async with backend("sftp",root) as server, backend("sftp",other) as second:
        for phase in ["save","restart"]:
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                     WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="compare-tools-test|"+phase,
                     SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port),
                     NAME=name,SECOND_PORT=str(second.port),SECOND_PASS=second.password)
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),60)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
        paths=(root/"Compare App.log").read_text().splitlines()
        assert len(paths)==2 and paths[0]!=paths[1]
        print([(repr(Path(path).name),Path(path).exists()) for path in paths])
        assert all(unicodedata.normalize('NFC',Path(path).name)==name and not Path(path).exists() for path in paths)
        assert (root/"right"/name).read_text()=="right" and (root/"left"/name).read_text()=="left"
        assert (other/"right"/name).read_text()=="left"
        assert not any(op=="upload" for op,path in server.operations+second.operations)
        assert any(op=="download" for op,path in second.operations)
        print("PASS private copies, argument order, literal paths and cleanup")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
