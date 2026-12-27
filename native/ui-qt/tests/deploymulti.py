"""Three independent loopback SFTP servers and a write barrier."""
import asyncio,os,sys,tempfile
from pathlib import Path
from contextlib import AsyncExitStack
from sync_servers import backend

async def run(root,http=""):
    (root/".sync-test").touch()
    (root/"project").mkdir()
    (root/"project"/"index").write_text("new")
    async with AsyncExitStack() as stack:
        servers=[]
        waiting=set()
        both=asyncio.Event()

        async def barrier(index):
            waiting.add(index)
            if len(waiting)==2:
                both.set()
            await asyncio.wait_for(both.wait(),15)

        for i in range(3):
            d=root/str(i)
            folder=d/"right"/"target"
            folder.mkdir(parents=True)
            if i!=1:
                (folder/"index").write_text("old"+str(i))
            (folder/"keep").write_text(str(i))
            if i==1:
                (d/".write-fail").touch()
            server=await stack.enter_async_context(backend("sftp",d))
            servers.append(server)
            server.edit_fixture=True
            if i and not http:
                server.concurrent_write=lambda i=i:barrier(i)
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
            FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_UITEST="deploy-multi-test|run",
            DASH_SHOT=os.getenv("DASH_SHOT",""),WINSCP_QUERY_ANSWER="Connect Once",
            TEST_PASS=",".join(s.password for s in servers),TEST_PORTS=",".join(str(s.port) for s in servers))
        if http:
            env["CHECK_HTTP"]=http
        proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        try:
            out,_=await asyncio.wait_for(proc.communicate(),90)
        finally:
            if proc.returncode is None:
                proc.kill()
                await proc.wait()
        assert all(s.password.encode() not in out for s in servers)
        print(out.decode()[-630:],flush=True)
        assert proc.returncode==0 and b"PASS" in out and (http or both.is_set())
        for i in range(3):
            folder=root/str(i)/"right"/"target"
            assert {f.name:f.read_text() for f in folder.iterdir()}=={"index":"new","keep":str(i)}
        print("PASS three verified inventories")

if __name__=="__main__":
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve()))
