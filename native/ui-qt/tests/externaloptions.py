"""Log editor arguments in an isolated, headless fixture."""
import asyncio
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    tree=root/"right"
    tree.mkdir()
    (root/"tmp").mkdir()
    editor=root/"test editor"
    editor.write_text("""#!/bin/sh
set -eu
[ "$#" -eq 2 ]
[ "$1" = 'two words' ]
printf '%s\\n' "$2" >> "$HOME/arguments"
cat "$2" >> "$HOME/before"
printf 'new\\n' >> "$2"
""")
    editor.chmod(0o700)
    names=["text space '& $.txt","bin space '& $.bin"]
    for name in names:
        (tree/name).write_bytes(b"abc\r\n")
    async with backend("sftp",root) as server:
        for phase in ("create","restart"):
            env=dict(TMPDIR=str(root/"tmp"),PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                     WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="external-options-test|"+phase,
                     SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),30)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
        assert [Path(p).name for p in (root/"arguments").read_text().splitlines()]==names
        assert (root/"before").read_bytes()==b"abc\nabc\r\n"
        assert sum(op=="upload" for op,path in server.operations)==2,server.operations
        print("PASS two literal paths, text and binary, two uploads")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
