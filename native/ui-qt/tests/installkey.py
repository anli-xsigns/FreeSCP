"""Exercise public-key installation against a disposable loopback-only sshd."""
import asyncio
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from sync_servers import docker, scp_server


async def run(root):
    (root/".sync-test").touch()
    for name in ("old","new"):
        subprocess.run(["ssh-keygen","-q","-N","","-t","ed25519","-f",root/name],check=True)
    public=(root/"new.pub").read_bytes()
    pair=b" ".join(public.split()[:2])
    old=b'restrict '+b" ".join((root/"old.pub").read_bytes().split()[:2])+b' old key'
    (root/"bad").write_bytes(b"ssh-ed25519 AAAA")
    (root/"multiple").write_bytes(public+public)
    fingerprint=subprocess.check_output(["ssh-keygen","-lf",root/"new.pub"]).decode().split()[1]
    async with scp_server(root) as server:
        def remote(*cmd):
            return docker("exec",server.container,*cmd)
        remote("apk","add","--no-cache","python3")
        folder="/home/test/.ssh"
        auth=folder+"/authorized_keys"

        def login(name):
            subprocess.run(["ssh","-F","/dev/null","-o","BatchMode=yes","-o","IdentitiesOnly=yes",
                            "-o","IdentityAgent=none","-o","UserKnownHostsFile=/dev/null",
                            "-o","StrictHostKeyChecking=no","-p",str(server.port),
                            "-i",root/name,"test@127.0.0.1","true"],check=True,timeout=15)

        async def check(mode):
            env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),
                     FREESCP_KEYCHAIN="off",QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),
                     WINSCP_QUERY_ANSWER="Connect Once",WINSCP_UITEST="install-key|"+mode,
                     SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port),EXPECTED_FP=fingerprint)
            app=await asyncio.create_subprocess_exec(sys.argv[1],env=env)
            try:
                assert await asyncio.wait_for(app.wait(),40)==0
            finally:
                if app.returncode is None:
                    app.kill()
                    await app.wait()
            print("PASS",mode,flush=True)

        for mode in ("cancel","switch"):
            await check(mode)
            remote("test","!","-e",folder)
        await check("install")
        modes=[remote("stat","-c","%a",p) for p in (folder,auth)]
        assert modes==["700","600"],modes
        login("new")
        def write(data):
            docker("exec","-i",server.container,"sh","-c","cat > "+auth,data=data)
        write(old+b"\n")
        login("old")
        await check("race")
        assert remote("cat",auth)==old.decode()+"\n# changed"
        remote("chmod","400",auth)
        await check("readonly")
        assert remote("cat",auth)==old.decode()+"\n# changed"
        remote("chmod","600",auth)
        write(old)
        await check("install")
        assert remote("cat",auth)==(old+b"\n"+pair).decode()
        login("old")
        login("new")
        data=old+b'\ncommand="true",restrict '+pair+b" different comment"
        write(data)
        await check("duplicate")
        assert remote("cat",auth)==data.decode()
        remote("mv",auth,auth+".saved")
        remote("ln","-s",auth+".saved",auth)
        await check("unsafe")
        remote("mv",folder,folder+".saved")
        remote("ln","-s",folder+".saved",folder)
        await check("unsafe")
        assert remote("cat",folder+".saved/authorized_keys.saved")==data.decode()
        print("PASS key logins, original options and permissions")


with tempfile.TemporaryDirectory() as temp:
    asyncio.run(run(Path(temp).resolve()))
