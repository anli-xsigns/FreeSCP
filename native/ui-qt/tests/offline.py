"""No server contacts on preparation. Bound restart against separate SFTP roots."""
import asyncio,asyncssh,os,sys,tempfile
from pathlib import Path

async def run(root):
    calls=[]
    class Login(asyncssh.SSHServer):
        def connection_made(self,conn):
            calls.append(conn)
        def password_auth_supported(self):
            return True
        def validate_password(self,user,password):
            return password=="fixture"
    (root/".sync-test").touch()
    (root/"out").mkdir()
    servers=[]
    for name in ("Alpha","Beta"):
        directory=root/name
        directory.mkdir()
        (directory/"download").write_bytes(name.encode())
        servers.append(await asyncssh.listen("127.0.0.1",0,server_factory=Login,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda ch,d=directory:asyncssh.SFTPServer(ch,chroot=os.fsencode(d))))
    for name in ("input","manual","changed","never"):
        (root/name).write_bytes(name.encode())
    try:
        for phase in ("create","restore"):
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
                     TEST_PORTS=",".join(str(s.get_port()) for s in servers),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_QUERY_ANSWER="Connect Once",
                     WINSCP_UITEST="offline-test|"+phase,DASH_SHOT=os.getenv("DASH_SHOT",""))
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),30)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            if phase=="create":
                assert not calls
                target=root/"changed"
                old=target.stat()
                target.write_bytes(b"CHANGED")
                os.utime(target,ns=(old.st_atime_ns,old.st_mtime_ns))
        assert sorted(p.name for p in (root/"Alpha").iterdir())==["download","input","manual"]
        assert [p.name for p in (root/"Beta").iterdir()]==["download"]
        assert (root/"out/download").read_bytes()==b"Beta"
        for name in ("input","manual"):
            assert (root/"Alpha"/name).read_bytes()==name.encode()
        print("PASS no connection before restart, two SFTP servers, equal-size same-time edit and exact bytes")
    finally:
        for server in servers:
            server.close()
        for conn in calls:
            conn.abort()

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
