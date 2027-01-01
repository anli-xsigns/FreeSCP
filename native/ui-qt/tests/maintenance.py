"""Two app lifetimes, a simulated clock and disposable SSH server."""
import asyncio,sys,tarfile,tempfile
from pathlib import Path
from sync_servers import scp_server,docker

async def run(root):
    (root/".sync-test").touch()
    right=root/"right"
    (right/"folder").mkdir(parents=True)
    (right/"folder"/"data").write_bytes(b"content")
    async with scp_server(root,sftp=True) as server:
        server.before()
        docker("exec",server.container,"apk","add","--no-cache","python3")
        for phase in ("seed","run"):
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
                QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
                WINSCP_UITEST="maintenance-test|"+phase,SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
            try:
                out,_=await asyncio.wait_for(app.communicate(),60)
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            assert server.password.encode() not in out
            print(out.decode()[-700:])
            assert app.returncode==0 and b"PASS maintenance" in out
            server.after()
            archives=list(right.glob("*.tar.gz"))
            assert len(archives)==int(phase=="run")
        with tarfile.open(archives[0]) as t:
            assert t.extractfile("folder/data").read()==b"content"
        assert (right/"folder"/"data").read_bytes()==b"content"

with tempfile.TemporaryDirectory() as tmp:
    asyncio.run(run(Path(tmp).resolve()))
