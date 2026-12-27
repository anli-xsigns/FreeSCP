"""Three same-name profiles and private SFTP destinations, across restarts."""
import asyncio,os,sys,tempfile,subprocess
from pathlib import Path
from contextlib import AsyncExitStack
from sync_servers import backend

async def exercise(root):
    (root/".sync-test").touch()
    for name in ("plain","repo"):
        (root/name).mkdir()
        (root/name/"keep").write_text("safe")
    subprocess.run(["git","init","-q",str(root/"repo")],check=True,env={"HOME":str(root),"PATH":"/usr/bin:/bin","GIT_CONFIG_NOSYSTEM":"1"})
    async with AsyncExitStack() as stack:
        servers=[]
        for i in range(3):
            folder=root/str(i)
            (folder/"right"/("target"+str(i))).mkdir(parents=True)
            servers.append(await stack.enter_async_context(backend("sftp",folder)))
        for phase in ("seed","reload","final"):
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),SYNC_ROOT=str(root),
                FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",WINSCP_UITEST="deployment-test|"+phase,
                DASH_SHOT=os.getenv("DASH_SHOT",""),WINSCP_QUERY_ANSWER="Connect Once",
                TEST_PASS=",".join(s.password for s in servers),TEST_PORTS=",".join(str(s.port) for s in servers))
            proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
            try:
                out,_=await asyncio.wait_for(proc.communicate(),70)
            finally:
                if proc.returncode is None:
                    proc.kill()
                    await proc.wait()
            assert all(s.password.encode() not in out for s in servers)
            print(out.decode()[-480:])
            assert proc.returncode==0 and b"PASS" in out
            for name in ("repo","plain"):
                assert (root/name/"keep").read_text()=="safe"
        for file in root.rglob("*.ini"):
            assert all(s.password.encode() not in file.read_bytes() for s in servers)
        print("PASS independent profiles, missing references, production lock, edits and removal")

with tempfile.TemporaryDirectory() as temp:
    asyncio.run(exercise(Path(temp).resolve()))
