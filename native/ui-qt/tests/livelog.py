"""Read resource fields inside disposable fixtures."""
import asyncio
import os
from pathlib import Path
import sys
import tempfile
from sync_servers import backend, docker

async def run(root,protocol):
    (root/".sync-test").touch()
    (root/"right").mkdir()
    log=root/"right"/"stream"
    log.write_bytes(b"initial-start\n"+b"test line\n"*110000+b"initial-end\n")
    async with backend(protocol,root) as server:
        if protocol=="scp":
            server.before()
        env=dict(PATH="/usr/bin:/bin",HOME=str(root),CFFIXED_USER_HOME=str(root),FREESCP_KEYCHAIN="off",
          QT_QPA_PLATFORM="offscreen",SYNC_ROOT=str(root),WINSCP_QUERY_ANSWER="Connect Once",
          WINSCP_UITEST="resources-test|"+protocol+"|log",SYNC_PASSWORD=server.password,SYNC_PORT=str(server.port))
        app=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
        def count():
            return sum(n for op,n in server.operations if op=="download")
        async def wait(name):
            for _ in range(300):
                if (root/name).exists():
                    return
                if app.returncode is not None:
                    raise RuntimeError("app stopped early: "+name)
                await asyncio.sleep(.05)
            raise RuntimeError("timeout "+name)
        def write(data,append=False):
            if protocol=="scp":
                docker("exec","-i",server.container,"sh","-c","cat "+(">>" if append else ">")+" /home/test/stream",data=data)
            else:
                with log.open("ab" if append else "wb") as f:
                    f.write(data)
        async def feed():
            await wait("pause")
            initial=count()
            if protocol=="sftp":
                assert initial==65536,initial
            write(b"line-1 \xe2",True)
            await asyncio.sleep(1.25)
            assert count()==initial
            (root/"resume").touch()
            await wait("split")
            write(b"\x82\xac\nline-2\n",True)
            await wait("rotate")
            if protocol=="scp":
                docker("exec",server.container,"mv","/home/test/stream","/home/test/old")
            else:
                log.rename(root/"right"/"old")
            write(b"replacement\n"*100000+b"rotated-end\n")
            await wait("shorten")
            write(b"short\n")
            await wait("closed")
            before=count()
            await asyncio.sleep(1.2)
            assert count()==before
            (root/"done").touch()
            print("PASS",protocol,"initial and total SFTP payload",initial,before)
        task=asyncio.create_task(feed())
        try:
            output,_=await asyncio.wait_for(app.communicate(),40)
        finally:
            if app.returncode is None:
                app.kill()
                await app.wait()
        assert server.password.encode() not in output
        print(output.decode()[-750:])
        await task
        assert app.returncode==0
        if protocol=="sftp":
            before=count()
            env.update(WINSCP_SESSIONLOG="1", FREESCP_LOG_DIR=str(root/"logs"), WINSCP_UITEST="resources-test|sftp|capture")
            trace=await asyncio.create_subprocess_exec(sys.argv[1],env=env,stdout=-1,stderr=-2)
            try:
                data,_=await asyncio.wait_for(trace.communicate(),20)
            finally:
                if trace.returncode is None:
                    trace.kill()
                    await trace.wait()
            assert trace.returncode==0 and b"PASS live log unavailable" in data and before==count()
            print("PASS no new reads with protocol trace")

for protocol in sys.argv[2:] or ["scp","sftp"]:
    with tempfile.TemporaryDirectory() as tmp:
        asyncio.run(run(Path(tmp).resolve(),protocol))
