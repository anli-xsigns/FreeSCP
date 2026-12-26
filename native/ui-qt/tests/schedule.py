import asyncio
import os
from pathlib import Path
import sys
import tempfile
import asyncssh


async def run(root):
    (root/".sync-test").touch()
    for path in ("local","second","right/safe","right/blocked/deny"):
        (root/path).mkdir(parents=True)
    writes=[]
    denied=[]

    class Server(asyncssh.SSHServer):
        def begin_auth(self,user):
            return False

    class Data(asyncssh.SFTPServer):
        async def scandir(self,path):
            if path.rstrip(b"/")==b"/blocked/deny":
                denied.append(path)
                raise asyncssh.SFTPPermissionDenied("no listing")
            async for item in super().scandir(path):
                yield item

        def open(self,path,pflags,attrs):
            if pflags & asyncssh.FXF_WRITE:
                writes.append(path)
            return super().open(path,pflags,attrs)

    async with await asyncssh.listen("127.0.0.1",0,server_factory=Server,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda ch: Data(ch,chroot=str(root/"right"))) as listener:
        for phase in ("create","restart","paused"):
            env=dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root),
                     FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen", SYNC_ROOT=str(root),
                     WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="schedule-test|"+phase,
                     SYNC_PORT=str(listener.get_port()))
            proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(proc.wait(),15)==0
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()
    print("WRITE",writes,"DENIED",denied)
    assert denied and len(writes)==3 and all(p.startswith(b"/safe/") for p in writes)
    print("PASS schedule")


with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
