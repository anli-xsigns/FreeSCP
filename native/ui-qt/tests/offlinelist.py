"""Audit two SFTP servers during foreground navigation and disconnected browsing."""
import asyncio,asyncssh,os,sys,tempfile
from pathlib import Path

async def run(root):
    calls=[]
    class Login(asyncssh.SSHServer):
        def connection_made(self,conn):
            calls.append(("login",conn))
        def password_auth_supported(self):
            return True
        def validate_password(self,user,password):
            return password=="fixture"
    class Audit(asyncssh.SFTPServer):
        def open(self,path,*args):
            calls.append(("open",path))
            return super().open(path,*args)
        async def scandir(self,path):
            calls.append(("list",path))
            async for row in super().scandir(path):
                yield row
    (root/".sync-test").touch()
    (root/"out").mkdir()
    servers=[]
    for name in ("Alpha","Beta"):
        directory=root/name
        (directory/"loaded").mkdir(parents=True)
        (directory/"unknown").mkdir()
        (directory/"loaded/note.txt").write_bytes(b"contents")
        (directory/(name+".txt")).write_bytes(name.encode())
        servers.append(await asyncssh.listen("127.0.0.1",0,server_factory=Login,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda ch,d=directory:Audit(ch,chroot=os.fsencode(d))))
    try:
        key=os.urandom(32).hex()
        for phase in ("seed","browse","changed"):
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
                     TEST_PORTS=",".join(str(s.get_port()) for s in servers),DRAFT_TEST_KEY=key,
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_QUERY_ANSWER="Connect Once",
                     WINSCP_UITEST="listing-cache-test|"+phase,DASH_SHOT=os.getenv("DASH_SHOT",""))
            count=len(calls)
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),30)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            if phase=="seed":
                files=list(root.rglob("*.list"))
                assert len(files)==4 and all(b"note.txt" not in p.read_bytes() for p in files)
                large=files[0].with_name("oversize.list")
                with large.open("wb") as data:
                    data.truncate(8*1024*1024+1)
                (root/"Alpha/added").touch()
            if phase=="browse":
                assert count==len(calls)
                assert not large.exists()
        paths=[path for op,path in calls if op=="list"]
        assert paths and not any(b"unknown" in path for path in paths)
        assert all(op!="open" for op,path in calls)
        print("PASS encrypted storage, no content, no recursion, zero offline server calls")
    finally:
        for server in servers:
            server.close()

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
