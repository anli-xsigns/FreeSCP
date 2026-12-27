"""Two identical windows use the same queue and separate SFTP endpoints."""
import asyncio,asyncssh,os,sys,tempfile
from pathlib import Path

async def run(root):
    calls=[]
    class Login(asyncssh.SSHServer):
        def connection_made(self,conn):
            calls.append(("login",conn))
            with (root/"logins").open("a") as marker:
                marker.write("x")
        def password_auth_supported(self):
            return True
        def validate_password(self,user,password):
            return password=="fixture"
    class Audit(asyncssh.SFTPServer):
        def open(self,path,*args):
            calls.append(("open",path))
            return super().open(path,*args)
        async def read(self,*args):
            nonlocal active,peak
            active+=1
            peak=max(peak,active)
            if active==2:
                both.set()
            try:
                if phase=="move" and (root/"gate").exists():
                    (root/"started").touch()
                    for _ in range(400):
                        if not (root/"gate").exists():
                            break
                        await asyncio.sleep(.02)
                if phase=="parallel":
                    await asyncio.wait_for(both.wait(),6)
                else:
                    await asyncio.sleep(.1)
                return super().read(*args)
            finally:
                active-=1
        async def scandir(self,path):
            calls.append(("list",path))
            async for row in super().scandir(path):
                yield row
    (root/".sync-test").touch()
    (root/"first").mkdir()
    (root/"second").mkdir()
    servers=[]
    for name in ("Alpha","Beta"):
        directory=root/name
        (directory/"loaded").mkdir(parents=True)
        (directory/"unknown").mkdir()
        for i in range(80):
            (directory/f"file{i:03}.txt").touch()
        (directory/"loaded/note.txt").write_bytes(b"contents")
        (directory/"same.txt").write_bytes(name.encode())
        servers.append(await asyncssh.listen("127.0.0.1",0,server_factory=Login,
            server_host_keys=[asyncssh.generate_private_key("ssh-ed25519")],
            sftp_factory=lambda ch,d=directory:Audit(ch,chroot=os.fsencode(d))))
    try:
        key=os.urandom(32).hex()
        for phase in ("parallel","serial","move","layout-seed","layout-restart","layout-isolated","edit-tabs"):
            active=peak=0
            both=asyncio.Event()
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
                     TEST_PORTS=",".join(str(s.get_port()) for s in servers),DRAFT_TEST_KEY=key,
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_QUERY_ANSWER="Connect Once",
                     WINSCP_UITEST=("handoff-test" if phase=="move" else "windows-test")+"|"+phase,DASH_SHOT=os.getenv("DASH_SHOT",""))
            if phase.startswith("layout"):
                env["WINSCP_SETTINGS_ORG"]="isolated" if phase=="layout-isolated" else "layout"
                env["WINSCP_UITEST"]="layout-test|"+phase
            if phase=="edit-tabs":
                env["WINSCP_UITEST"]="edit-tabs"
                for folder in ("first","second"):
                    (root/folder/"same.txt").write_bytes((folder+"\r\n").encode())
            count=len(calls)
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),30)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            if phase=="edit-tabs":
                assert (root/"Alpha/same.txt").read_bytes()==b"changed"
                assert (root/"Beta/same.txt").read_bytes()==b"Beta"
                assert (root/"first/same.txt").read_bytes()==b"first\r\n"
                assert (root/"second/same.txt").read_bytes()==b"edited\r\n"
                print("PASS local CRLF, isolated server writes and tab targets")
                continue
            if phase.startswith("layout"):
                continue
            if phase=="move":
                assert (root/"first/same.txt").read_bytes()==b"Alpha"
                print("PASS moved transfer exact contents")
                continue
            assert peak==(2 if phase=="parallel" else 1),peak
            for dest,name in (("first",b"Alpha"),("second",b"Beta")):
                f=root/dest/"same.txt"
                assert f.read_bytes()==name
                f.unlink()
            assert len([p for op,p in calls[count:] if op=="open"])==2
            print("PASS exact bytes per server, two opens, peak reads",peak)
    finally:
        for server in servers:
            server.close()

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
