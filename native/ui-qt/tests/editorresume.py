"""Resume open internal editor windows across two isolated processes."""
import asyncio
import os
from pathlib import Path
import secrets
import sys
import tempfile
from sync_servers import backend

async def run(root):
    (root/".sync-test").touch()
    for folder in ("right","local","tmp"):
        (root/folder).mkdir()
    targets=[root/folder/"note.txt" for folder in ("local","right")]
    for name in ("note.txt","save.txt","discard.txt","gone.txt"):
        (root/"local"/name).write_text("local\n"*400)
    targets[1].write_text("remote")
    async with backend("sftp",root) as server:
        server.edit_fixture=True
        env=dict(TMPDIR=str(root/"tmp"),PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                 WINSCP_QUERY_ANSWER="Connect Once",SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port),
                 DRAFT_TEST_KEY=secrets.token_hex(32),DASH_SHOT=os.getenv("DASH_SHOT",""))
        for phase in ("seed","restore"):
            env["WINSCP_UITEST"]="editor-resume-test|"+phase
            process=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(process.wait(),40)==0
            finally:
                if process.returncode is None:
                    process.kill()
                    await process.wait()
            if phase=="seed":
                (root/"local/gone.txt").unlink()
                targets[1].write_text("remote change")
        assert (root/"local/save.txt").read_text()=="saved"
        assert (root/"local/discard.txt").read_text().startswith("local")
        assert all(op!="upload" for op,path in server.operations)
    print("PASS editor restart without upload")
with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
