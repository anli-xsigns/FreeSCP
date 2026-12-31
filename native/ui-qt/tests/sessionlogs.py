"""Small rollover limits with isolated HOME and disposable SFTP password."""
import asyncio
from pathlib import Path
import sys
import tempfile
from sync_servers import backend


async def run(root):
    (root/".sync-test").touch()
    (root/"right").mkdir()
    (root/"blocked").write_bytes(b"keep")
    for i in range(2):
        (root/f"upload{i}").write_bytes(bytes([65+i])*262144)
    folder=root/"output/FreeSCP-Sessions"
    async with backend("sftp",root) as server:
        for phase in ("create","restart"):
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                     FREESCP_LOG_DIR=str(root/"startup"),WINSCP_SESSIONLOG="1",
                     WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="session-logs-test|"+phase,
                     SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),30)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            if phase=="restart":
                for i in range(2):
                    assert (root/"right"/f"upload{i}").read_bytes()==(root/f"upload{i}").read_bytes()
            files=list(folder.glob("session.log*"))
            assert len(files)==(3 if phase=="create" else 1)
            for path in root.rglob("session.log*"):
                payload=path.read_bytes()
                assert path.stat().st_mode&0o077==0 and len(payload)<=1024
                assert not any(marker in payload for marker in
                    (b"SECRET",b"username",b"password",b"PRIVATE KEY",b"abcd",server.password.encode()))
            if phase=="create":
                assert any(b"connection progress" in f.read_bytes() for f in files)
                (folder/"unrelated.log").write_bytes(b"other")
            assert not list(root.rglob("freescp*.log"))
        assert (folder/"unrelated.log").read_bytes()==b"other"
        assert (root/"blocked").read_bytes()==b"keep"
        print("PASS off, standard, diagnostic, rotation, secret markers, restart and failed destination")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
