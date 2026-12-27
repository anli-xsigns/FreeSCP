"""One SFTP-only endpoint and one disposable OpenSSH container."""
import asyncio,os,sys,tempfile
from pathlib import Path
from sync_servers import scp_server,sftp_server

async def run(root,proto):
    (root/".sync-test").touch()
    (root/"right"/"target").mkdir(parents=True)
    (root/"project").mkdir()
    name="a '$; &.txt"
    (root/"project"/name).write_text("payload")
    async with (scp_server(root,sftp=True) if proto=="ssh" else sftp_server(root)) as server:
        server.before()
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
            FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_UITEST="deploy-commands-test|"+proto,
            DASH_SHOT=os.getenv("DASH_SHOT",""),WINSCP_QUERY_ANSWER="Connect Once",
            TEST_PASS=server.password,TEST_PORT=str(server.port))
        proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        try:
            out,_=await asyncio.wait_for(proc.communicate(),100)
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
        assert server.password.encode() not in out and b"FSC_PRIVATE_FIXTURE" not in out
        assert all(b"FSC_PRIVATE_FIXTURE" not in p.read_bytes() for p in root.rglob("*.log"))
        print(out.decode()[-440:],flush=True)
        assert proc.returncode==0 and b"PASS" in out
        server.after()
        assert (root/"right"/"target"/name).read_text()=="payload"
        print("PASS",proto,"actual target, literal arguments, no command output in logs")

for proto in ("sftp","ssh"):
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(),proto))
