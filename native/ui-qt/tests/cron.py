"""Debian crontab CLI, no active cron daemon or host files."""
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
    original=b"# keep this\nMAILTO=\"\"\n0 0 * * MON /bin/true\n@daily /bin/true\n"
    env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
             QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
             WINSCP_UITEST="server-view-test|cron",TEST_PASS=server.password,TEST_PORTS=str(server.port),
             DASH_SHOT=os.getenv("DASH_SHOT",""))
    proc=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
    response=asyncio.create_task(proc.communicate())
    try:
        for step in ("seed","race","deny","missing"):
            for _ in range(800):
                if response.done() or (root/step).exists(): break
                await asyncio.sleep(.1)
            if response.done(): break
            if step=="seed":
                run("crontab","-u","test","-",data=original)
            elif step=="race":
                assert run("crontab","-u","test","-l")==original.decode().strip()
                run("crontab","-u","test","-",data=original+b"# another editor\n")
            elif step=="deny":
                run("sh","-c","echo test > /etc/cron.deny")
            else:
                run("mv","/usr/bin/crontab","/tmp/crontab")
            (root/(step+".done")).touch()
        out,_=await asyncio.wait_for(response,60)
        assert server.password.encode() not in out
        print(out.decode()[-1400:])
        assert proc.returncode==0 and b"PASS" in out
        assert run("cat","/var/spool/cron/crontabs/test").endswith(original.decode()+"# another editor")
        run("test","!","-e","/tmp/forbidden")
    finally:
        if proc.returncode is None:
            proc.kill()
            await proc.wait()

with tempfile.TemporaryDirectory() as tmp:
    cid=docker("run","--rm","-d","-p","127.0.0.1::22","freescp-cron-guest:242")
    try:
        asyncio.run(test(Path(tmp).resolve(),cid))
    finally:
        docker("stop","-t","1",cid)
