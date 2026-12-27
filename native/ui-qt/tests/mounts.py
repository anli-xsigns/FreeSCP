"""Disposable Linux tmpfs mounts with real and delayed findmnt."""
import asyncio,os,sys,tempfile
from pathlib import Path
from sync_servers import Scp,docker

async def test(root,cid):
    (root/".sync-test").touch()
    server=Scp(root,cid)
    def run(*args,data=None):
        return docker("exec","-i",cid,*args,data=data)
    run("chpasswd",data=("test:"+server.password+"\n").encode())
    run("ssh-keygen","-A")
    run("/usr/sbin/sshd","-f","/dev/null","-o","AllowUsers=test","-o","DisableForwarding=yes")
    run("mkdir","/mnt/test data/nest/child")
    run("chmod","700","/mnt/deny")
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
             QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
             WINSCP_UITEST="server-view-test|mounts",TEST_PASS=server.password,TEST_PORTS=str(server.port),
             DASH_SHOT=os.getenv("DASH_SHOT",""))
    proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
    response=asyncio.create_task(proc.communicate())
    try:
        for _ in range(600):
            if response.done(): break
            if (root/"delay").exists():
                run("sh","-c","cat >/usr/local/bin/findmnt && chmod 755 /usr/local/bin/findmnt",
                    data=b'#!/bin/sh\ncase "$*" in *AVAIL*) exec sleep 40;; esac\nexec /usr/bin/findmnt "$@"\n')
                (root/"ready").touch()
                break
            await asyncio.sleep(.1)
        out,_=await asyncio.wait_for(response,60)
        assert server.password.encode() not in out
        print(out.decode()[-1100:])
        assert proc.returncode==0 and b"PASS" in out
    finally:
        if proc.returncode is None:
            proc.kill()
            await proc.wait()

with tempfile.TemporaryDirectory() as tmp:
    cid=docker("run","--rm","-d","-p","127.0.0.1::22","--tmpfs","/mnt/test data:size=16m","--tmpfs","/mnt/test data/nest:size=8m",
               "--tmpfs","/mnt/deny:size=4m","--tmpfs","/mnt/ro:ro,size=4m","freescp-cron-guest:242")
    try:
        asyncio.run(test(Path(tmp).resolve(),cid))
    finally:
        docker("stop","-t","1",cid)
