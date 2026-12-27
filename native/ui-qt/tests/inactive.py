"""Drop one of two local SSH sessions. Count logins, never touch a real desktop."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
import time
import asyncssh


async def run(root, case):
    (root/".sync-test").touch()
    remote=root/"right"
    (remote/"kept").mkdir(parents=True)
    (root/"local").mkdir()
    connections=[[], []]
    early=[]
    dropped=False
    key=asyncssh.generate_private_key("ssh-ed25519")

    async def listen(which, port=0, hostkey=key):
        class Server(asyncssh.SSHServer):
            def connection_made(self, conn):
                if case=="lock" and dropped and which==0 and not (root/"released").exists():
                    early.append(True)
                connections[which].append((time.monotonic(), conn))

            def password_auth_supported(self):
                return True

            def validate_password(self, username, password):
                return password=="fixture" and not (dropped and case=="prompt" and which==0)

        return await asyncssh.listen("127.0.0.1",port,reuse_address=True,server_factory=Server,server_host_keys=[hostkey],
            sftp_factory=lambda ch: asyncssh.SFTPServer(ch,chroot=str(remote)))

    a,b=await listen(0), await listen(1)
    port=a.get_port()
    async def launch(mode):
        env=dict(PATH="/usr/bin:/bin", HOME=str(root), CFFIXED_USER_HOME=str(root), SYNC_ROOT=str(root),
                 WINSCP_INI=str(root/"test.ini"), FREESCP_KEYCHAIN="off", QT_QPA_PLATFORM="offscreen",
                 WINSCP_IDLE_MS="80", WINSCP_QUERY_ANSWER="Connect Once", WINSCP_UITEST="inactive-test|"+mode,
                 SYNC_PORT=str(port), SECOND_PORT=str(b.get_port()))
        return await asyncio.create_subprocess_exec(sys.argv[1],env=env)

    app=await launch(case)
    try:
        for _ in range(450):
            if (root/"drop").exists() or app.returncode is not None:
                break
            await asyncio.sleep(.02)
        assert (root/"drop").exists(), case
        baseline=list(map(len,connections))
        dropped=True
        start=time.monotonic()
        if case in ("key","limit","retry"):
            a.close()
        # Include any auxiliary/free-space sockets on the affected server.
        # Connection acceptance order does not identify the tab on Linux.
        for _,connection in connections[0][:baseline[0]]:
            connection.abort()
        # Python 3.12 waits for active connections as well as the listener.
        if case in ("key","limit","retry"):
            await a.wait_closed()
        await asyncio.sleep(.05)
        if case=="key":
            a=await listen(0,port,asyncssh.generate_private_key("ssh-ed25519"))
        if case=="missing":
            (remote/"kept").rmdir()
        if case=="retry":
            await asyncio.sleep(1.65)
            a=await listen(0,port)
        assert await asyncio.wait_for(app.wait(),12)==0, case
        attempts=[round(t-start,2) for t,_ in connections[0][baseline[0]:]]
        # Applying preferences refreshes the foreground free-space probe.
        assert len(connections[1])==baseline[1]+int(case=="disable"), (baseline,list(map(len,connections)))
        assert len(attempts)==int(case not in ("off","disable","close","limit")), attempts
        assert not early, "reconnect while locked"
        if attempts:
            assert attempts[0]>=(2.15 if case=="queue" else 1.9 if case=="retry" else .95), attempts
        if case=="ok":
            app=await launch("persist")
            assert await asyncio.wait_for(app.wait(),6)==0
        print("PASS",case,"connections after drop (s)",attempts,flush=True)
    finally:
        if app.returncode is None:
            app.kill()
            await app.wait()
        a.close()
        b.close()


for phase in sys.argv[2:] or "lock ok off key prompt missing retry limit disable close queue".split():
    with tempfile.TemporaryDirectory() as folder:
        asyncio.run(run(Path(folder).resolve(),phase))
