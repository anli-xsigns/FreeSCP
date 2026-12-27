"""Kill the editor process with two dirty documents and reopen the encrypted drafts."""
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
    before=b"\xef\xbb\xbfbase\r\nsecond"
    for file in targets:
        file.write_bytes(before)
    async with backend("sftp",root) as server:
        server.edit_fixture=True
        env=dict(TMPDIR=str(root/"tmp"),PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                 FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                 WINSCP_QUERY_ANSWER="Connect Once",SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port),
                 DRAFT_TEST_KEY=secrets.token_hex(32),DASH_SHOT=os.getenv("DASH_SHOT",""))
        if os.getenv("DRAFT_VOLUME"):
            env["DRAFT_VOLUME"]=os.environ["DRAFT_VOLUME"]
        for phase in ("seed","restore"):
            env["WINSCP_UITEST"]="draft-test|"+phase
            process=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                if phase=="seed":
                    for i in range(200):
                        if (root/"ready").exists() or process.returncode is not None:
                            break
                        await asyncio.sleep(.1)
                    assert (root/"ready").exists()
                    process.kill()
                    assert await process.wait()<0
                    assert all(p.read_bytes()==before for p in targets)
                    assert not any(op=="upload" for op,path in server.operations)
                    assert not any(b"PRIVATE-DRAFT" in p.read_bytes() for p in root.rglob("*") if p.is_file())
                else:
                    assert await asyncio.wait_for(process.wait(),45)==0
                    assert not list(root.rglob("*.draft"))
                    assert not list(root.glob("**/recovery/*/note.txt"))
            finally:
                if process.returncode is None:
                    process.kill()
                    await process.wait()
    print("PASS process kill, originals, no automatic upload or plaintext recovery")
with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
